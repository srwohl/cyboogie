#pragma once

namespace tango {
struct AppState;

class StatusBar {
public:
    // Renders a fixed-height bar at the bottom of the main window.
    static void render(const AppState& state);
};

}  // namespace tango
