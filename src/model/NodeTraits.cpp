#include "NodeTraits.hpp"

#include <type_traits>
#include <variant>

namespace tango {

namespace {

template <typename... Ts>
struct Overload : Ts... {
    using Ts::operator()...;
};

template <typename... Ts>
Overload(Ts...) -> Overload<Ts...>;

}  // namespace

std::optional<SelectionGroup> selection_group_for(const NodeData& data) noexcept {
    return std::visit(
        [](const auto& n) -> std::optional<SelectionGroup> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, InstanceNode>) {
                return SelectionGroup::Instance;
            } else if constexpr (std::is_same_v<T, DeviceInServerNode>
                                 || std::is_same_v<T, DeviceMemberNode>
                                 || std::is_same_v<T, DeviceInClassNode>) {
                return SelectionGroup::Device;
            } else if constexpr (std::is_same_v<T, ClassNameNode>
                                 || std::is_same_v<T, ClassInServerNode>) {
                return SelectionGroup::Class;
            } else if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                return SelectionGroup::FreeProperty;
            } else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) {
                return SelectionGroup::FreePropertyObject;
            }
            return std::nullopt;
        },
        data);
}

std::optional<SelectionTarget> selection_target_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> std::optional<SelectionTarget> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, InstanceNode>) {
                return SelectionTarget{ InstanceSelection{ n.server_name, n.instance_name } };
            } else if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                return SelectionTarget{ DeviceSelection{ n.device_name, n.server_instance } };
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                return SelectionTarget{ DeviceSelection{ n.full_name(), {} } };
            } else if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                return SelectionTarget{ DeviceSelection{ n.device_name, {} } };
            } else if constexpr (std::is_same_v<T, ClassNameNode>) {
                return SelectionTarget{ ClassSelection{ n.class_name } };
            } else if constexpr (std::is_same_v<T, ClassInServerNode>) {
                return SelectionTarget{ ClassSelection{ n.class_name } };
            } else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) {
                return SelectionTarget{ FreePropertySelection{ n.object_name } };
            }
            return std::nullopt;
        },
        data);
}

std::optional<DeviceRuntimeTarget> device_runtime_target_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> std::optional<DeviceRuntimeTarget> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                return DeviceRuntimeTarget{ n.device_name, n.server_instance, n.class_name };
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                return DeviceRuntimeTarget{ n.full_name(), {}, {} };
            } else if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, n.class_name };
            } else if constexpr (std::is_same_v<T, DeviceAliasNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DevicePollingTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DeviceEventTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, DevicePipeTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            } else if constexpr (std::is_same_v<T, SubDevicePropertiesTaskNode>) {
                return DeviceRuntimeTarget{ n.device_name, {}, {} };
            }
            return std::nullopt;
        },
        data);
}

std::optional<PropertySurface> property_surface_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> std::optional<PropertySurface> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>) {
                return PropertySurface{ PropertyLoader::Kind::Device, n.device_name, {}, true };
            } else if constexpr (std::is_same_v<T, SubDevicePropertiesTaskNode>) {
                return PropertySurface{ PropertyLoader::Kind::SubDevice, n.device_name, n.sub_prefix, true };
            } else if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>) {
                return PropertySurface{ PropertyLoader::Kind::Class, n.class_name, {}, true };
            } else if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                return PropertySurface{ PropertyLoader::Kind::Device, n.device_name, {}, true };
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                return PropertySurface{ PropertyLoader::Kind::Device, n.full_name(), {}, true };
            } else if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                return PropertySurface{ PropertyLoader::Kind::Device, n.device_name, {}, true };
            } else if constexpr (std::is_same_v<T, DeviceAliasNode>) {
                return PropertySurface{ PropertyLoader::Kind::Device, n.device_name, {}, false };
            } else if constexpr (std::is_same_v<T, ClassNameNode>) {
                return PropertySurface{ PropertyLoader::Kind::Class, n.class_name, {}, true };
            } else if constexpr (std::is_same_v<T, ClassInServerNode>) {
                return PropertySurface{ PropertyLoader::Kind::Class, n.class_name, {}, true };
            } else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) {
                return PropertySurface{ PropertyLoader::Kind::Object, n.object_name, {}, true };
            } else if constexpr (std::is_same_v<T, FreePropertyNameNode>) {
                return PropertySurface{ PropertyLoader::Kind::Object, n.object_name, {}, false };
            }
            return std::nullopt;
        },
        data);
}

bool property_surface_matches_loader(const PropertySurface& surface,
                                     PropertyLoader::Kind loader_kind) noexcept {
    switch (loader_kind) {
    case PropertyLoader::Kind::Device:
    case PropertyLoader::Kind::SubDevice:
        return surface.kind == PropertyLoader::Kind::Device
            || surface.kind == PropertyLoader::Kind::SubDevice;
    case PropertyLoader::Kind::Class:
        return surface.kind == PropertyLoader::Kind::Class;
    case PropertyLoader::Kind::Object:
        return surface.kind == PropertyLoader::Kind::Object;
    }
    return false;
}

bool is_tree_leaf(const NodeData& data) noexcept {
    if (const auto task = task_kind_for(data)) {
        return task_spec(*task).is_leaf;
    }

    return std::visit(
        [](const auto& n) noexcept -> bool {
            using T = std::decay_t<decltype(n)>;
            return std::is_same_v<T, AttributeAliasNode>
                || std::is_same_v<T, FreePropertyNameNode>
                || std::is_same_v<T, ErrorNode>
                || std::is_same_v<T, LoadingNode>;
        },
        data);
}

}  // namespace tango
