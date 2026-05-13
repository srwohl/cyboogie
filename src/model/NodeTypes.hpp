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

enum class NodeIcon {
    ServerRoot,
    Server,
    Instance,
    Class,
    Device,
    Loading,
    Error,
};

// Task sub-nodes shown under device nodes (Jive-style panel separation)
struct DevicePropertiesTaskNode      { std::string device_name; };
struct DevicePollingTaskNode         { std::string device_name; };
struct DeviceEventTaskNode           { std::string device_name; };
struct DeviceAttributeConfigTaskNode { std::string device_name; };
struct DeviceLoggingTaskNode         { std::string device_name; };
struct DevicePipeTaskNode            { std::string device_name; };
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
    DeviceEventTaskNode,
    DeviceAttributeConfigTaskNode,
    DeviceLoggingTaskNode,
    DevicePipeTaskNode,
    ClassPropertiesTaskNode,
    ClassAttributeConfigTaskNode,
    SubDevicePropertiesTaskNode,
    LoadingNode,
    ErrorNode
>;

}  // namespace tango
