#include "ProvisioningService.hpp"

#include <tango/tango.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

#include "db/TangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/ProvisioningState.hpp"

namespace tango {
namespace {

template <typename T>
bool is_error(const DbResult<T>& r) { return std::holds_alternative<DbError>(r); }
template <typename T>
const DbError& as_error(const DbResult<T>& r) { return std::get<DbError>(r); }
template <typename T>
const T& as_value(const DbResult<T>& r) { return std::get<T>(r); }

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool split_server_instance(const std::string& raw, std::string& server, std::string& instance) {
    const auto slash = raw.find('/');
    if (slash == std::string::npos) return false;
    server   = raw.substr(0, slash);
    instance = raw.substr(slash + 1);
    return !server.empty() && !instance.empty();
}

DbResult<std::vector<std::string>> query_classes_from_admin(const std::string& server_instance) {
    try {
        Tango::DeviceProxy admin("dserver/" + server_instance);
        Tango::DeviceData  out = admin.command_inout("QueryClass");
        std::vector<std::string> classes;
        out >> classes;
        std::set<std::string> uniq;
        for (const auto& c : classes) {
            if (!c.empty() && c != "DServer") uniq.insert(c);
        }
        return std::vector<std::string>(uniq.begin(), uniq.end());
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

std::vector<ProvisioningState::DeviceEntry> parse_device_class_entries(
    const std::vector<std::string>& raw, const std::string& server_instance) {
    std::vector<ProvisioningState::DeviceEntry> out;

    // Format A: [device, class, device, class, ...]
    if (raw.size() >= 2) {
        for (size_t i = 0; i + 1 < raw.size(); i += 2) {
            const auto& dev_item = raw[i];
            const auto& cls_item = raw[i + 1];
            if (std::count(dev_item.begin(), dev_item.end(), '/') == 2 && !cls_item.empty()) {
                ProvisioningState::DeviceEntry e;
                e.device          = dev_item;
                e.klass           = cls_item;
                e.server_instance = server_instance;
                e.label           = e.device + " [" + e.klass + "]";
                out.push_back(std::move(e));
            }
        }
    }

    // Format B fallback: [class, device, device, class, device, ...]
    if (out.empty()) {
        std::string active_class;
        for (const auto& item : raw) {
            if (std::count(item.begin(), item.end(), '/') == 2) {
                if (!active_class.empty()) {
                    ProvisioningState::DeviceEntry e;
                    e.device          = item;
                    e.klass           = active_class;
                    e.server_instance = server_instance;
                    e.label           = e.device + " [" + e.klass + "]";
                    out.push_back(std::move(e));
                }
            } else {
                active_class = item;
            }
        }
    }

    return out;
}

void copy_named_properties(Tango::Database* db, const std::string& from_dev,
                           const std::string& to_dev) {
    Tango::DbDatum list = db->get_device_property_list(from_dev, "*");
    std::vector<std::string> names;
    list >> names;
    if (names.empty()) return;
    Tango::DbData data;
    for (const auto& n : names) data.push_back(Tango::DbDatum(n));
    db->get_device_property(from_dev, data);
    db->put_device_property(to_dev, data);
}

void copy_attribute_properties(Tango::Database* db, const std::string& from_dev,
                               const std::string& to_dev) {
    std::vector<std::string> attrs;
    db->get_device_attribute_list(from_dev, attrs);
    if (attrs.empty()) return;
    Tango::DbData data;
    for (const auto& a : attrs) data.push_back(Tango::DbDatum(a));
    db->get_device_attribute_property(from_dev, data);
    db->put_device_attribute_property(to_dev, data);
}

void copy_pipe_properties(Tango::Database* db, const std::string& from_dev,
                          const std::string& to_dev) {
    try {
        std::vector<std::string> pipes;
        db->get_device_pipe_list(from_dev, pipes);
        if (pipes.empty()) return;
        Tango::DbData data;
        for (const auto& p : pipes) data.push_back(Tango::DbDatum(p));
        db->get_device_pipe_property(from_dev, data);
        db->put_device_pipe_property(to_dev, data);
    } catch (const Tango::DevFailed& e) {
        const std::string low = to_lower(e.errors[0].desc.in());
        // Older Tango stacks may not support pipe DB commands — treat as no-op.
        if (low.find("dbgetdevicepipelist") != std::string::npos
            || low.find("pipe") != std::string::npos
            || low.find("not found") != std::string::npos) {
            return;
        }
        throw;
    }
}

bool register_admin_server(AppState& state, const std::string& server_instance, std::string& error) {
    if (!state.conn || !state.conn->db()) {
        error = "Not connected to TANGO database";
        return false;
    }
    try {
        Tango::DbDevInfo admin;
        admin.name   = "dserver/" + server_instance;
        admin._class = "DServer";
        admin.server = server_instance;
        state.conn->db()->add_device(admin);
        return true;
    } catch (const Tango::DevFailed& e) {
        const std::string msg = e.errors[0].desc.in();
        const std::string low = to_lower(msg);
        if (low.find("already") != std::string::npos || low.find("exist") != std::string::npos)
            return true;
        error = "Failed to register dserver/" + server_instance + ": " + msg;
        return false;
    }
}

bool validate_device_name_format(const std::string& name) {
    if (name.empty()) return false;
    const size_t s1 = name.find('/');
    if (s1 == std::string::npos || s1 == 0) return false;
    const size_t s2 = name.find('/', s1 + 1);
    if (s2 == std::string::npos || s2 == s1 + 1) return false;
    if (s2 + 1 >= name.size()) return false;
    if (name.find('/', s2 + 1) != std::string::npos) return false;
    return true;
}

}  // namespace

void ProvisioningService::reset(ProvisioningState& ps) const {
    std::vector<ProvisioningState::CloneTemplate> saved = std::move(ps.templates);
    ps = ProvisioningState{};
    ps.templates = std::move(saved);
}

void ProvisioningService::initialize(AppState& state, ProvisioningState& ps) const {
    if (ps.initialized) return;
    load_servers(state, ps);
    ps.initialized = true;
}

void ProvisioningService::load_servers(AppState& state, ProvisioningState& ps) const {
    if (!state.db_client) return;
    auto r = state.db_client->get_server_name_list();
    if (is_error(r)) {
        ps.message           = "Failed to load server names: " + as_error(r).message;
        ps.message_is_error  = true;
        return;
    }
    ps.servers = as_value(r);
    std::sort(ps.servers.begin(), ps.servers.end());
}

void ProvisioningService::load_instances(AppState& state, ProvisioningState& ps) const {
    ps.instances.clear();
    ps.selected_instance  = -1;
    ps.classes.clear();
    ps.selected_class     = -1;
    ps.existing_devices.clear();
    ps.server_step_done   = false;
    ps.server_connected   = false;
    ps.classes_loaded     = false;
    ps.preflight_ran      = false;

    if (!state.db_client) return;

    std::string server = ps.server_name;
    if (server.empty()) return;

    std::string parsed_server;
    std::string parsed_instance;
    if (split_server_instance(server, parsed_server, parsed_instance)) {
        std::strncpy(ps.server_name,   parsed_server.c_str(),   sizeof(ps.server_name)   - 1);
        std::strncpy(ps.instance_name, parsed_instance.c_str(), sizeof(ps.instance_name) - 1);
        ps.instances.push_back(parsed_instance);
        ps.selected_instance = 0;
        return;
    }

    auto r = state.db_client->get_instance_name_list(server);
    if (is_error(r)) {
        ps.message          = "Failed to load instances: " + as_error(r).message;
        ps.message_is_error = true;
        return;
    }
    ps.instances = as_value(r);
    std::sort(ps.instances.begin(), ps.instances.end());
    if (!ps.instances.empty()) {
        ps.selected_instance = 0;
        std::strncpy(ps.instance_name, ps.instances[0].c_str(), sizeof(ps.instance_name) - 1);
    }
}

void ProvisioningService::load_classes(AppState& state, ProvisioningState& ps) const {
    ps.classes.clear();
    ps.selected_class     = -1;
    ps.existing_devices.clear();
    ps.clone_candidates.clear();
    ps.source_autocomplete.clear();
    ps.selected_clone_source = -1;
    ps.preflight_ran      = false;

    if (!state.db_client) return;

    std::string server = ps.server_name;
    std::string inst   = ps.instance_name;
    {
        std::string ps_, pi_;
        if (split_server_instance(server, ps_, pi_)) {
            server = ps_;
            inst   = pi_;
            std::strncpy(ps.server_name,   ps_.c_str(), sizeof(ps.server_name)   - 1);
            std::strncpy(ps.instance_name, pi_.c_str(), sizeof(ps.instance_name) - 1);
        }
    }
    if (server.empty() || inst.empty()) return;

    const std::string si = server + "/" + inst;
    ps.classes_loaded = false;

    auto cls_r = query_classes_from_admin(si);
    if (is_error(cls_r)) {
        auto db_cls_r = state.db_client->get_server_class_list(si);
        if (is_error(db_cls_r)) {
            ps.message          = "Failed to load classes: " + as_error(cls_r).message;
            ps.message_is_error = true;
            return;
        }
        ps.classes = as_value(db_cls_r);
    } else {
        ps.classes = as_value(cls_r);
    }
    std::sort(ps.classes.begin(), ps.classes.end());

    auto dev_r = state.db_client->get_device_class_list(si);
    if (!is_error(dev_r)) {
        ps.existing_devices = parse_device_class_entries(as_value(dev_r), si);
        std::sort(ps.existing_devices.begin(), ps.existing_devices.end(),
                  [](const auto& a, const auto& b) { return a.label < b.label; });
    }

    if (!ps.classes.empty()) {
        ps.selected_class = 0;
        load_clone_candidates(state, ps, server, ps.classes[0]);
    }
    ps.server_connected = true;
    ps.classes_loaded   = true;
}

void ProvisioningService::load_clone_candidates(AppState& state, ProvisioningState& ps,
                                                 const std::string& server_name,
                                                 const std::string& klass) const {
    ps.clone_candidates.clear();
    ps.source_autocomplete.clear();
    ps.selected_clone_source = -1;
    if (!state.db_client || server_name.empty() || klass.empty()) return;

    auto inst_r = state.db_client->get_instance_name_list(server_name);
    if (is_error(inst_r)) return;

    std::set<std::string> seen;
    for (const auto& inst : as_value(inst_r)) {
        const std::string si = server_name + "/" + inst;
        auto dev_r = state.db_client->get_device_class_list(si);
        if (is_error(dev_r)) continue;
        auto entries = parse_device_class_entries(as_value(dev_r), si);
        for (auto& e : entries) {
            if (e.klass != klass) continue;
            if (!seen.insert(e.device).second) continue;
            e.label = e.device + "  [" + e.server_instance + "]";
            ps.clone_candidates.push_back(std::move(e));
        }
    }

    std::sort(ps.clone_candidates.begin(), ps.clone_candidates.end(),
              [](const auto& a, const auto& b) { return a.label < b.label; });
    for (const auto& e : ps.clone_candidates) {
        ps.source_autocomplete.push_back(e.device);
    }
}

void ProvisioningService::load_source_autocomplete(AppState& state, ProvisioningState& ps,
                                                    const std::string& server_name) const {
    ps.source_autocomplete.clear();
    if (!state.db_client || server_name.empty()) return;

    auto inst_r = state.db_client->get_instance_name_list(server_name);
    if (is_error(inst_r)) return;

    std::set<std::string> seen;
    for (const auto& inst : as_value(inst_r)) {
        const std::string si = server_name + "/" + inst;
        auto dev_r = state.db_client->get_device_class_list(si);
        if (is_error(dev_r)) continue;
        auto entries = parse_device_class_entries(as_value(dev_r), si);
        for (const auto& e : entries) {
            if (seen.insert(e.device).second)
                ps.source_autocomplete.push_back(e.device);
        }
    }
    std::sort(ps.source_autocomplete.begin(), ps.source_autocomplete.end());
}

void ProvisioningService::run_preflight(AppState& state, ProvisioningState& ps) const {
    ps.preflight_checks.clear();
    ps.preflight_passed = false;
    ps.preflight_ran    = true;

    auto add = [&](bool passed, std::string label, std::string detail) {
        ps.preflight_checks.push_back({ passed, std::move(label), std::move(detail) });
    };

    const bool connected = state.conn && state.conn->db();
    add(connected, "Database connected",
        connected ? "OK" : "Not connected to TANGO database");

    const std::string server = ps.server_name;
    const std::string inst   = ps.instance_name;
    const bool si_ok = !server.empty() && !inst.empty();
    add(si_ok, "Server / instance",
        si_ok ? server + "/" + inst : "Both server and instance are required");

    const std::string dev    = ps.device_name;
    const bool fmt_ok = validate_device_name_format(dev);
    add(fmt_ok, "Device name format",
        fmt_ok ? dev + "  (domain/family/member)" : "Must be domain/family/member — three non-empty parts");

    std::string klass;
    if (ps.server_not_running_yet) {
        klass = ps.manual_class_name;
    } else if (ps.selected_class >= 0 && ps.selected_class < static_cast<int>(ps.classes.size())) {
        klass = ps.classes[static_cast<size_t>(ps.selected_class)];
    }
    const bool class_ok = !klass.empty();
    add(class_ok, "Class specified",
        class_ok ? klass : "Select or enter a device class");

    if (connected && fmt_ok && state.db_client) {
        auto exists_r = state.db_client->device_exists(dev);
        if (is_error(exists_r)) {
            add(false, "Device uniqueness",
                "Could not check DB: " + as_error(exists_r).message);
        } else {
            const bool not_dup = !as_value(exists_r);
            add(not_dup, "Device not already registered",
                not_dup ? "Not found in DB" : dev + " already exists in database");
        }
    } else {
        add(false, "Device uniqueness", "Requires valid name and live connection");
    }

    ps.preflight_passed = std::all_of(ps.preflight_checks.begin(), ps.preflight_checks.end(),
                                       [](const auto& c) { return c.passed; });
}

void ProvisioningService::register_device(AppState& state, ProvisioningState& ps) const {
    ps.last_create_result.reset();
    ProvisioningState::PostCreateSummary summary;

    if (!state.conn || !state.conn->db()) {
        ps.message          = "Not connected to TANGO database";
        ps.message_is_error = true;
        return;
    }

    std::string server = ps.server_name;
    std::string inst   = ps.instance_name;
    {
        std::string ps_, pi_;
        if (split_server_instance(server, ps_, pi_)) { server = ps_; inst = pi_; }
    }
    const std::string dev          = ps.device_name;
    const bool        db_only_clone = ps.clone_enabled && ps.clone_db_only;

    if (server.empty() || inst.empty() || dev.empty()) {
        ps.message          = "Please fill server, instance, and device name";
        ps.message_is_error = true;
        return;
    }

    std::string klass;
    if (db_only_clone) {
        std::string source = ps.clone_source;
        if (source.empty() && ps.selected_clone_source >= 0
            && ps.selected_clone_source < static_cast<int>(ps.clone_candidates.size())) {
            source = ps.clone_candidates[static_cast<size_t>(ps.selected_clone_source)].device;
        }
        if (source.empty()) {
            ps.message          = "Provide clone source device for DB-only clone";
            ps.message_is_error = true;
            return;
        }
        try {
            const auto info = state.conn->db()->get_device_info(source);
            klass = info.class_name;
        } catch (const Tango::DevFailed& e) {
            ps.message          = "Failed to resolve source device info: " + std::string(e.errors[0].desc.in());
            ps.message_is_error = true;
            return;
        }
        if (klass.empty()) {
            ps.message          = "Could not resolve class from source device: " + source;
            ps.message_is_error = true;
            return;
        }
    } else if (ps.server_not_running_yet) {
        klass = ps.manual_class_name;
        if (klass.empty()) {
            ps.message          = "Please enter class name";
            ps.message_is_error = true;
            return;
        }
    } else {
        if (ps.selected_class < 0 || ps.selected_class >= static_cast<int>(ps.classes.size())) {
            ps.message          = "Please select a class";
            ps.message_is_error = true;
            return;
        }
        klass = ps.classes[static_cast<size_t>(ps.selected_class)];
    }

    const std::string si = server + "/" + inst;
    summary.device_name      = dev;
    summary.server_instance  = si;
    summary.klass            = klass;

    try {
        if (ps.register_server) {
            std::string err;
            if (!register_admin_server(state, si, err)) {
                ps.message          = err;
                ps.message_is_error = true;
                summary.error       = err;
                ps.last_create_result = summary;
                return;
            }
        }

        Tango::DbDevInfo info;
        info.name   = dev;
        info._class = klass;
        info.server = si;
        state.conn->db()->add_device(info);

        // Clone properties if a source was specified
        std::string clone_source;
        if (ps.clone_enabled) {
            if (ps.clone_source[0] != '\0') {
                clone_source = ps.clone_source;
            } else if (ps.selected_clone_source >= 0
                       && ps.selected_clone_source < static_cast<int>(ps.clone_candidates.size())) {
                clone_source = ps.clone_candidates[static_cast<size_t>(ps.selected_clone_source)].device;
            }
        }
        if (!clone_source.empty()) {
            copy_named_properties(state.conn->db(), clone_source, dev);
            copy_attribute_properties(state.conn->db(), clone_source, dev);
            copy_pipe_properties(state.conn->db(), clone_source, dev);
        }

        // Post-create verification: confirm device actually landed in the DB
        if (state.db_client) {
            auto exists_r = state.db_client->device_exists(dev);
            summary.verified_in_db = !is_error(exists_r) && as_value(exists_r);
        }
        summary.success = true;

        ps.message = clone_source.empty()
            ? "Device registered: " + dev + " on " + si + " (" + klass + ")"
            : "Device cloned: " + clone_source + " -> " + dev + " on " + si;
        ps.message_is_error = false;

        if (state.trees[1]) state.trees[1]->refresh();
        load_servers(state, ps);
        load_instances(state, ps);
        if (ps.server_connected && !ps.server_not_running_yet) {
            load_classes(state, ps);
        }
        std::memset(ps.device_name,   0, sizeof(ps.device_name));
        std::memset(ps.clone_source,  0, sizeof(ps.clone_source));
        ps.selected_clone_source = -1;
        ps.preflight_ran         = false;

    } catch (const Tango::DevFailed& e) {
        const std::string err = e.errors[0].desc.in();
        summary.success = false;
        summary.error   = err;
        ps.message          = "Registration failed: " + err;
        ps.message_is_error = true;
    }

    ps.last_create_result = summary;
}

void ProvisioningService::save_template(ProvisioningState& ps, const std::string& name) const {
    if (name.empty()) return;
    std::string server = ps.server_name;
    std::string klass;
    if (ps.selected_class >= 0 && ps.selected_class < static_cast<int>(ps.classes.size())) {
        klass = ps.classes[static_cast<size_t>(ps.selected_class)];
    } else if (ps.server_not_running_yet) {
        klass = ps.manual_class_name;
    }
    std::string source;
    if (ps.clone_enabled) {
        if (ps.clone_source[0] != '\0') {
            source = ps.clone_source;
        } else if (ps.selected_clone_source >= 0
                   && ps.selected_clone_source < static_cast<int>(ps.clone_candidates.size())) {
            source = ps.clone_candidates[static_cast<size_t>(ps.selected_clone_source)].device;
        }
    }
    ps.templates.push_back({ name, server, klass, source });
}

void ProvisioningService::apply_template(ProvisioningState& ps, int idx) const {
    if (idx < 0 || idx >= static_cast<int>(ps.templates.size())) return;
    const auto& t = ps.templates[static_cast<size_t>(idx)];
    std::strncpy(ps.server_name,        t.server_name.c_str(),  sizeof(ps.server_name)        - 1);
    std::strncpy(ps.manual_class_name,  t.klass.c_str(),        sizeof(ps.manual_class_name)  - 1);
    if (!t.source_device.empty()) {
        std::strncpy(ps.clone_source, t.source_device.c_str(), sizeof(ps.clone_source) - 1);
        ps.clone_enabled      = true;
        ps.show_advanced_clone = true;
    }
}

}  // namespace tango
