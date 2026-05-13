#pragma once

namespace tango {
struct AppState;

// Renders the editable polling configuration panel (Attributes / Commands / Settings tabs).
// Reads and writes polled_attr, polled_cmd, poll_ring_depth, poll_old_factor via PollingState.
void render_polling_panel(AppState& state);

}  // namespace tango
