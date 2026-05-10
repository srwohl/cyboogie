#pragma once

#include <string>
#include <utility>
#include <vector>

namespace tango {

// ── Phase 3.4: diff panel ─────────────────────────────────────────────────
// Shared renderer for three entry points:
//   (a) clipboard import preview   — gated can_paste_props
//   (b) history two-snapshot diff  — can_apply = false
//   (c) compare live DB vs file    — gated can_save_props
struct DiffRow {
    std::string status;       // "added", "changed", "removed", "unchanged"
    std::string key;
    std::string left_value;   // DB value or snapshot-A value
    std::string right_value;  // import value or snapshot-B value
};

struct DiffState {
    bool        open{ false };
    bool        just_opened{ false };
    std::string title;
    std::string left_label{ "DB value" };
    std::string right_label{ "Import value" };
    std::vector<DiffRow> rows;
    std::string error;
    bool        can_apply{ false };  // false for history diff (read-only)
    char        file_path[512]{};    // for File source: path input
    bool        focus_file_path{ false };
    // Parsed entries to stage as dirty rows on Apply (Import / File sources)
    std::vector<std::pair<std::string, std::vector<std::string>>> apply_entries;
    // "removed" keys to stage as deletions on Apply
    std::vector<std::string> remove_keys;
};

}  // namespace tango
