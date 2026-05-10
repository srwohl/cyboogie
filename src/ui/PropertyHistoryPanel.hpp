#pragma once

namespace tango {
struct AppState;

// Renders the property history panel as a modal popup.
// Called every frame from MainWindow::render(); the popup opens when
// HistoryState::just_opened is true.
//
// Per PLAN.md Phase 3.3: loader fills TaskTableState via get_*_property_history();
// render_task_table() in TaskPanel.hpp renders it.  "Restore" stages a value as a
// DirtyPropRow in PropertyInspector without writing to the DB.
void render_property_history_panel(AppState& state);

// Renders the export modal popup.
// Called every frame from MainWindow::render(); opens when ExportState::just_opened is true.
void render_export_modal(AppState& state);

}  // namespace tango
