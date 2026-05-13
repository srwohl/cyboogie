#include "TangoDbClient.hpp"

#include <algorithm>
#include <cctype>
#include <fnmatch.h>
#include <tango/tango.h>

#include <spdlog/spdlog.h>

namespace tango {

TangoDbClient::TangoDbClient(TangoConnection& conn) : conn_(conn) {}

// ── File-scope helpers ────────────────────────────────────────────────────────

static std::vector<std::string> datum_to_strings(Tango::DbDatum& datum) {
    std::vector<std::string> result;
    datum >> result;
    return result;
}

static std::string dev_state_to_string(Tango::DevState state) {
    switch (state) {
    case Tango::ON: return "ON";
    case Tango::OFF: return "OFF";
    case Tango::CLOSE: return "CLOSE";
    case Tango::OPEN: return "OPEN";
    case Tango::INSERT: return "INSERT";
    case Tango::EXTRACT: return "EXTRACT";
    case Tango::MOVING: return "MOVING";
    case Tango::STANDBY: return "STANDBY";
    case Tango::FAULT: return "FAULT";
    case Tango::INIT: return "INIT";
    case Tango::RUNNING: return "RUNNING";
    case Tango::ALARM: return "ALARM";
    case Tango::DISABLE: return "DISABLE";
    case Tango::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

// ── Server / device enumeration ───────────────────────────────────────────────

DbResult<std::vector<std::string>> TangoDbClient::get_server_name_list() {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_server_name_list();
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_instance_name_list(
    const std::string& server) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_instance_name_list(server);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_server_class_list(
    const std::string& server_instance) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_server_class_list(server_instance);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_class_list(
    const std::string& server_instance) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_class_list(server_instance);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_domain(
    const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_domain(wildcard);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_family(
    const std::string& domain, const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_family(domain + "/" + wildcard);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_member(
    const std::string& domain, const std::string& family, const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum =
            conn_.db()->get_device_member(domain + "/" + family + "/" + wildcard);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_alias_list(
    const std::string& filter) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_alias_list(filter);
        return datum_to_strings(datum);
    });
}

DbResult<std::string> TangoDbClient::get_device_from_alias(const std::string& alias) {
    return db_call<std::string>([&]{
        std::string device_name;
        conn_.db()->get_device_from_alias(alias, device_name);
        return device_name;
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_attribute_alias_list(
    const std::string& filter) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_attribute_alias_list(filter);
        return datum_to_strings(datum);
    });
}

DbResult<std::string> TangoDbClient::get_attribute_from_alias(const std::string& alias) {
    return db_call<std::string>([&]{
        std::string attribute_name;
        conn_.db()->get_attribute_from_alias(alias, attribute_name);
        return attribute_name;
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_object_list(
    const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_object_list(wildcard);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_object_property_list(
    const std::string& object_name, const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_object_property_list(object_name, wildcard);
        return datum_to_strings(datum);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_property_list(
    const std::string& device, const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_property_list(device, wildcard);
        return datum_to_strings(datum);
    });
}

// get_server_host has a domain "not found" return inside the try block, so
// the lambda explicitly returns DbResult<std::string> to allow both paths.
DbResult<std::string> TangoDbClient::get_server_host(const std::string& server_instance) {
    return db_call<std::string>([&]() -> DbResult<std::string> {
        Tango::DbDatum hosts_datum = conn_.db()->get_host_list("*");
        auto hosts = datum_to_strings(hosts_datum);
        for (const auto& host : hosts) {
            Tango::DbDatum servers_datum = conn_.db()->get_host_server_list(host);
            auto servers = datum_to_strings(servers_datum);
            for (const auto& s : servers) {
                if (s == server_instance) return host;
            }
        }
        return DbError{ "Server instance not found in host/server map: " + server_instance };
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_devices_for_class(
    const std::string& class_name) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_device_name("*", class_name);
        return datum_to_strings(datum);
    });
}

DbResult<std::string> TangoDbClient::get_device_host(const std::string& device_name) {
    return db_call<std::string>([&]{
        Tango::DbDevFullInfo info = conn_.db()->get_device_info(device_name);
        return std::string(info.host);
    });
}

DbResult<TangoDbClient::LiveDeviceSummary> TangoDbClient::get_live_device_summary(
    const std::string& device_name) {
    return db_call<LiveDeviceSummary>([&]{
        Tango::DbDevFullInfo db_info = conn_.db()->get_device_info(device_name);
        Tango::DeviceProxy dp(device_name);
        const Tango::DeviceInfo& live_info = dp.info();

        LiveDeviceSummary out;
        out.device_name     = device_name;
        out.class_name      = db_info.class_name;
        out.server_instance = db_info.ds_full_name;
        out.db_host         = db_info.host;
        out.server_host     = live_info.server_host;
        out.dev_type        = live_info.dev_type;
        out.doc_url         = live_info.doc_url;
        out.state_name      = dev_state_to_string(dp.state());
        out.status_text     = dp.status();
        out.started_date    = db_info.started_date;
        out.stopped_date    = db_info.stopped_date;
        out.server_version  = live_info.server_version;
        out.pid             = db_info.pid;
        out.ping_us         = dp.ping();
        out.exported        = db_info.exported != 0;

        if (auto polling = std::unique_ptr<std::vector<std::string>>(dp.polling_status()); polling) {
            out.polling_status = *polling;
        }
        return out;
    });
}

// ── History ───────────────────────────────────────────────────────────────────

static std::vector<DbHistoryEntry> extract_history(std::vector<Tango::DbHistory>& hist) {
    std::vector<DbHistoryEntry> result;
    result.reserve(hist.size());
    for (auto& h : hist) {
        DbHistoryEntry e;
        e.timestamp     = h.get_date();
        e.property_name = h.get_name();
        e.is_deleted    = h.is_deleted();
        if (!e.is_deleted) {
            e.values = h.get_value().value_string;
        }
        result.push_back(std::move(e));
    }
    return result;
}

DbResult<std::vector<DbHistoryEntry>> TangoDbClient::get_device_property_history(
    const std::string& device, const std::string& property_name) {
    return db_call<std::vector<DbHistoryEntry>>([&]{
        auto hist = conn_.db()->get_device_property_history(device, property_name);
        return extract_history(hist);
    });
}

DbResult<std::vector<DbHistoryEntry>> TangoDbClient::get_class_property_history(
    const std::string& class_name, const std::string& property_name) {
    return db_call<std::vector<DbHistoryEntry>>([&]{
        auto hist = conn_.db()->get_class_property_history(class_name, property_name);
        return extract_history(hist);
    });
}

DbResult<std::vector<DbHistoryEntry>> TangoDbClient::get_object_property_history(
    const std::string& object_name, const std::string& property_name) {
    return db_call<std::vector<DbHistoryEntry>>([&]{
        auto hist = conn_.db()->get_property_history(object_name, property_name);
        return extract_history(hist);
    });
}

// ── Property reads ────────────────────────────────────────────────────────────

static PropValues extract_prop_values(Tango::DbData& data) {
    PropValues result;
    result.reserve(data.size());
    for (auto& datum : data) {
        PropEntry entry;
        entry.name = datum.name;
        if (datum.is_empty()) {
            entry.in_db = false;
        } else {
            datum >> entry.values;
        }
        result.push_back(std::move(entry));
    }
    return result;
}

DbResult<PropValues> TangoDbClient::get_device_properties(
    const std::string& device, const std::vector<std::string>& names) {
    if (names.empty()) return PropValues{};
    return db_call<PropValues>([&]{
        Tango::DbData data;
        data.reserve(names.size());
        for (const auto& name : names) data.push_back(Tango::DbDatum(name));
        conn_.db()->get_device_property(device, data);
        return extract_prop_values(data);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_class_property_list(
    const std::string& class_name, const std::string& wildcard) {
    return db_call<std::vector<std::string>>([&]() -> DbResult<std::vector<std::string>> {
        try {
            Tango::DbDatum datum = conn_.db()->get_class_property_list(class_name, wildcard);
            return datum_to_strings(datum);
        } catch (const Tango::DevFailed& e) {
            if (std::string(e.errors[0].desc.in()).find("DbGetClassPropertyListWildcard not found")
                    == std::string::npos)
                throw;
        }
        // Older DataBaseds doesn't implement DbGetClassPropertyListWildcard — fall back to
        // DbGetClassPropertyList (no wildcard support) and filter client-side.
        Tango::DeviceData din;
        din << class_name;
        Tango::DeviceData dout = conn_.db()->command_inout("DbGetClassPropertyList", din);
        std::vector<std::string> all;
        dout >> all;
        if (wildcard == "*") return all;
        std::vector<std::string> filtered;
        for (const auto& name : all)
            if (fnmatch(wildcard.c_str(), name.c_str(), 0) == 0)
                filtered.push_back(name);
        return filtered;
    });
}

DbResult<PropValues> TangoDbClient::get_class_properties(
    const std::string& class_name, const std::vector<std::string>& names) {
    if (names.empty()) return PropValues{};
    return db_call<PropValues>([&]{
        Tango::DbData data;
        data.reserve(names.size());
        for (const auto& name : names) data.push_back(Tango::DbDatum(name));
        conn_.db()->get_class_property(class_name, data);
        return extract_prop_values(data);
    });
}

DbResult<PropValues> TangoDbClient::get_object_properties(
    const std::string& object_name, const std::vector<std::string>& names) {
    if (names.empty()) return PropValues{};
    return db_call<PropValues>([&]{
        Tango::DbData data;
        data.reserve(names.size());
        for (const auto& name : names) data.push_back(Tango::DbDatum(name));
        conn_.db()->get_property(object_name, data);
        return extract_prop_values(data);
    });
}

// ── Attribute property queries ────────────────────────────────────────────────

static TangoDbClient::AttrPropList extract_attr_props(Tango::DbData& data) {
    TangoDbClient::AttrPropList result;
    size_t i = 0;
    while (i < data.size()) {
        TangoDbClient::AttrPropEntry entry;
        entry.attr_name = data[i].name;
        long n_props = 0;
        data[i] >> n_props;
        ++i;
        for (long j = 0; j < n_props && i < data.size(); ++j, ++i) {
            PropEntry pe;
            pe.name = data[i].name;
            if (!data[i].is_empty()) {
                data[i] >> pe.values;
            } else {
                pe.in_db = false;
            }
            entry.props.push_back(std::move(pe));
        }
        result.push_back(std::move(entry));
    }
    return result;
}

static Tango::DbData attr_prop_list_to_db_data(const TangoDbClient::AttrPropList& attrs) {
    Tango::DbData data;
    for (const auto& ae : attrs) {
        Tango::DbDatum a(ae.attr_name);
        a << static_cast<long>(ae.props.size());
        data.push_back(a);
        for (const auto& pe : ae.props) {
            Tango::DbDatum p(pe.name);
            p << pe.values;
            data.push_back(p);
        }
    }
    return data;
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_attribute_list(
    const std::string& device) {
    return db_call<std::vector<std::string>>([&]{
        std::vector<std::string> attr_list;
        conn_.db()->get_device_attribute_list(device, attr_list);
        return attr_list;
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_live_attribute_names(
    const std::string& device) {
    try {
        Tango::DeviceProxy dp(device);
        std::unique_ptr<std::vector<std::string>> list(dp.get_attribute_list());
        std::vector<std::string> result = *list;
        std::sort(result.begin(), result.end());
        return result;
    } catch (const Tango::DevFailed& e) {
        return DbError{ std::string(e.errors[0].desc.in()) };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_live_command_names(
    const std::string& device) {
    try {
        Tango::DeviceProxy dp(device);
        std::unique_ptr<Tango::CommandInfoList> cmds(dp.command_list_query());
        std::vector<std::string> result;
        result.reserve(cmds->size());
        for (const auto& ci : *cmds)
            result.push_back(ci.cmd_name);
        std::sort(result.begin(), result.end());
        return result;
    } catch (const Tango::DevFailed& e) {
        return DbError{ std::string(e.errors[0].desc.in()) };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_pipe_list(
    const std::string& device) {
    return db_call<std::vector<std::string>>([&]{
        std::vector<std::string> pipes;
        conn_.db()->get_device_pipe_list(device, pipes);
        std::sort(pipes.begin(), pipes.end());
        return pipes;
    });
}

DbResult<TangoDbClient::AttrPropList> TangoDbClient::get_device_attribute_properties(
    const std::string& device, const std::vector<std::string>& attr_names) {
    if (attr_names.empty()) return AttrPropList{};
    return db_call<AttrPropList>([&]{
        Tango::DbData data;
        for (const auto& name : attr_names)
            data.push_back(Tango::DbDatum(name));
        conn_.db()->get_device_attribute_property(device, data);
        return extract_attr_props(data);
    });
}

DbVoidResult TangoDbClient::put_device_attribute_properties(
    const std::string& device, const AttrPropList& attrs) {
    if (attrs.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = attr_prop_list_to_db_data(attrs);
        conn_.db()->put_device_attribute_property(device, data);
    });
}

DbVoidResult TangoDbClient::delete_device_attribute_properties(
    const std::string& device, const std::vector<std::string>& attr_names) {
    if (attr_names.empty()) return std::nullopt;
    return db_call_void([&]{
        Tango::DbData data;
        for (const auto& name : attr_names)
            data.push_back(Tango::DbDatum(name));
        conn_.db()->delete_device_attribute_property(device, data);
    });
}

DbResult<std::vector<std::string>> TangoDbClient::get_class_attribute_list(
    const std::string& class_name) {
    return db_call<std::vector<std::string>>([&]{
        Tango::DbDatum datum = conn_.db()->get_class_attribute_list(class_name, "*");
        return datum_to_strings(datum);
    });
}

DbResult<TangoDbClient::AttrPropList> TangoDbClient::get_class_attribute_properties(
    const std::string& class_name, const std::vector<std::string>& attr_names) {
    if (attr_names.empty()) return AttrPropList{};
    return db_call<AttrPropList>([&]{
        Tango::DbData data;
        for (const auto& name : attr_names)
            data.push_back(Tango::DbDatum(name));
        conn_.db()->get_class_attribute_property(class_name, data);
        return extract_attr_props(data);
    });
}

DbVoidResult TangoDbClient::put_class_attribute_properties(
    const std::string& class_name, const AttrPropList& attrs) {
    if (attrs.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = attr_prop_list_to_db_data(attrs);
        conn_.db()->put_class_attribute_property(class_name, data);
    });
}

DbVoidResult TangoDbClient::delete_class_attribute_properties(
    const std::string& class_name, const std::vector<std::string>& attr_names) {
    if (attr_names.empty()) return std::nullopt;
    return db_call_void([&]{
        Tango::DbData data;
        for (const auto& name : attr_names)
            data.push_back(Tango::DbDatum(name));
        conn_.db()->delete_class_attribute_property(class_name, data);
    });
}

// ── Property writes ───────────────────────────────────────────────────────────

static Tango::DbData prop_entries_to_db_data(const std::vector<PropEntry>& props) {
    Tango::DbData data;
    data.reserve(props.size());
    for (const auto& pe : props) {
        Tango::DbDatum datum(pe.name);
        datum << pe.values;
        data.push_back(datum);
    }
    return data;
}

static Tango::DbData keys_to_db_data(const std::vector<std::string>& keys) {
    Tango::DbData data;
    data.reserve(keys.size());
    for (const auto& k : keys) data.push_back(Tango::DbDatum(k));
    return data;
}

DbVoidResult TangoDbClient::put_device_properties(const std::string& device,
                                                   const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = prop_entries_to_db_data(props);
        conn_.db()->put_device_property(device, data);
    });
}

DbVoidResult TangoDbClient::delete_device_properties(const std::string& device,
                                                      const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = keys_to_db_data(keys);
        conn_.db()->delete_device_property(device, data);
    });
}

DbVoidResult TangoDbClient::put_class_properties(const std::string& class_name,
                                                  const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = prop_entries_to_db_data(props);
        conn_.db()->put_class_property(class_name, data);
    });
}

DbVoidResult TangoDbClient::delete_class_properties(const std::string& class_name,
                                                     const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = keys_to_db_data(keys);
        conn_.db()->delete_class_property(class_name, data);
    });
}

DbVoidResult TangoDbClient::put_object_properties(const std::string& object,
                                                   const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = prop_entries_to_db_data(props);
        conn_.db()->put_property(object, data);
    });
}

DbVoidResult TangoDbClient::delete_object_properties(const std::string& object,
                                                      const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    return db_call_void([&]{
        auto data = keys_to_db_data(keys);
        conn_.db()->delete_property(object, data);
    });
}

// ── Admin helpers ─────────────────────────────────────────────────────────────

// device_exists inspects the exception message to distinguish "not registered"
// from a genuine DB error, so it cannot use the generic db_call wrapper.
DbResult<bool> TangoDbClient::device_exists(const std::string& device_name) {
    if (!conn_.db()) return DbError{ "Not connected to TANGO database" };
    try {
        conn_.db()->get_device_info(device_name);
        return true;
    } catch (const Tango::DevFailed& e) {
        const std::string msg = e.errors[0].desc.in();
        std::string low = msg;
        std::transform(low.begin(), low.end(), low.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (low.find("not defined") != std::string::npos
            || low.find("unknown device") != std::string::npos
            || low.find("no device") != std::string::npos) {
            return false;
        }
        return DbError{ msg };
    }
}

}  // namespace tango
