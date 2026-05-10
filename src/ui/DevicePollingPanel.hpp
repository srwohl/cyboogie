#pragma once

namespace tango {
struct AppState;

// Loads polled_attr + polled_cmd for the focused device into state.polling_table
// and renders a generic task table. The renderer knows nothing about polling.
void render_polling_panel(AppState& state);

}  // namespace tango
