#pragma once
#include <string>
#include <variant>

namespace tango {

struct ServerRootNode {};
struct CollectionRootNode {};
struct DeviceRootNode {};
struct ClassRootNode {};
struct AliasRootNode {};
struct AttributeAliasRootNode {};
struct FreePropertyRootNode {};

struct ServerNameNode {
    std::string server_name;
};

struct InstanceNode {
    std::string server_name;
    std::string instance_name;

    std::string full_name() const { return server_name + "/" + instance_name; }
};

struct ClassInServerNode {
    std::string server_instance;  // e.g. "Modbus/tra1"
    std::string class_name;
};

struct DeviceInServerNode {
    std::string device_name;       // e.g. "domain/family/member"
    std::string server_instance;
    std::string class_name;
};

struct DeviceDomainNode {
    std::string domain_name;
};

struct DeviceFamilyNode {
    std::string domain_name;
    std::string family_name;
};

struct DeviceMemberNode {
    std::string domain_name;
    std::string family_name;
    std::string member_name;

    std::string full_name() const { return domain_name + "/" + family_name + "/" + member_name; }
};

struct ClassNameNode {
    std::string class_name;
};

struct DeviceInClassNode {
    std::string class_name;
    std::string device_name;
};

struct DeviceAliasNode {
    std::string alias;
    std::string device_name;
};

struct AttributeAliasNode {
    std::string alias;
    std::string attribute_name;
};

struct FreePropertyObjectNode {
    std::string object_name;
};

struct FreePropertyNameNode {
    std::string object_name;
    std::string property_name;
};

// Task sub-nodes shown under device nodes (Jive-style panel separation)
struct DevicePropertiesTaskNode      { std::string device_name; };
struct DevicePollingTaskNode         { std::string device_name; };
struct DeviceEventsTaskNode          { std::string device_name; };
struct DeviceAttributeConfigTaskNode { std::string device_name; };
struct DeviceLoggingTaskNode         { std::string device_name; };
struct ClassPropertiesTaskNode       { std::string class_name;  };
struct ClassAttributeConfigTaskNode  { std::string class_name;  };

// Mirrors Jive's TaskSubDevicePropertyNode: device properties whose DB key
// starts with sub_prefix + "/". Shown as children of DevicePropertiesTaskNode
// when the property list contains grouped keys (e.g. "network/timeout").
struct SubDevicePropertiesTaskNode {
    std::string device_name;
    std::string sub_prefix;  // "groupname" (no trailing slash)
};

// Placeholder node shown while children are loading
struct LoadingNode {};

// Error node shown when a load fails
struct ErrorNode {
    std::string message;
};

enum class Tab : int {
    Collection  = 0,
    Server      = 1,
    Device      = 2,
    Class       = 3,
    Alias       = 4,
    AttAlias    = 5,
    Property    = 6,
    Count       = 7
};
constexpr int kTabCount = static_cast<int>(Tab::Count);

using NodeData = std::variant<
    ServerRootNode,
    CollectionRootNode,
    DeviceRootNode,
    ClassRootNode,
    AliasRootNode,
    AttributeAliasRootNode,
    FreePropertyRootNode,
    ServerNameNode,
    InstanceNode,
    ClassInServerNode,
    DeviceInServerNode,
    DeviceDomainNode,
    DeviceFamilyNode,
    DeviceMemberNode,
    ClassNameNode,
    DeviceInClassNode,
    DeviceAliasNode,
    AttributeAliasNode,
    FreePropertyObjectNode,
    FreePropertyNameNode,
    DevicePropertiesTaskNode,
    DevicePollingTaskNode,
    DeviceEventsTaskNode,
    DeviceAttributeConfigTaskNode,
    DeviceLoggingTaskNode,
    ClassPropertiesTaskNode,
    ClassAttributeConfigTaskNode,
    SubDevicePropertiesTaskNode,
    LoadingNode,
    ErrorNode
>;

// Returns a human-readable type label for display/debugging.
inline const char* node_type_name(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> const char* {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, ServerRootNode>)     return "ServerRoot";
            if constexpr (std::is_same_v<T, CollectionRootNode>) return "CollectionRoot";
            if constexpr (std::is_same_v<T, DeviceRootNode>)     return "DeviceRoot";
            if constexpr (std::is_same_v<T, ClassRootNode>)      return "ClassRoot";
            if constexpr (std::is_same_v<T, AliasRootNode>)      return "AliasRoot";
            if constexpr (std::is_same_v<T, AttributeAliasRootNode>) return "AttributeAliasRoot";
            if constexpr (std::is_same_v<T, FreePropertyRootNode>) return "FreePropertyRoot";
            if constexpr (std::is_same_v<T, ServerNameNode>)     return "Server";
            if constexpr (std::is_same_v<T, InstanceNode>)       return "Instance";
            if constexpr (std::is_same_v<T, ClassInServerNode>)  return "Class";
            if constexpr (std::is_same_v<T, DeviceInServerNode>) return "Device";
            if constexpr (std::is_same_v<T, DeviceDomainNode>)   return "Domain";
            if constexpr (std::is_same_v<T, DeviceFamilyNode>)   return "Family";
            if constexpr (std::is_same_v<T, DeviceMemberNode>)   return "Member";
            if constexpr (std::is_same_v<T, ClassNameNode>)      return "Class";
            if constexpr (std::is_same_v<T, DeviceInClassNode>)  return "DeviceInClass";
            if constexpr (std::is_same_v<T, DeviceAliasNode>)    return "DeviceAlias";
            if constexpr (std::is_same_v<T, AttributeAliasNode>) return "AttributeAlias";
            if constexpr (std::is_same_v<T, FreePropertyObjectNode>) return "PropertyObject";
            if constexpr (std::is_same_v<T, FreePropertyNameNode>) return "Property";
            if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>)      return "DeviceProperties";
            if constexpr (std::is_same_v<T, DevicePollingTaskNode>)         return "DevicePolling";
            if constexpr (std::is_same_v<T, DeviceEventsTaskNode>)          return "DeviceEvents";
            if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>) return "DeviceAttributeConfig";
            if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>)         return "DeviceLogging";
            if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>)       return "ClassProperties";
            if constexpr (std::is_same_v<T, ClassAttributeConfigTaskNode>)  return "ClassAttributeConfig";
            if constexpr (std::is_same_v<T, SubDevicePropertiesTaskNode>)   return "SubDeviceProperties";
            if constexpr (std::is_same_v<T, LoadingNode>)        return "Loading";
            if constexpr (std::is_same_v<T, ErrorNode>)          return "Error";
            return "Unknown";
        },
        data);
}

}  // namespace tango
