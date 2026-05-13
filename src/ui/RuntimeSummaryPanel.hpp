#pragma once

namespace tango {
struct AppState;

// Loads runtime/admin context for the focused server instance and renders it as a summary table.
void render_runtime_summary_panel(AppState& state);

}  // namespace tango
