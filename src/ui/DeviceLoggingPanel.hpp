#pragma once

namespace tango {
struct AppState;

// Loads logging_level, logging_target, logging_rft device properties for the
// focused device and renders them as a generic two-column task table.
void render_logging_panel(AppState& state);

}  // namespace tango
