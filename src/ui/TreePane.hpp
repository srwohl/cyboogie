#pragma once

namespace tango {
struct AppState;

class TreePane {
public:
    // Renders the left pane: tab bar (7 tabs), per-tab filter, and active tree.
    static void render(AppState& state);
};

}  // namespace tango
