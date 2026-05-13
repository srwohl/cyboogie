#pragma once

namespace tango {
struct AppState;
struct HistoryState;

// Kick off a history load for the current panel state without rendering.
void trigger_history_load(AppState& state);

// Stage a historical value into the property inspector's dirty rows.
void restore_history_row(AppState& state, int row_idx);

// Update selection bookkeeping for the history panel.
void select_history_row(HistoryState& hs, int row_idx);

// Renders the property history panel as a modal popup.
// Called every frame from render_main_window(); the popup opens when
// HistoryState::just_opened is true.
//
// Per PLAN.md Phase 3.3: loader fills TaskTableState via get_*_property_history();
// render_task_table() in TaskPanel.hpp renders it.  "Restore" stages a value as a
// DirtyPropRow in PropertyInspector without writing to the DB.
void render_property_history_panel(AppState& state);

// Renders the export modal popup.
// Called every frame from render_main_window(); opens when ExportState::just_opened is true.
void render_export_modal(AppState& state);

}  // namespace tango
