#pragma once

namespace tango {
struct AppState;

// Renders the back/forward buttons and clickable path segments.
// Returns true if navigation was triggered.
bool render_breadcrumb_bar(AppState& state);

}  // namespace tango
