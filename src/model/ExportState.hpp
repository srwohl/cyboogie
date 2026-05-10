#pragma once

#include <string>

namespace tango {

// ── Phase 3.3: export modal ───────────────────────────────────────────────
// Triggered by "Export…" in the PropertyInspector toolbar (can_save_props).
// Exports the currently loaded PropertySet to a file.
struct ExportState {
    bool  open{ false };
    bool  just_opened{ false };
    int   format{ 0 };           // 0 = .res, 1 = JSON
    char  filepath[512]{};
    std::string feedback;        // success or error message, cleared on next open
    bool  feedback_is_error{ false };
};

}  // namespace tango
