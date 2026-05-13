#include "BulkActionPlanner.hpp"

#include <type_traits>
#include <sstream>

#include "model/NodeTraits.hpp"

namespace tango {

BulkScope plan_bulk_selection(const SelectionSet& selection) {
    BulkScope scope;
    if (selection.empty()) return scope;

    std::vector<InstanceSelection> instances;
    std::vector<DeviceSelection>   devices;

    scope.total_count = selection.count();
    for (const auto& item : selection.items()) {
        if (const auto group = selection_group_for(item.data)) {
            switch (*group) {
            case SelectionGroup::Instance:
                ++scope.instance_count;
                break;
            case SelectionGroup::Device:
                ++scope.device_count;
                break;
            case SelectionGroup::Class:
                ++scope.class_count;
                break;
            case SelectionGroup::FreeProperty:
            case SelectionGroup::FreePropertyObject:
                ++scope.free_property_count;
                break;
            }
        }

        if (const auto target = selection_target_for(item.data)) {
            std::visit(
                [&](const auto& value) {
                    using T = std::decay_t<decltype(value)>;
                    if constexpr (std::is_same_v<T, InstanceSelection>) {
                        instances.push_back(value);
                    } else if constexpr (std::is_same_v<T, DeviceSelection>) {
                        devices.push_back(value);
                    }
                },
                *target);
        }
    }

    for (const auto& inst : instances) {
        BulkInstanceGroup group;
        group.server_instance = inst.full_name();
        group.server_name     = inst.server_name;
        group.instance_name   = inst.instance_name;
        for (const auto& dev : devices) {
            if (dev.server_instance == inst.full_name())
                group.device_names.push_back(dev.device_name);
        }
        scope.instance_groups.push_back(std::move(group));
    }

    scope.can_start_servers          = scope.instance_count > 0;
    scope.can_stop_servers           = scope.instance_count > 0;
    scope.can_restart_servers        = scope.instance_count > 0;
    scope.can_view_device_properties = scope.device_count > 0 || scope.instance_count > 0;
    scope.can_view_class_properties  = scope.class_count > 0;
    scope.can_view_free_properties   = scope.free_property_count > 0;

    return scope;
}

std::string BulkScope::summary() const {
    if (empty()) return {};
    std::ostringstream oss;
    auto sep = [&] { if (oss.tellp() > 0) oss << ", "; };

    if (instance_count > 0) {
        oss << instance_count << " instance" << (instance_count != 1 ? "s" : "");
    }
    if (device_count > 0) {
        sep();
        oss << device_count << " device" << (device_count != 1 ? "s" : "");
    }
    if (class_count > 0) {
        sep();
        oss << class_count << " class" << (class_count != 1 ? "es" : "");
    }
    if (free_property_count > 0) {
        sep();
        oss << free_property_count << " prop" << (free_property_count != 1 ? "s" : "");
    }
    return oss.str();
}

}  // namespace tango
