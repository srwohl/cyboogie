#include "TangoDbClient.hpp"

#include <tango/tango.h>

#include <spdlog/spdlog.h>

namespace tango {

TangoDbClient::TangoDbClient(TangoConnection& conn) : conn_(conn) {}

DbError TangoDbClient::not_connected() const {
    return DbError{ "Not connected to TANGO database" };
}

// Helper: extract string vector from DbDatum
static std::vector<std::string> datum_to_strings(Tango::DbDatum& datum) {
    std::vector<std::string> result;
    datum >> result;
    return result;
}

DbResult<std::vector<std::string>> TangoDbClient::get_server_name_list() {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_server_name_list();
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_instance_name_list(
    const std::string& server) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_instance_name_list(server);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_server_class_list(
    const std::string& server_instance) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_server_class_list(server_instance);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_class_list(
    const std::string& server_instance) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_class_list(server_instance);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_domain(
    const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_domain(wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_family(
    const std::string& domain, const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_family(domain + "/" + wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_member(
    const std::string& domain, const std::string& family, const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum =
            conn_.db()->get_device_member(domain + "/" + family + "/" + wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_alias_list(
    const std::string& filter) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_alias_list(filter);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::string> TangoDbClient::get_device_from_alias(const std::string& alias) {
    if (!conn_.db()) return not_connected();
    try {
        std::string device_name;
        conn_.db()->get_device_from_alias(alias, device_name);
        return device_name;
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_attribute_alias_list(
    const std::string& filter) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_attribute_alias_list(filter);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::string> TangoDbClient::get_attribute_from_alias(const std::string& alias) {
    if (!conn_.db()) return not_connected();
    try {
        std::string attribute_name;
        conn_.db()->get_attribute_from_alias(alias, attribute_name);
        return attribute_name;
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_object_list(const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_object_list(wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_object_property_list(
    const std::string& object_name, const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_object_property_list(object_name, wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_device_property_list(
    const std::string& device, const std::string& wildcard) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_property_list(device, wildcard);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::string> TangoDbClient::get_server_host(const std::string& server_instance) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum hosts_datum = conn_.db()->get_host_list("*");
        auto hosts = datum_to_strings(hosts_datum);
        for (const auto& host : hosts) {
            Tango::DbDatum servers_datum = conn_.db()->get_host_server_list(host);
            auto servers = datum_to_strings(servers_datum);
            for (const auto& server : servers) {
                if (server == server_instance) {
                    return host;
                }
            }
        }
        return DbError{ "Server instance not found in host/server map: " + server_instance };
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::vector<std::string>> TangoDbClient::get_devices_for_class(const std::string& class_name) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDatum datum = conn_.db()->get_device_name("*", class_name);
        return datum_to_strings(datum);
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<std::string> TangoDbClient::get_device_host(const std::string& device_name) {
    if (!conn_.db()) return not_connected();
    try {
        Tango::DbDevFullInfo info = conn_.db()->get_device_info(device_name);
        return info.host;
    } catch (const Tango::DevFailed& e) {
        return DbError{ e.errors[0].desc.in() };
    }
}

DbResult<bool> TangoDbClient::device_exists(const std::string& device_name) {
    if (!conn_.db()) return not_connected();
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
