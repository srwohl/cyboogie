#pragma once

#include <string>
#include <vector>

#include "model/SelectionSet.hpp"

namespace tango {

struct BulkInstanceGroup {
    std::string server_instance;
    std::string server_name;
    std::string instance_name;
    std::vector<std::string> device_names;  // devices within this instance that are also selected
};

// Describes what is in the batch selection and what bulk operations are available.
struct BulkScope {
    std::vector<BulkInstanceGroup> instance_groups;
    int instance_count{ 0 };
    int device_count{ 0 };
    int class_count{ 0 };
    int free_property_count{ 0 };
    int total_count{ 0 };

    bool can_start_servers{ false };
    bool can_stop_servers{ false };
    bool can_restart_servers{ false };
    bool can_view_device_properties{ false };
    bool can_view_class_properties{ false };
    bool can_view_free_properties{ false };

    bool empty() const { return total_count == 0; }

    // e.g. "2 instances, 5 devices"
    std::string summary() const;
};

class BulkActionPlanner {
public:
    BulkScope plan(const SelectionSet& selection) const;
};

}  // namespace tango
