#include "MockTangoDbClient.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <iterator>
#include <string_view>

namespace tango {

namespace {

constexpr std::string_view kNewestTimestamp  = "2026-05-10T12:00:00Z";
constexpr std::string_view kMiddleTimestamp  = "2026-05-09T12:00:00Z";
constexpr std::string_view kOldestTimestamp  = "2026-05-08T12:00:00Z";

std::vector<std::string> suffix_values(const std::vector<std::string>& values,
                                       std::string_view suffix) {
    std::vector<std::string> out;
    out.reserve(values.size());
    for (const auto& value : values) {
        out.push_back(value + std::string(suffix));
    }
    return out;
}

template <typename T>
bool contains_value(const std::vector<T>& values, const T& needle) {
    return std::find(values.begin(), values.end(), needle) != values.end();
}

}  // namespace

TangoConnection& MockTangoDbClient::dummy_connection() {
    static TangoConnection conn;
    return conn;
}

MockTangoDbClient::MockTangoDbClient()
    : MockTangoDbClient(dummy_connection()) {}

MockTangoDbClient::MockTangoDbClient(TangoConnection& conn)
    : TangoDbClient(conn) {
    seed_fixture();
}

bool MockTangoDbClient::wildcard_match(const std::string& pattern, const std::string& value) {
    if (pattern.empty() || pattern == "*") return true;

    std::size_t p = 0;
    std::size_t v = 0;
    std::size_t star = std::string::npos;
    std::size_t match = 0;

    while (v < value.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == value[v])) {
            ++p;
            ++v;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            match = v;
        } else if (star != std::string::npos) {
            p = star + 1;
            v = ++match;
        } else {
            return false;
        }
    }

    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

std::vector<std::string> MockTangoDbClient::unique_sorted(std::vector<std::string> values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    return values;
}

std::vector<DbHistoryEntry> MockTangoDbClient::make_history(const std::string& key,
                                                            const std::vector<std::string>& values) {
    std::vector<DbHistoryEntry> history;
    history.push_back(DbHistoryEntry{
        .timestamp = std::string(kNewestTimestamp),
        .property_name = key,
        .values = values,
        .is_deleted = false,
    });
    history.push_back(DbHistoryEntry{
        .timestamp = std::string(kMiddleTimestamp),
        .property_name = key,
        .values = suffix_values(values, " (prev)"),
        .is_deleted = false,
    });
    history.push_back(DbHistoryEntry{
        .timestamp = std::string(kOldestTimestamp),
        .property_name = key,
        .values = {},
        .is_deleted = true,
    });
    return history;
}

std::vector<DbHistoryEntry> MockTangoDbClient::make_history(const std::string& key,
                                                            const std::string& value) {
    return make_history(key, std::vector<std::string>{ value });
}

void MockTangoDbClient::seed_device(const std::string& server_instance,
                                    const std::string& server_name,
                                    const std::string& device_name,
                                    const std::string& class_name,
                                    const std::string& host,
                                    PropValues props) {
    const auto slash = server_instance.find('/');
    const std::string instance = slash == std::string::npos
        ? server_instance
        : server_instance.substr(slash + 1);

    if (!contains_value(server_names_, server_name)) {
        server_names_.push_back(server_name);
    }
    auto& instances = instances_by_server_[server_name];
    if (!contains_value(instances, instance)) {
        instances.push_back(instance);
    }

    auto& pairs = devices_by_server_instance_[server_instance];
    pairs.emplace_back(device_name, class_name);

    server_host_by_instance_[server_instance] = host;
    device_host_by_name_[device_name] = host;
    device_class_by_name_[device_name] = class_name;
    devices_by_class_[class_name].push_back(device_name);
    device_properties_[device_name] = std::move(props);

    auto& history = device_history_[device_name];
    for (const auto& prop : device_properties_[device_name]) {
        history[prop.name] = make_history(prop.name, prop.values);
    }
}

void MockTangoDbClient::seed_class(const std::string& class_name, PropValues props) {
    class_properties_[class_name] = std::move(props);
    auto& history = class_history_[class_name];
    for (const auto& prop : class_properties_[class_name]) {
        history[prop.name] = make_history(prop.name, prop.values);
    }
}

