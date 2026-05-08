#pragma once

namespace tango {
struct AppState;

class BreadcrumbBar {
public:
    // Renders the back/forward buttons and clickable path segments.
    // Returns true if navigation was triggered (caller should act on it).
    static bool render(AppState& state);
};

}  // namespace tango
