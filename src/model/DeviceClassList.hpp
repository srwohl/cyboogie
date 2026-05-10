#pragma once
#include <string>
#include <vector>

namespace tango {

struct DeviceClassEntry {
    std::string device;           // domain/family/member
    std::string class_name;
    std::string server_instance;  // caller fills if needed
};

// Parses the raw string array returned by get_device_class_list().
// Handles both alternating formats Tango servers emit.
// Excludes entries where class_name == "DServer".
std::vector<DeviceClassEntry> parse_device_class_list(
    const std::vector<std::string>& raw,
    const std::string& server_instance = {});

// Convenience: unique class names from a raw list (for TreeModel Class tab).
std::vector<std::string> classes_from_device_class_list(
    const std::vector<std::string>& raw);

// Convenience: devices for one class from a raw list (for TreeModel Server tab).
std::vector<std::string> devices_for_class(
    const std::vector<std::string>& raw,
    const std::string& target_class);

}  // namespace tango
