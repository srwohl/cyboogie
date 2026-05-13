#pragma once

namespace tango {
struct AppState;

// Renders a fixed-height bar at the bottom of the main window.
void render_status_bar(const AppState& state);

}  // namespace tango
