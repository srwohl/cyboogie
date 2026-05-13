#pragma once

#include <array>
#include <optional>
#include <string>
#include <variant>

#include "NodeTypes.hpp"

namespace tango {

enum class RightPanelKind {
    Properties,
    Polling,
    AttributeConfig,
    Logging,
    Pipes,
    RuntimeSummary,
    Count,
};
constexpr int kRightPanelKindCount = static_cast<int>(RightPanelKind::Count);

enum class TaskParentKind {
    Device,
    Class,
};

enum class TaskKind {
    DeviceProperties,
    DevicePolling,
    DeviceEvents,
    DeviceAttributeConfig,
    DeviceLogging,
    DevicePipes,
    ClassProperties,
    ClassAttributeConfig,
    SubDeviceProperties,
};

struct TaskNodeSpec {
    TaskKind       task;
    TaskParentKind parent;
    const char*    label;
    NodeIcon       icon;
    bool           is_leaf;
    bool           in_tree;
    RightPanelKind panel;
    NodeData (*make)(const std::string& owner, const std::string& sub_prefix);
};

struct TaskTarget {
    TaskKind    task;
    std::string owner;
    std::string sub_prefix;
};

inline const std::array<TaskNodeSpec, 9> kAllTaskSpecs{{
    { TaskKind::DeviceProperties,      TaskParentKind::Device, "Properties",       NodeIcon::Device, true, true,  RightPanelKind::Properties,
      +[](const std::string& o, const std::string&) -> NodeData { return DevicePropertiesTaskNode{ o }; } },
    { TaskKind::DevicePolling,         TaskParentKind::Device, "Polling",          NodeIcon::Device, true, true,  RightPanelKind::Polling,
      +[](const std::string& o, const std::string&) -> NodeData { return DevicePollingTaskNode{ o }; } },
    { TaskKind::DeviceEvents,          TaskParentKind::Device, "Events",           NodeIcon::Device, true, true,  RightPanelKind::AttributeConfig,
      +[](const std::string& o, const std::string&) -> NodeData { return DeviceEventTaskNode{ o }; } },
    { TaskKind::DeviceAttributeConfig, TaskParentKind::Device, "Attribute config", NodeIcon::Device, true, true,  RightPanelKind::AttributeConfig,
      +[](const std::string& o, const std::string&) -> NodeData { return DeviceAttributeConfigTaskNode{ o }; } },
    { TaskKind::DeviceLogging,         TaskParentKind::Device, "Logging",          NodeIcon::Device, true, true,  RightPanelKind::Logging,
      +[](const std::string& o, const std::string&) -> NodeData { return DeviceLoggingTaskNode{ o }; } },
    { TaskKind::DevicePipes,           TaskParentKind::Device, "Pipes",            NodeIcon::Device, true, true,  RightPanelKind::Pipes,
      +[](const std::string& o, const std::string&) -> NodeData { return DevicePipeTaskNode{ o }; } },
    { TaskKind::ClassProperties,       TaskParentKind::Class,  "Properties",       NodeIcon::Class,  true, true,  RightPanelKind::Properties,
      +[](const std::string& o, const std::string&) -> NodeData { return ClassPropertiesTaskNode{ o }; } },
    { TaskKind::ClassAttributeConfig,  TaskParentKind::Class,  "Attribute config", NodeIcon::Class,  true, true,  RightPanelKind::AttributeConfig,
      +[](const std::string& o, const std::string&) -> NodeData { return ClassAttributeConfigTaskNode{ o }; } },
    { TaskKind::SubDeviceProperties,   TaskParentKind::Device, "Properties",       NodeIcon::Device, true, false, RightPanelKind::Properties,
      +[](const std::string& o, const std::string& s) -> NodeData { return SubDevicePropertiesTaskNode{ o, s }; } },
}};

inline const std::array<TaskNodeSpec, kAllTaskSpecs.size()>& all_task_specs() {
    return kAllTaskSpecs;
}

inline std::optional<TaskTarget> task_target_for(const NodeData& data) {
    return std::visit(
        [](const auto& n) -> std::optional<TaskTarget> {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>)
                return TaskTarget{ TaskKind::DeviceProperties, n.device_name, {} };
            if constexpr (std::is_same_v<T, DevicePollingTaskNode>)
                return TaskTarget{ TaskKind::DevicePolling, n.device_name, {} };
            if constexpr (std::is_same_v<T, DeviceEventTaskNode>)
                return TaskTarget{ TaskKind::DeviceEvents, n.device_name, {} };
            if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>)
                return TaskTarget{ TaskKind::DeviceAttributeConfig, n.device_name, {} };
            if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>)
                return TaskTarget{ TaskKind::DeviceLogging, n.device_name, {} };
            if constexpr (std::is_same_v<T, DevicePipeTaskNode>)
                return TaskTarget{ TaskKind::DevicePipes, n.device_name, {} };
            if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>)
                return TaskTarget{ TaskKind::ClassProperties, n.class_name, {} };
            if constexpr (std::is_same_v<T, ClassAttributeConfigTaskNode>)
                return TaskTarget{ TaskKind::ClassAttributeConfig, n.class_name, {} };
            if constexpr (std::is_same_v<T, SubDevicePropertiesTaskNode>)
                return TaskTarget{ TaskKind::SubDeviceProperties, n.device_name, n.sub_prefix };
            return std::nullopt;
        },
        data);
}

inline std::optional<TaskKind> task_kind_for(const NodeData& data) {
    if (const auto target = task_target_for(data))
        return target->task;
    return std::nullopt;
}

inline const TaskNodeSpec& task_spec(TaskKind kind) {
    for (const auto& spec : all_task_specs()) {
        if (spec.task == kind) return spec;
    }
    return all_task_specs().front();
}

inline std::optional<RightPanelKind> right_panel_for(const NodeData& data) {
    if (const auto task = task_kind_for(data)) {
        return task_spec(*task).panel;
    }
    if (std::holds_alternative<InstanceNode>(data))
        return RightPanelKind::RuntimeSummary;
    return std::nullopt;
}

inline NodeData make_task_node(const TaskNodeSpec& spec, const std::string& owner_name,
                               const std::string& sub_prefix = {}) {
    return spec.make(owner_name, sub_prefix);
}

}  // namespace tango
