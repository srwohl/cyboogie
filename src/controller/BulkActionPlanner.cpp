#include "BulkActionPlanner.hpp"

#include <sstream>

#include "model/NodeTypes.hpp"

namespace tango {

BulkScope BulkActionPlanner::plan(const SelectionSet& selection) const {
    BulkScope scope;
    if (selection.empty()) return scope;

    const auto instances   = selection.instances();
    const auto devices     = selection.devices();
    const auto classes     = selection.classes();
    const auto free_props  = selection.free_properties();
    const auto prop_objs   = selection.free_property_objects();

    scope.instance_count        = static_cast<int>(instances.size());
    scope.device_count          = static_cast<int>(devices.size());
    scope.class_count           = static_cast<int>(classes.size());
    scope.free_property_count   = static_cast<int>(free_props.size() + prop_objs.size());
    scope.total_count           = selection.count();

    for (const auto& item : instances) {
        const auto& inst = std::get<InstanceNode>(item.data);
        BulkInstanceGroup group;
        group.server_instance = inst.full_name();
        group.server_name     = inst.server_name;
        group.instance_name   = inst.instance_name;
        for (const auto& dev_item : devices) {
            if (std::holds_alternative<DeviceInServerNode>(dev_item.data)) {
                const auto& d = std::get<DeviceInServerNode>(dev_item.data);
                if (d.server_instance == inst.full_name())
                    group.device_names.push_back(d.device_name);
            }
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
