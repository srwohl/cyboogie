#pragma once

namespace tango {
struct AppState;

// Renders the left pane: tab bar, per-tab filter, and active tree.
void render_tree_pane(AppState& state);

}  // namespace tango
