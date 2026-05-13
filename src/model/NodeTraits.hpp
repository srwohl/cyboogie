#pragma once

#include <optional>
#include <string>
#include <variant>

#include "NodeTypes.hpp"
#include "PropertyLoader.hpp"
#include "TaskNodeSpec.hpp"

namespace tango {

enum class SelectionGroup {
    Instance,
    Device,
    Class,
    FreeProperty,
    FreePropertyObject,
};

struct InstanceSelection {
    std::string server_name;
    std::string instance_name;

    std::string full_name() const { return server_name + "/" + instance_name; }
};

struct DeviceSelection {
    std::string device_name;
    std::string server_instance;
};

struct ClassSelection {
    std::string class_name;
};

struct FreePropertySelection {
    std::string object_name;
};

struct DeviceRuntimeTarget {
    std::string device_name;
    std::string server_instance;
    std::string class_name;
};

using SelectionTarget = std::variant<
    InstanceSelection,
    DeviceSelection,
    ClassSelection,
    FreePropertySelection>;

struct PropertySurface {
    PropertyLoader::Kind kind;
    std::string          owner;
    std::string          sub_prefix;
    bool                 batchable{ false };
};

std::optional<SelectionGroup> selection_group_for(const NodeData& data) noexcept;
std::optional<SelectionTarget> selection_target_for(const NodeData& data);
std::optional<DeviceRuntimeTarget> device_runtime_target_for(const NodeData& data);
std::optional<PropertySurface> property_surface_for(const NodeData& data);
bool property_surface_matches_loader(const PropertySurface& surface,
                                     PropertyLoader::Kind loader_kind) noexcept;
bool is_tree_leaf(const NodeData& data) noexcept;

}  // namespace tango
