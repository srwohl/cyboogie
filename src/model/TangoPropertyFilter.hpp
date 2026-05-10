#pragma once
#include <string_view>

namespace tango {

// C++ port of Jive's JiveUtils property-category checks.
//
// Jive defines four categories of device properties that are owned by
// dedicated panels and excluded from the flat device property view:
//
//   IsPollCfgItem  → Polling panel  (is_polled, polling_period, ...)
//   IsSystemItem   → Polling panel  (polled_attr, polled_cmd, ...)
//   IsLogCfgItem   → Logging panel  (logging_level, logging_target, ...)
//   IsHdbCfgItem   → HDB panel      (is_archived, archiving_settings)
//
// Jive also has a global JiveUtils.showSystemProperty toggle (Tools menu)
// that re-enables all four filters. We expose that as show_system.
//
// Deviation from Jive: Jive's IsAttCfgItem() is not included here because
// attribute-config properties are handled by a separate panel (Phase 4.1)
// and have a different exclusion mechanism (IDL-version-dependent array).
//
// Usage: construct one instance per render frame, read from AppState.show_system_props.

struct TangoPropertyFilter {
    bool show_system{ false };  // mirrors JiveUtils.showSystemProperty

    // Mirrors JiveUtils.IsPollCfgItem().
    // Properties managed by the Polling panel (per-device numeric config).
    constexpr bool is_poll_cfg(std::string_view s) const noexcept {
        if (show_system) return false;
        return s == "is_polled" || s == "polling_period"
            || s == "poll_old_factor" || s == "poll_ring_depth";
    }

    // Mirrors JiveUtils.IsSystemItem().
    // Properties managed by the Polling panel (system-level lists).
    constexpr bool is_system_item(std::string_view s) const noexcept {
        if (show_system) return false;
        return s == "polled_attr" || s == "polled_cmd"
            || s == "non_auto_polled_attr" || s == "non_auto_polled_cmd";
    }

    // Mirrors JiveUtils.IsLogCfgItem().
    constexpr bool is_log_cfg(std::string_view s) const noexcept {
        if (show_system) return false;
        return s == "logging_level" || s == "logging_target"
            || s == "current_logging_level" || s == "current_logging_target"
            || s == "logging_rft" || s == "logging_path";
    }

    // Mirrors JiveUtils.IsHdbCfgItem().
    constexpr bool is_hdb_cfg(std::string_view s) const noexcept {
        if (show_system) return false;
        return s == "is_archived" || s == "archiving_settings";
    }

    // Mirrors TaskDevicePropertyNode.acceptProperty() — returns true when the
    // property should be hidden from the flat device property view.
    //
    // Properties whose name contains '/' are sub-device groups: Jive hides
    // them from the flat view and shows them as TaskSubDevicePropertyNode
    // children in the tree. We do the same.
    bool is_excluded_from_device_view(std::string_view name) const noexcept {
        return is_poll_cfg(name) || is_system_item(name)
            || is_log_cfg(name)  || is_hdb_cfg(name)
            || name.find('/') != std::string_view::npos;
    }

    // Mirrors TaskSubDevicePropertyNode.acceptProperty() — same as the device
    // view filter but without the slash check, because sub-device property
    // names within their group do NOT contain a slash.
    bool is_excluded_from_subdevice_view(std::string_view name) const noexcept {
        return is_poll_cfg(name) || is_system_item(name)
            || is_log_cfg(name)  || is_hdb_cfg(name);
    }
};

}  // namespace tango
