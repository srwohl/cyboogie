#pragma once

#include <string>

#include "PropertyLoader.hpp"
#include "TaskTableState.hpp"

namespace tango {

// ── Phase 3.3: history panel ──────────────────────────────────────────────
// Mirrors Jive's PropertyHistoryDlg. One-at-a-time history query for a
// single property key; opened via "View History" in PropertyInspector's
// right-click context menu.
struct HistoryState {
    bool   open{ false };
    bool   just_opened{ false };  // triggers ImGui::OpenPopup on the next frame

    // Source context — set when the panel is opened.
    PropertyLoader loader;           // same kind/owner as PropertyInspector's loader
    std::string    property_key;     // full DB key passed to the history query
    std::string    property_display; // display-friendly key shown in the panel title

    TaskTableState table;
    char           filter[256]{};
    bool           focus_filter{ false };
    int            selected_row{ -1 };
    int            second_selected_row{ -1 };  // Phase 3.4: two-snapshot diff

    // Non-blocking restore banner ("Staged for restore — Apply to commit")
    std::string    restore_banner;
    float          restore_banner_timer{ 0.f };
};

}  // namespace tango