void MockTangoDbClient::seed_object(const std::string& object_name, PropValues props) {
    object_names_.push_back(object_name);
    object_properties_[object_name] = std::move(props);
    auto& history = object_history_[object_name];
    for (const auto& prop : object_properties_[object_name]) {
        history[prop.name] = make_history(prop.name, prop.values);
    }
}

DbResult<std::vector<std::string>> MockTangoDbClient::lookup_names(
    const std::vector<std::string>& values, const std::string& wildcard) const {
    std::vector<std::string> out;
    for (const auto& value : values) {
        if (wildcard_match(wildcard, value)) {
            out.push_back(value);
        }
    }
    return unique_sorted(std::move(out));
}

DbResult<std::string> MockTangoDbClient::lookup_alias(
    const std::unordered_map<std::string, std::string>& map,
    const std::string& alias,
    const char* kind) const {
    const auto it = map.find(alias);
    if (it == map.end()) {
        return DbError{ std::string(kind) + " alias not found: " + alias };
    }
    return it->second;
}

DbResult<PropValues> MockTangoDbClient::get_properties(const PropertyStore& store,
                                                      const std::string& owner,
                                                      const std::vector<std::string>& names) const {
    PropValues result;
    auto it = store.find(owner);
    const PropValues* props = it == store.end() ? nullptr : &it->second;
    result.reserve(names.size());
    for (const auto& name : names) {
        PropEntry entry;
        entry.name = name;
        if (props) {
            auto prop_it = std::find_if(props->begin(), props->end(),
                                        [&](const PropEntry& pe) { return pe.name == name; });
            if (prop_it != props->end()) {
                entry.values = prop_it->values;
            } else {
                entry.in_db = false;
            }
        } else {
            entry.in_db = false;
        }
        result.push_back(std::move(entry));
    }
    return result;
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_property_list(
    const PropertyStore& store, const std::string& owner, const std::string& wildcard) const {
    const auto it = store.find(owner);
    if (it == store.end()) return std::vector<std::string>{};

    std::vector<std::string> names;
    names.reserve(it->second.size());
    for (const auto& prop : it->second) {
        if (wildcard_match(wildcard, prop.name)) names.push_back(prop.name);
    }
    return unique_sorted(std::move(names));
}

DbResult<std::vector<DbHistoryEntry>> MockTangoDbClient::get_history(
    const HistoryStore& history, const std::string& owner, const std::string& property_name) const {
    const auto owner_it = history.find(owner);
    if (owner_it == history.end()) return std::vector<DbHistoryEntry>{};
    const auto prop_it = owner_it->second.find(property_name);
    if (prop_it == owner_it->second.end()) return std::vector<DbHistoryEntry>{};
    return prop_it->second;
}

void MockTangoDbClient::record_put(PropertyStore& store, HistoryStore& history,
                                   const std::string& owner, const std::vector<PropEntry>& props) {
    auto& table = store[owner];
    for (const auto& prop : props) {
        auto it = std::find_if(table.begin(), table.end(),
                               [&](const PropEntry& pe) { return pe.name == prop.name; });
        if (it == table.end()) {
            table.push_back(prop);
        } else {
            *it = prop;
        }

        auto& snapshots = history[owner][prop.name];
        snapshots.insert(snapshots.begin(), DbHistoryEntry{
            .timestamp = std::string(kNewestTimestamp),
            .property_name = prop.name,
            .values = prop.values,
            .is_deleted = false,
        });
    }
}

void MockTangoDbClient::record_delete(PropertyStore& store, HistoryStore& history,
                                      const std::string& owner,
                                      const std::vector<std::string>& keys) {
    auto it = store.find(owner);
    if (it == store.end()) return;

    for (const auto& key : keys) {
        auto prop_it = std::find_if(it->second.begin(), it->second.end(),
                                    [&](const PropEntry& pe) { return pe.name == key; });
        if (prop_it != it->second.end()) {
            it->second.erase(prop_it);
        }

        auto& snapshots = history[owner][key];
        snapshots.insert(snapshots.begin(), DbHistoryEntry{
            .timestamp = std::string(kNewestTimestamp),
            .property_name = key,
            .values = {},
            .is_deleted = true,
        });
    }
}

void MockTangoDbClient::seed_fixture() {
    server_names_ = { "Modbus", "PySerial", "TangoTest" };

    seed_device("Modbus/tra1", "Modbus", "sys/modbus/001", "Modbus", "modbus-host.local",
        PropValues{
            PropEntry{ "description", { "Fixture Modbus device" }, true },
            PropEntry{ "long_text", {
                "line 1", "line 2", "line 3", "line 4", "line 5",
                "line 6", "line 7", "line 8", "line 9", "line 10"
            }, true },
            PropEntry{ "units", { "V" }, true },
            PropEntry{ "limits", { "0", "100" }, true },
            PropEntry{ "is_polled", { "true" }, true },
            PropEntry{ "polling_period", { "1000" }, true },
            PropEntry{ "poll_old_factor", { "2" }, true },
            PropEntry{ "poll_ring_depth", { "16" }, true },
            PropEntry{ "polled_attr", { "temperature", "1000", "voltage", "2000" }, true },
            PropEntry{ "polled_cmd", { "Scan", "5000" }, true },
            PropEntry{ "non_auto_polled_attr", { "current", "250" }, true },
            PropEntry{ "non_auto_polled_cmd", { "Reset", "1500" }, true },
            PropEntry{ "logging_level", { "INFO" }, true },
            PropEntry{ "logging_target", { "console" }, true },
            PropEntry{ "current_logging_level", { "DEBUG" }, true },
            PropEntry{ "current_logging_target", { "file" }, true },
            PropEntry{ "logging_rft", { "1024" }, true },
            PropEntry{ "logging_path", { "/var/log/mock.log" }, true },
            PropEntry{ "is_archived", { "false" }, true },
            PropEntry{ "archiving_settings", { "mode", "none" }, true },
            PropEntry{ "group/timeout", { "5000" }, true },
            PropEntry{ "group/mode", { "automatic" }, true },
        });
    device_pipes_["sys/modbus/001"] = { "archive", "status" };
    live_device_summary_["sys/modbus/001"] = LiveDeviceSummary{
        .device_name = "sys/modbus/001",
        .class_name = "Modbus",
        .server_instance = "Modbus/tra1",
        .db_host = "modbus-host.local",
        .server_host = "modbus-host.local",
        .dev_type = "IDL:Tango/Device_5:1.0",
        .doc_url = "https://tango-controls.org/devices/modbus",
        .state_name = "ON",
        .status_text = "Device is running normally",
        .started_date = "11-05-2026 at 22:12:09",
        .stopped_date = "09-05-2026 at 08:27:06",
        .server_version = 10,
        .pid = 23620,
        .ping_us = 5238,
        .exported = true,
        .polling_status = {
            "Polled command name = State\n"
            "Polling period (mS) = 250\n"
            "Polling ring buffer depth = 10\n"
            "Time needed for the last commands reading (mS) = 5.238\n"
            "Data not updated since 114 mS\n"
            "Delta between last records (in mS) = 250, 249, 250, 249",
            "Polled command name = Status\n"
            "Polling period (mS) = 250\n"
            "Polling ring buffer depth = 10\n"
            "Time needed for the last commands reading (mS) = 5.238\n"
            "Data not updated since 114 mS\n"
            "Delta between last records (in mS) = 250, 249, 250, 249",
        },
    };
    seed_device("PySerial/com1", "PySerial", "sys/serial/001", "PySerial", "serial-host.local",
        PropValues{
            PropEntry{ "description", { "Fixture PySerial device" }, true },
            PropEntry{ "serial_port", { "/dev/ttyUSB0" }, true },
            PropEntry{ "baudrate", { "115200" }, true },
            PropEntry{ "labels", { "alpha", "beta" }, true },
            PropEntry{ "owner", { "controls" }, true },
        });
    device_pipes_["sys/serial/001"] = { "serial_in" };
    live_device_summary_["sys/serial/001"] = LiveDeviceSummary{
        .device_name = "sys/serial/001",
        .class_name = "PySerial",
        .server_instance = "PySerial/com1",
        .db_host = "serial-host.local",
        .server_host = "serial-host.local",
        .dev_type = "IDL:Tango/Device_5:1.0",
        .state_name = "STANDBY",
        .status_text = "Serial device waiting for requests",
        .started_date = "10-05-2026 at 09:00:00",
        .stopped_date = "",
        .server_version = 10,
        .pid = 14520,
        .ping_us = 4120,
        .exported = true,
    };
    seed_device("TangoTest/test", "TangoTest", "sys/test/001", "TangoTest", "test-host.local",
        PropValues{
            PropEntry{ "description", { "Fixture TangoTest device" }, true },
            PropEntry{ "mode", { "simulation" }, true },
            PropEntry{ "retries", { "3" }, true },
            PropEntry{ "calibration", { "1.0", "1.1", "1.2" }, true },
            PropEntry{ "labels", { "gamma", "delta" }, true },
        });
    device_pipes_["sys/test/001"] = { "state" };
    live_device_summary_["sys/test/001"] = LiveDeviceSummary{
        .device_name = "sys/test/001",
        .class_name = "TangoTest",
        .server_instance = "TangoTest/test",
        .db_host = "test-host.local",
        .server_host = "test-host.local",
        .dev_type = "IDL:Tango/Device_5:1.0",
        .state_name = "ON",
        .status_text = "TangoTest fixture online",
        .started_date = "12-05-2026 at 12:00:00",
        .stopped_date = "",
        .server_version = 10,
        .pid = 25100,
        .ping_us = 3100,
        .exported = true,
    };

    seed_class("Modbus",
        PropValues{
            PropEntry{ "class_version", { "1" }, true },
            PropEntry{ "driver", { "modbus-driver" }, true },
            PropEntry{ "scan_period", { "1000" }, true },
            PropEntry{ "polling", { "enabled" }, true },
            PropEntry{ "notes", { "fixture class" }, true },
        });
    seed_class("PySerial",
        PropValues{
            PropEntry{ "class_version", { "2" }, true },
            PropEntry{ "driver", { "serial-driver" }, true },
            PropEntry{ "scan_period", { "2000" }, true },
            PropEntry{ "polling", { "enabled" }, true },
            PropEntry{ "notes", { "fixture class" }, true },
        });
    seed_class("TangoTest",
        PropValues{
            PropEntry{ "class_version", { "3" }, true },
            PropEntry{ "driver", { "test-driver" }, true },
            PropEntry{ "scan_period", { "3000" }, true },
            PropEntry{ "polling", { "disabled" }, true },
            PropEntry{ "notes", { "fixture class" }, true },
        });

    seed_object("system/mock",
        PropValues{
            PropEntry{ "title", { "Mock system object" }, true },
            PropEntry{ "owner", { "platform" }, true },
            PropEntry{ "category", { "diagnostics" }, true },
            PropEntry{ "labels", { "ui", "fixture" }, true },
            PropEntry{ "enabled", { "true" }, true },
        });
    seed_object("system/diagnostics",
        PropValues{
            PropEntry{ "title", { "Diagnostics" }, true },
            PropEntry{ "owner", { "platform" }, true },
            PropEntry{ "category", { "monitoring" }, true },
            PropEntry{ "labels", { "history", "review" }, true },
            PropEntry{ "enabled", { "true" }, true },
        });

    device_alias_to_name_["my_device"] = "sys/modbus/001";
    device_alias_to_name_["backup_device"] = "sys/test/001";
    attribute_alias_to_name_["temperature_alias"] = "sys/modbus/001/temperature";
    attribute_alias_to_name_["state_alias"] = "sys/test/001/state";

    device_attr_props_["sys/modbus/001"] = {
        AttrPropEntry{
            "temperature",
            {
                PropEntry{ "label", { "Temperature" }, true },
                PropEntry{ "unit", { "C" }, true },
                PropEntry{ "rel_change", { "0.5" }, true },
                PropEntry{ "archive_period", { "5000" }, true },
                PropEntry{ "event_period", { "1000" }, true },
            },
        },
        AttrPropEntry{
            "voltage",
            {
                PropEntry{ "label", { "Voltage" }, true },
                PropEntry{ "unit", { "V" }, true },
                PropEntry{ "archive_rel_change", { "0.1" }, true },
                PropEntry{ "archive_period", { "10000" }, true },
            },
        },
    };
    class_attr_props_["Modbus"] = {
        AttrPropEntry{
            "temperature",
            {
                PropEntry{ "label", { "Temperature" }, true },
                PropEntry{ "unit", { "C" }, true },
                PropEntry{ "rel_change", { "1.0" }, true },
            },
        },
    };
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_server_name_list() {
    return unique_sorted(server_names_);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_instance_name_list(
    const std::string& server) {
    const auto it = instances_by_server_.find(server);
    if (it == instances_by_server_.end()) return std::vector<std::string>{};
    return unique_sorted(it->second);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_server_class_list(
    const std::string& server_instance) {
    const auto it = devices_by_server_instance_.find(server_instance);
    if (it == devices_by_server_instance_.end()) return std::vector<std::string>{};
    std::vector<std::string> classes;
    for (const auto& [_, class_name] : it->second) classes.push_back(class_name);
    return unique_sorted(std::move(classes));
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_class_list(
    const std::string& server_instance) {
    const auto it = devices_by_server_instance_.find(server_instance);
    if (it == devices_by_server_instance_.end()) return std::vector<std::string>{};
    std::vector<std::string> raw;
    raw.reserve(it->second.size() * 2);
    for (const auto& [device, class_name] : it->second) {
        raw.push_back(device);
        raw.push_back(class_name);
    }
    return raw;
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_domain(
    const std::string& wildcard) {
    std::vector<std::string> domains;
    for (const auto& [device_name, _] : device_class_by_name_) {
        const auto first = device_name.find('/');
        if (first == std::string::npos) continue;
        domains.push_back(device_name.substr(0, first));
    }
    std::vector<std::string> filtered;
    for (const auto& domain : domains) {
        if (wildcard_match(wildcard, domain)) filtered.push_back(domain);
    }
    return unique_sorted(std::move(filtered));
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_family(
    const std::string& domain, const std::string& wildcard) {
    std::vector<std::string> families;
    for (const auto& [device_name, _] : device_class_by_name_) {
        const auto first = device_name.find('/');
        const auto second = first == std::string::npos ? std::string::npos
                                                       : device_name.find('/', first + 1);
        if (first == std::string::npos || second == std::string::npos) continue;
        if (device_name.substr(0, first) != domain) continue;
        const std::string family = device_name.substr(first + 1, second - first - 1);
        if (wildcard_match(wildcard, family)) families.push_back(family);
    }
    return unique_sorted(std::move(families));
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_member(
    const std::string& domain, const std::string& family, const std::string& wildcard) {
    std::vector<std::string> members;
    for (const auto& [device_name, _] : device_class_by_name_) {
        const auto first = device_name.find('/');
        const auto second = first == std::string::npos ? std::string::npos
                                                       : device_name.find('/', first + 1);
        if (first == std::string::npos || second == std::string::npos) continue;
        const auto third = device_name.find('/', second + 1);
        if (device_name.substr(0, first) != domain) continue;
        if (device_name.substr(first + 1, second - first - 1) != family) continue;
        const std::string member = third == std::string::npos
            ? device_name.substr(second + 1)
            : device_name.substr(second + 1, third - second - 1);
        if (wildcard_match(wildcard, member)) members.push_back(member);
    }
    return unique_sorted(std::move(members));
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_alias_list(
    const std::string& filter) {
    std::vector<std::string> aliases;
    for (const auto& [alias, _] : device_alias_to_name_) {
        if (wildcard_match(filter, alias)) aliases.push_back(alias);
    }
    return unique_sorted(std::move(aliases));
}

DbResult<std::string> MockTangoDbClient::get_device_from_alias(const std::string& alias) {
    return lookup_alias(device_alias_to_name_, alias, "Device");
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_attribute_alias_list(
    const std::string& filter) {
    std::vector<std::string> aliases;
    for (const auto& [alias, _] : attribute_alias_to_name_) {
        if (wildcard_match(filter, alias)) aliases.push_back(alias);
    }
    return unique_sorted(std::move(aliases));
}

DbResult<std::string> MockTangoDbClient::get_attribute_from_alias(const std::string& alias) {
    return lookup_alias(attribute_alias_to_name_, alias, "Attribute");
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_object_list(
    const std::string& wildcard) {
    return lookup_names(object_names_, wildcard);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_object_property_list(
    const std::string& object_name, const std::string& wildcard) {
    return get_property_list(object_properties_, object_name, wildcard);
}

DbResult<std::vector<DbHistoryEntry>> MockTangoDbClient::get_device_property_history(
    const std::string& device, const std::string& property_name) {
    return get_history(device_history_, device, property_name);
}

DbResult<std::vector<DbHistoryEntry>> MockTangoDbClient::get_class_property_history(
    const std::string& class_name, const std::string& property_name) {
    return get_history(class_history_, class_name, property_name);
}

DbResult<std::vector<DbHistoryEntry>> MockTangoDbClient::get_object_property_history(
    const std::string& object_name, const std::string& property_name) {
    return get_history(object_history_, object_name, property_name);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_property_list(
    const std::string& device, const std::string& wildcard) {
    return get_property_list(device_properties_, device, wildcard);
}

DbResult<PropValues> MockTangoDbClient::get_device_properties(
    const std::string& device, const std::vector<std::string>& names) {
    return get_properties(device_properties_, device, names);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_class_property_list(
    const std::string& class_name, const std::string& wildcard) {
    return get_property_list(class_properties_, class_name, wildcard);
}

DbResult<PropValues> MockTangoDbClient::get_class_properties(
    const std::string& class_name, const std::vector<std::string>& names) {
    return get_properties(class_properties_, class_name, names);
}

DbResult<PropValues> MockTangoDbClient::get_object_properties(
    const std::string& object_name, const std::vector<std::string>& names) {
    return get_properties(object_properties_, object_name, names);
}

DbResult<std::string> MockTangoDbClient::get_server_host(const std::string& server_instance) {
    const auto it = server_host_by_instance_.find(server_instance);
    if (it == server_host_by_instance_.end()) {
        return DbError{ "Server instance not found: " + server_instance };
    }
    return it->second;
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_devices_for_class(
    const std::string& class_name) {
    const auto it = devices_by_class_.find(class_name);
    if (it == devices_by_class_.end()) return std::vector<std::string>{};
    return unique_sorted(it->second);
}

DbResult<std::string> MockTangoDbClient::get_device_host(const std::string& device_name) {
    const auto it = device_host_by_name_.find(device_name);
    if (it == device_host_by_name_.end()) {
        return DbError{ "Device not found: " + device_name };
    }
    return it->second;
}

DbResult<TangoDbClient::LiveDeviceSummary> MockTangoDbClient::get_live_device_summary(
    const std::string& device_name) {
    const auto it = live_device_summary_.find(device_name);
    if (it == live_device_summary_.end())
        return DbError{ "Device not found: " + device_name };
    return it->second;
}

DbResult<bool> MockTangoDbClient::device_exists(const std::string& device_name) {
    return device_class_by_name_.find(device_name) != device_class_by_name_.end();
}

DbVoidResult MockTangoDbClient::put_device_properties(const std::string& device,
                                                      const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    ++put_calls_;
    if (error_on_put_) {
        error_on_put_ = false;
        return DbError{ "Mock put failure" };
    }
    record_put(device_properties_, device_history_, device, props);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::delete_device_properties(const std::string& device,
                                                         const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    ++delete_calls_;
    record_delete(device_properties_, device_history_, device, keys);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::put_class_properties(const std::string& class_name,
                                                     const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    ++put_calls_;
    if (error_on_put_) {
        error_on_put_ = false;
        return DbError{ "Mock put failure" };
    }
    record_put(class_properties_, class_history_, class_name, props);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::delete_class_properties(const std::string& class_name,
                                                        const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    ++delete_calls_;
    record_delete(class_properties_, class_history_, class_name, keys);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::put_object_properties(const std::string& object,
                                                      const std::vector<PropEntry>& props) {
    if (props.empty()) return std::nullopt;
    ++put_calls_;
    if (error_on_put_) {
        error_on_put_ = false;
        return DbError{ "Mock put failure" };
    }
    record_put(object_properties_, object_history_, object, props);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::delete_object_properties(const std::string& object,
                                                         const std::vector<std::string>& keys) {
    if (keys.empty()) return std::nullopt;
    ++delete_calls_;
    record_delete(object_properties_, object_history_, object, keys);
    return std::nullopt;
}

// ── Attribute property mock implementation ────────────────────────────────────

void MockTangoDbClient::seed_attr_props(const std::string& owner, const AttrPropList& attrs) {
    device_attr_props_[owner] = attrs;
}

// Returns attribute names stored for the given owner key.
static std::vector<std::string> attr_names_from(
    const std::unordered_map<std::string, TangoDbClient::AttrPropList>& store,
    const std::string& owner) {
    auto it = store.find(owner);
    if (it == store.end()) return {};
    std::vector<std::string> names;
    names.reserve(it->second.size());
    for (const auto& e : it->second)
        names.push_back(e.attr_name);
    return names;
}

// Returns the subset of stored entries whose attr_name is in attr_names.
static TangoDbClient::AttrPropList attr_props_for(
    const std::unordered_map<std::string, TangoDbClient::AttrPropList>& store,
    const std::string& owner,
    const std::vector<std::string>& attr_names) {
    auto it = store.find(owner);
    if (it == store.end()) return {};
    TangoDbClient::AttrPropList result;
    for (const auto& name : attr_names)
        for (const auto& entry : it->second)
            if (entry.attr_name == name) { result.push_back(entry); break; }
    return result;
}

// Upserts attrs into the store (merges props for existing attributes).
static void put_attrs(
    std::unordered_map<std::string, TangoDbClient::AttrPropList>& store,
    const std::string& owner, const TangoDbClient::AttrPropList& attrs) {
    auto& list = store[owner];
    for (const auto& ae : attrs) {
        bool found = false;
        for (auto& existing : list) {
            if (existing.attr_name != ae.attr_name) continue;
            for (const auto& pe : ae.props) {
                bool pf = false;
                for (auto& ep : existing.props) {
                    if (ep.name == pe.name) { ep = pe; pf = true; break; }
                }
                if (!pf) existing.props.push_back(pe);
            }
            found = true;
            break;
        }
        if (!found) list.push_back(ae);
    }
}

// Removes entries whose attr_name is in attr_names.
static void delete_attrs(
    std::unordered_map<std::string, TangoDbClient::AttrPropList>& store,
    const std::string& owner, const std::vector<std::string>& attr_names) {
    auto it = store.find(owner);
    if (it == store.end()) return;
    auto& list = it->second;
    list.erase(std::remove_if(list.begin(), list.end(),
        [&](const TangoDbClient::AttrPropEntry& e) {
            return std::find(attr_names.begin(), attr_names.end(), e.attr_name)
                   != attr_names.end();
        }), list.end());
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_attribute_list(
    const std::string& device) {
    return attr_names_from(device_attr_props_, device);
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_live_attribute_names(
    const std::string&) {
    return DbError{ "device offline" };
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_live_command_names(
    const std::string&) {
    return DbError{ "device offline" };
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_device_pipe_list(
    const std::string& device) {
    const auto it = device_pipes_.find(device);
    if (it == device_pipes_.end()) return std::vector<std::string>{};
    return unique_sorted(it->second);
}

DbResult<TangoDbClient::AttrPropList> MockTangoDbClient::get_device_attribute_properties(
    const std::string& device, const std::vector<std::string>& attr_names) {
    return attr_props_for(device_attr_props_, device, attr_names);
}

DbVoidResult MockTangoDbClient::put_device_attribute_properties(
    const std::string& device, const AttrPropList& attrs) {
    ++put_calls_;
    put_attrs(device_attr_props_, device, attrs);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::delete_device_attribute_properties(
    const std::string& device, const std::vector<std::string>& attr_names) {
    ++delete_calls_;
    delete_attrs(device_attr_props_, device, attr_names);
    return std::nullopt;
}

DbResult<std::vector<std::string>> MockTangoDbClient::get_class_attribute_list(
    const std::string& class_name) {
    return attr_names_from(class_attr_props_, class_name);
}

DbResult<TangoDbClient::AttrPropList> MockTangoDbClient::get_class_attribute_properties(
    const std::string& class_name, const std::vector<std::string>& attr_names) {
    return attr_props_for(class_attr_props_, class_name, attr_names);
}

DbVoidResult MockTangoDbClient::put_class_attribute_properties(
    const std::string& class_name, const AttrPropList& attrs) {
    ++put_calls_;
    put_attrs(class_attr_props_, class_name, attrs);
    return std::nullopt;
}

DbVoidResult MockTangoDbClient::delete_class_attribute_properties(
    const std::string& class_name, const std::vector<std::string>& attr_names) {
    ++delete_calls_;
    delete_attrs(class_attr_props_, class_name, attr_names);
    return std::nullopt;
}

}  // namespace tango
