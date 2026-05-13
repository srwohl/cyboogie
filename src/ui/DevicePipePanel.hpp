#pragma once

namespace tango {
struct AppState;

// Loads pipe names for the focused device and renders them as a generic task table.
void render_pipe_panel(AppState& state);

}  // namespace tango
