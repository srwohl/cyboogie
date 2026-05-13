#include "NodePresentation.hpp"

#include <type_traits>
#include <variant>

namespace tango {

namespace {

constexpr unsigned int pack_rgba(unsigned char r, unsigned char g, unsigned char b,
                                 unsigned char a = 255) {
    return (static_cast<unsigned int>(a) << 24)
         | (static_cast<unsigned int>(b) << 16)
         | (static_cast<unsigned int>(g) << 8)
         | static_cast<unsigned int>(r);
}

template <typename T>
constexpr bool is_task_node_v =
    std::is_same_v<T, DevicePropertiesTaskNode>
    || std::is_same_v<T, DevicePollingTaskNode>
    || std::is_same_v<T, DeviceEventTaskNode>
    || std::is_same_v<T, DeviceAttributeConfigTaskNode>
    || std::is_same_v<T, DeviceLoggingTaskNode>
    || std::is_same_v<T, DevicePipeTaskNode>
    || std::is_same_v<T, ClassPropertiesTaskNode>
    || std::is_same_v<T, ClassAttributeConfigTaskNode>
    || std::is_same_v<T, SubDevicePropertiesTaskNode>;

}  // namespace

std::optional<ClipboardSpec> clipboard_spec_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> std::optional<ClipboardSpec> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DeviceInServerNode>
                       || std::is_same_v<T, DeviceInClassNode>) {
                return ClipboardSpec{ "Copy device name", n.device_name };
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                return ClipboardSpec{ "Copy device name", n.full_name() };
            } else if constexpr (std::is_same_v<T, DeviceAliasNode>
                              || std::is_same_v<T, AttributeAliasNode>) {
                return ClipboardSpec{ "Copy alias", n.alias };
            } else if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                return ClipboardSpec{ "Copy property name", n.property_name };
            }
            return std::nullopt;
        },
        data);
}

std::string stable_id_for(const NodeData& data) {
    return std::visit(
        [&](const auto& n) -> std::string {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, ServerRootNode>) return "server_root";
            else if constexpr (std::is_same_v<T, CollectionRootNode>) return "collection_root";
            else if constexpr (std::is_same_v<T, DeviceRootNode>) return "device_root";
            else if constexpr (std::is_same_v<T, ClassRootNode>) return "class_root";
            else if constexpr (std::is_same_v<T, AliasRootNode>) return "alias_root";
            else if constexpr (std::is_same_v<T, AttributeAliasRootNode>) return "attribute_alias_root";
            else if constexpr (std::is_same_v<T, FreePropertyRootNode>) return "free_property_root";
            else if constexpr (std::is_same_v<T, ServerNameNode>) return "server:" + n.server_name;
            else if constexpr (std::is_same_v<T, InstanceNode>) return "instance:" + n.full_name();
            else if constexpr (std::is_same_v<T, ClassInServerNode>) return "server_class:" + n.server_instance + "/" + n.class_name;
            else if constexpr (std::is_same_v<T, DeviceInServerNode>) return "server_device:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceDomainNode>) return "domain:" + n.domain_name;
            else if constexpr (std::is_same_v<T, DeviceFamilyNode>) return "family:" + n.domain_name + "/" + n.family_name;
            else if constexpr (std::is_same_v<T, DeviceMemberNode>) return "member:" + n.full_name();
            else if constexpr (std::is_same_v<T, ClassNameNode>) return "class:" + n.class_name;
            else if constexpr (std::is_same_v<T, DeviceInClassNode>) return "class_device:" + n.class_name + "/" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceAliasNode>) return "alias:" + n.alias;
            else if constexpr (std::is_same_v<T, AttributeAliasNode>) return "att_alias:" + n.alias;
            else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) return "object:" + n.object_name;
            else if constexpr (std::is_same_v<T, FreePropertyNameNode>) return "property:" + n.object_name + "/" + n.property_name;
            else if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>) return "device_props:" + n.device_name;
            else if constexpr (std::is_same_v<T, DevicePollingTaskNode>) return "device_polling:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceEventTaskNode>) return "device_events:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>) return "device_attconf:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>) return "device_logging:" + n.device_name;
            else if constexpr (std::is_same_v<T, DevicePipeTaskNode>) return "device_pipes:" + n.device_name;
            else if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>) return "class_props:" + n.class_name;
            else if constexpr (std::is_same_v<T, ClassAttributeConfigTaskNode>) return "class_attconf:" + n.class_name;
            else if constexpr (std::is_same_v<T, SubDevicePropertiesTaskNode>) return "subdevice_props:" + n.device_name + "/" + n.sub_prefix;
            else if constexpr (std::is_same_v<T, LoadingNode>) return "loading";
            else if constexpr (std::is_same_v<T, ErrorNode>) return "error:" + n.message;
            else return {};
        },
        data);
}

unsigned int default_text_color_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> unsigned int {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, ServerRootNode>
                       || std::is_same_v<T, CollectionRootNode>
                       || std::is_same_v<T, DeviceRootNode>
                       || std::is_same_v<T, ClassRootNode>
                       || std::is_same_v<T, AliasRootNode>
                       || std::is_same_v<T, AttributeAliasRootNode>
                       || std::is_same_v<T, FreePropertyRootNode>) {
                return pack_rgba(102, 212, 207);
            }
            if constexpr (std::is_same_v<T, ServerNameNode>) return pack_rgba(255, 159, 10);
            if constexpr (std::is_same_v<T, InstanceNode>) return pack_rgba(191, 90, 242);
            if constexpr (std::is_same_v<T, ClassInServerNode> || std::is_same_v<T, ClassNameNode>) {
                return pack_rgba(94, 92, 230);
            }
            if constexpr (std::is_same_v<T, DeviceInServerNode>
                       || std::is_same_v<T, DeviceMemberNode>
                       || std::is_same_v<T, DeviceInClassNode>) {
                return pack_rgba(48, 209, 88);
            }
            if constexpr (std::is_same_v<T, DeviceAliasNode>
                       || std::is_same_v<T, AttributeAliasNode>) {
                return pack_rgba(255, 214, 10);
            }
            if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                return pack_rgba(102, 212, 207, 160);
            }
            if constexpr (is_task_node_v<T>) {
                return 0;
            }
            return 0;
        },
        data);
}

bool is_error_node(const NodeData& data) noexcept {
    return std::holds_alternative<ErrorNode>(data);
}

}  // namespace tango
