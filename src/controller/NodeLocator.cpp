#include "NodeLocator.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "db/TangoDbClient.hpp"

namespace tango {

namespace {

constexpr int kServerTab = 1;
constexpr int kDeviceTab = 2;
constexpr int kClassTab = 3;
constexpr int kAliasTab = 4;
constexpr int kAttributeAliasTab = 5;
constexpr int kPropertyTab = 6;

std::string trim_copy(std::string_view value) {
    std::string out(value);
    auto not_space = [](unsigned char ch) { return !std::isspace(ch); };
    out.erase(out.begin(), std::find_if(out.begin(), out.end(), not_space));
    out.erase(std::find_if(out.rbegin(), out.rend(), not_space).base(), out.end());
    return out;
}

std::optional<std::pair<std::string, std::string>> split_device_name(std::string_view device_name) {
    const size_t first = device_name.find('/');
    if (first == std::string_view::npos) return std::nullopt;
    const size_t second = device_name.find('/', first + 1);
    if (second == std::string_view::npos) return std::nullopt;
    return std::pair<std::string, std::string>{
        std::string(device_name.substr(0, first)),
        std::string(device_name.substr(first + 1, second - first - 1))
    };
}

std::optional<std::string> device_from_attribute_name(std::string_view attribute_name) {
    const size_t last = attribute_name.rfind('/');
    if (last == std::string_view::npos) return std::nullopt;
    const std::string_view device = attribute_name.substr(0, last);
    if (split_device_name(device).has_value()) return std::string(device);
    return std::nullopt;
}

NodeLocation make_device_location(const std::string& device_name) {
    auto split = split_device_name(device_name);
    NodeLocation location;
    location.tab = kDeviceTab;
    location.display_path = "Devices > " + device_name;
    location.stable_path_id = "member:" + device_name;
    location.reveal_path_ids = { "device_root" };
    if (split) {
        const std::string family_path = split->first + "/" + split->second;
        location.reveal_path_ids.push_back("domain:" + split->first);
        location.reveal_path_ids.push_back("family:" + family_path);
    }
    location.reveal_path_ids.push_back(location.stable_path_id);
    return location;
}

NodeLocation make_alias_location(const std::string& alias_name) {
    return NodeLocation{
        .tab = kAliasTab,
        .display_path = "Device Aliases > " + alias_name,
        .stable_path_id = "alias:" + alias_name,
        .reveal_path_ids = { "alias_root", "alias:" + alias_name },
    };
}

NodeLocation make_attribute_alias_location(const std::string& alias_name) {
    return NodeLocation{
        .tab = kAttributeAliasTab,
        .display_path = "Attribute Aliases > " + alias_name,
        .stable_path_id = "att_alias:" + alias_name,
        .reveal_path_ids = { "attribute_alias_root", "att_alias:" + alias_name },
    };
}

NodeLocation make_class_location(const std::string& class_name) {
    return NodeLocation{
        .tab = kClassTab,
        .display_path = "Classes > " + class_name,
        .stable_path_id = "class:" + class_name,
        .reveal_path_ids = { "class_root", "class:" + class_name },
    };
}

NodeLocation make_property_location(const std::string& object_name, const std::string& property_name) {
    return NodeLocation{
        .tab = kPropertyTab,
        .display_path = "Free Properties > " + object_name + " > " + property_name,
        .stable_path_id = "property:" + object_name + "/" + property_name,
        .reveal_path_ids = {
            "free_property_root",
            "object:" + object_name,
            "property:" + object_name + "/" + property_name,
        },
    };
}

struct ServerDeviceMatch {
    std::string server_name;
    std::string instance_name;
    std::string class_name;
};

std::optional<ServerDeviceMatch> find_server_device_match(TangoDbClient& db_client,
                                                          std::string_view device_name) {
    auto servers_result = db_client.get_server_name_list();
    if (std::holds_alternative<DbError>(servers_result)) return std::nullopt;

    const auto& servers = std::get<std::vector<std::string>>(servers_result);
    for (const auto& server : servers) {
        auto instances_result = db_client.get_instance_name_list(server);
        if (std::holds_alternative<DbError>(instances_result)) continue;

        const auto& instances = std::get<std::vector<std::string>>(instances_result);
        for (const auto& instance : instances) {
            const std::string server_instance = server + "/" + instance;
            auto device_class_result = db_client.get_device_class_list(server_instance);
            if (std::holds_alternative<DbError>(device_class_result)) continue;

            const auto& raw = std::get<std::vector<std::string>>(device_class_result);
            for (size_t i = 0; i + 1 < raw.size(); i += 2) {
                if (raw[i] == device_name) {
                    return ServerDeviceMatch{
                        .server_name = server,
                        .instance_name = instance,
                        .class_name = raw[i + 1],
                    };
                }
            }
        }
    }

    return std::nullopt;
}

NodeLocation make_server_location(const ServerDeviceMatch& match, const std::string& device_name) {
    const std::string server_instance = match.server_name + "/" + match.instance_name;
    return NodeLocation{
        .tab = kServerTab,
        .display_path = "Servers > " + match.server_name + " > " + match.instance_name + " > "
                      + match.class_name + " > " + device_name,
        .stable_path_id = "server_device:" + device_name,
        .reveal_path_ids = {
            "server_root",
            "server:" + match.server_name,
            "instance:" + server_instance,
            "server_class:" + server_instance + "/" + match.class_name,
            "server_device:" + device_name,
        },
    };
}

}  // namespace

NodeLocator::NodeLocator(TangoDbClient& db_client) : db_client_(db_client) {}

std::optional<NodeLocation> NodeLocator::locate_query(std::string_view query) const {
    const std::string trimmed = trim_copy(query);
    if (trimmed.empty()) return std::nullopt;

    if (trimmed.rfind("alias:", 0) == 0) {
        return make_alias_location(trimmed.substr(6));
    }
    if (trimmed.rfind("att:", 0) == 0 || trimmed.rfind("att_alias:", 0) == 0) {
        const size_t offset = trimmed.rfind(':');
        return make_attribute_alias_location(trimmed.substr(offset + 1));
    }
    if (trimmed.rfind("class:", 0) == 0) {
        return make_class_location(trimmed.substr(6));
    }
    if (trimmed.rfind("prop:", 0) == 0) {
        const std::string tail = trimmed.substr(5);
        const size_t slash = tail.find('/');
        if (slash != std::string::npos && slash + 1 < tail.size()) {
            return make_property_location(tail.substr(0, slash), tail.substr(slash + 1));
        }
    }
    if (trimmed.rfind("dserver/", 0) == 0) {
        if (auto admin = locate_server_admin(trimmed)) return admin;
        return make_device_location(trimmed);
    }

    if (split_device_name(trimmed).has_value()) {
        return make_device_location(trimmed);
    }

    if (trimmed.find('/') != std::string::npos) {
        const size_t slash = trimmed.find('/');
        return NodeLocation{
            .tab = kServerTab,
            .display_path = "Servers > " + trimmed,
            .stable_path_id = "instance:" + trimmed,
            .reveal_path_ids = {
                "server_root",
                "server:" + trimmed.substr(0, slash),
                "instance:" + trimmed,
            },
        };
    }

    return make_alias_location(trimmed);
}

std::optional<NodeLocation> NodeLocator::locate_device(std::string_view device_name) const {
    if (!split_device_name(device_name).has_value()) return std::nullopt;
    return make_device_location(std::string(device_name));
}

std::optional<NodeLocation> NodeLocator::locate_server_admin(std::string_view server_instance) const {
    std::string admin_device = std::string(server_instance);
    if (admin_device.rfind("dserver/", 0) != 0) admin_device = "dserver/" + admin_device;
    return make_device_location(admin_device);
}

std::optional<NodeLocation> NodeLocator::locate_related(const NodeData& node) const {
    return std::visit(
        [&](const auto& value) -> std::optional<NodeLocation> {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, DeviceAliasNode>) {
                return locate_device(value.device_name);
            } else if constexpr (std::is_same_v<T, AttributeAliasNode>) {
                if (auto device = device_from_attribute_name(value.attribute_name)) {
                    return locate_device(*device);
                }
                return std::nullopt;
            } else if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                return locate_device(value.device_name);
            } else if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                return locate_server_for_device(value.device_name);
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                return locate_server_for_device(value.full_name());
            } else if constexpr (std::is_same_v<T, InstanceNode>) {
                return locate_server_admin(value.full_name());
            } else {
                return std::nullopt;
            }
        },
        node);
}

std::optional<NodeLocation> NodeLocator::locate_server_for_device(std::string_view device_name) const {
    auto match = find_server_device_match(db_client_, device_name);
    if (!match) return std::nullopt;
    return make_server_location(*match, std::string(device_name));
}

}  // namespace tango
