#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "AsyncLoadState.hpp"

namespace tango {

// One attribute's property bag as loaded from the DB.
// Keys match TANGO attribute property names (label, unit, min_alarm, abs_change, etc.).
struct AttributeEntry {
    std::string attr_name;
    // prop_name -> values (empty = not set in DB)
    std::unordered_map<std::string, std::vector<std::string>> props;
};

// State for the Attribute Config right panel (Phase 4.1).
// Loaded once per device/class selection; edited in-place via sparse dirty map.
struct AttributeConfigState {
    AsyncLoadState load;
    std::vector<AttributeEntry> entries;  // original from DB

    // Sparse dirty overlay: attr_name -> (prop_name -> current values).
    // Only populated for fields the user has edited.
    std::unordered_map<std::string,
        std::unordered_map<std::string, std::vector<std::string>>> dirty;

    std::unordered_set<std::string> selected_attrs;  // rows checked for bulk edit
    char bulk_bufs[6][256]{};  // scratch inputs for bulk-edit strip, indexed by tab column

    int  selected_attr{ -1 };  // index into entries being shown in detail (-1 = none)
    int  active_tab{ 0 };      // 0=Display, 1=Unit, 2=Range, 3=Alarms, 4=Events
    char filter[128]{};

    bool        applying{ false };
    std::string apply_banner;
    float       apply_banner_timer{ 0.f };
    std::string apply_error;

    bool has_dirty() const {
        for (const auto& [k, fields] : dirty)
            if (!fields.empty()) return true;
        return false;
    }

    // Returns the current (possibly dirty) value for an attribute field.
    // Falls back to the original DB value if not dirty.
    const std::vector<std::string>* current_value(
        const std::string& attr_name, const std::string& prop_name) const {
        if (auto da = dirty.find(attr_name); da != dirty.end()) {
            if (auto dp = da->second.find(prop_name); dp != da->second.end())
                return &dp->second;
        }
        for (const auto& e : entries) {
            if (e.attr_name == attr_name) {
                if (auto p = e.props.find(prop_name); p != e.props.end())
                    return &p->second;
            }
        }
        return nullptr;
    }

    std::string current_scalar(
        const std::string& attr_name, const std::string& prop_name) const {
        const auto* vals = current_value(attr_name, prop_name);
        return (vals && !vals->empty()) ? vals->front() : std::string{};
    }
};

}  // namespace tango
