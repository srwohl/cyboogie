#pragma once
#include <string>

namespace tango {
struct AppState;

// Open a new floating test window for device_name and kick off async connect.
void open_test_window(AppState& state, const std::string& device_name);

// Render all open floating test windows; call once per frame from MainWindow.
void render_test_windows(AppState& state);

}  // namespace tango
