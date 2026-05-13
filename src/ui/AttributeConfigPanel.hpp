#pragma once

namespace tango {
struct AppState;

// Loads all attribute properties for the focused device or class and renders
// a tab-bar panel (Display | Unit | Range | Alarms | Description) mirroring
// Jive's DeviceAttributePanel.  Fields are editable with staged-dirty tracking
// and an Apply button (Ctrl+S).  "Reset to default" removes the attribute's
// DB overrides.
void render_attribute_config_panel(AppState& state);

}  // namespace tango
