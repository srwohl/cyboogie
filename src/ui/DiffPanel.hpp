#pragma once
#include <string>

namespace tango {
struct AppState;

// Open diff panel pre-populated from clipboard (.res or JSON).
// Entry point (a): gated can_paste_props in PropertyInspector toolbar.
void open_diff_import(AppState& state);

// Testable text-based import path used by the clipboard entry point.
void open_diff_import_text(AppState& state, const std::string& content);

// Stage the computed diff into the property inspector's dirty rows without
// showing the modal. Useful for state-machine tests.
void stage_diff_as_dirty(AppState& state);

// Open diff panel pre-populated from a file on disk.
// Entry point (c): gated can_save_props in PropertyInspector toolbar.
// Loads the file immediately; shows error in panel if read fails.
void open_diff_file(AppState& state, const std::string& path);

// Open diff panel in file-compare mode with keyboard focus on the path input.
// The user fills in the path and clicks "Reload" to compute the diff.
void open_diff_file_picker(AppState& state);

// Open diff panel showing value delta between two history rows.
// Entry point (b): "Diff selected" in PropertyHistoryPanel when two rows selected.
// can_apply = false — use Restore in the history panel to stage values.
void open_diff_history(AppState& state, int row_a, int row_b);

// Renders the diff panel modal. Call from render_main_window() after other modals.
void render_diff_panel(AppState& state);

}  // namespace tango
