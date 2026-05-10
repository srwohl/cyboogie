#include "DeviceClassList.hpp"

#include <algorithm>

namespace tango {

namespace {

bool is_device_name(const std::string& value) {
    return std::count(value.begin(), value.end(), '/') == 2;
}

}  // namespace

std::vector<DeviceClassEntry> parse_device_class_list(
    const std::vector<std::string>& raw,
    const std::string& server_instance) {
    std::vector<DeviceClassEntry> out;

    if (raw.empty()) return out;

    // Tango emits either:
    //   Format A: [device, class, device, class, ...]
    //   Format B: [class, device, class, device, ...]
    // The first token identifies the layout.
    if (is_device_name(raw.front())) {
        for (size_t i = 0; i + 1 < raw.size(); i += 2) {
            const auto& dev = raw[i];
            const auto& cls = raw[i + 1];
            if (is_device_name(dev) && !cls.empty() && cls != "DServer") {
                out.push_back({ dev, cls, server_instance });
            }
        }
    } else {
        std::string active_class;
        for (const auto& item : raw) {
            if (is_device_name(item)) {
                if (!active_class.empty() && active_class != "DServer")
                    out.push_back({ item, active_class, server_instance });
            } else {
                active_class = item;
            }
        }
    }

    return out;
}

std::vector<std::string> classes_from_device_class_list(
    const std::vector<std::string>& raw) {
    std::vector<std::string> classes;
    for (const auto& e : parse_device_class_list(raw)) {
        if (std::find(classes.begin(), classes.end(), e.class_name) == classes.end())
            classes.push_back(e.class_name);
    }
    return classes;
}

std::vector<std::string> devices_for_class(
    const std::vector<std::string>& raw,
    const std::string& target_class) {
    std::vector<std::string> devices;
    for (const auto& e : parse_device_class_list(raw)) {
        if (e.class_name == target_class)
            devices.push_back(e.device);
    }
    return devices;
}

}  // namespace tango
