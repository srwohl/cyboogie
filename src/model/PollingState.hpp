#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "AsyncLoadState.hpp"

namespace tango {

// Dirty overlay for a single polled entry: both fields stored together so
// we can correctly detect "reverted to original" across checkbox + period edits.
struct PollDirty {
    bool        polled;
    std::string period;
};

// State for the Device Polling right panel.
// attrs: union of DB attribute list + polled_attr entries (all known attributes).
// cmds:  polled_cmd entries only — no DB source for the full command list.
struct PollingState {
    AsyncLoadState load;

    struct Entry {
        std::string name;
        bool        polled_orig{ false };
        std::string period_orig;
    };

    std::vector<Entry> attrs;
    std::vector<Entry> cmds;

    std::unordered_map<std::string, PollDirty> attrs_dirty;
    std::unordered_map<std::string, PollDirty> cmds_dirty;

    std::unordered_map<std::string, std::string> settings_orig;
    std::unordered_map<std::string, std::string> settings_dirty;

    bool device_online{ false };  // true when attr/cmd list loaded from live device

    std::unordered_set<std::string> attrs_selected;
    std::unordered_set<std::string> cmds_selected;
    char bulk_period[64]{};  // scratch period input for bulk-enable strip

    int  active_tab{ 0 };
    char filter[128]{};

    bool        applying{ false };
    std::string apply_banner;
    float       apply_banner_timer{ 0.f };
    std::string apply_error;

    bool has_dirty() const {
        return !attrs_dirty.empty() || !cmds_dirty.empty() || !settings_dirty.empty();
    }

    bool current_polled(
        const std::unordered_map<std::string, PollDirty>& dirty,
        const std::string& name, bool orig) const {
        auto it = dirty.find(name);
        return it != dirty.end() ? it->second.polled : orig;
    }

    std::string current_period(
        const std::unordered_map<std::string, PollDirty>& dirty,
        const std::string& name, const std::string& orig) const {
        auto it = dirty.find(name);
        return it != dirty.end() ? it->second.period : orig;
    }

    std::string current_setting(const std::string& prop) const {
        auto it = settings_dirty.find(prop);
        if (it != settings_dirty.end()) return it->second;
        it = settings_orig.find(prop);
        return it != settings_orig.end() ? it->second : std::string{};
    }
};

}  // namespace tango
