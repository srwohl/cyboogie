#pragma once

namespace tango {
struct AppState;

void render_property_inspector(AppState& state);
void trigger_property_inspector_load(AppState& state);

// Phase 3.4: batch apply confirmation modal.
// Call from render_main_window() after other modals so it inherits the right context.
void render_batch_apply_modal(AppState& state);

}  // namespace tango
