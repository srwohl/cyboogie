#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "PropertyLoader.hpp"
#include "PropertySet.hpp"
#include "DirtyPropRow.hpp"

namespace tango {

struct PropertyInspectorState {
    PropertySet              property_set;
    std::optional<PropertyLoader> loader;  // resolved for current property_set;
                                           // used by Phase 3.2 to dispatch writes
                                           // to the right DB call (Device/Class/etc.)
    uint64_t     request_token{ 0 };
    std::string  loaded_for_path;
    bool         loading{ false };
    char         filter[256]{};
    bool         focus_filter{ false };
    int          hovered_row{ -1 };

    // Phase 3.2 edit state — parallel array to property_set.entries.
    std::vector<DirtyPropRow> dirty_rows;
    int    editing_row{ -1 };       // dirty_rows index actively being edited (-1 = none)
    char   edit_key_buf[256]{};     // display key for the active edit session
    std::string edit_vals_text;     // newline-separated values for the active edit session
    bool   edit_focus_key{ false }; // request focus on key InputText next frame

    // New-property row (appended below the table when active)
    bool   new_row_active{ false };
    char   new_key_buf[256]{};
    std::string new_val_text;

    // Deferred confirmation banner ("3 properties applied")
    std::string apply_banner;
    float  apply_banner_timer{ 0.f };

    // Phase 3.4 operator change note — stored in op log on apply.
    char note[256]{};

    // Phase 3.4 batch apply overlay state
    bool batch_apply_open{ false };
    bool batch_apply_just_opened{ false };
    bool batch_apply_in_progress{ false };
    std::vector<std::pair<std::string, bool>> batch_targets; // (owner, checked)
    std::string batch_apply_error;
};

}  // namespace tango
