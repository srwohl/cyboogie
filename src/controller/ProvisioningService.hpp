#pragma once

#include <string>

namespace tango {

struct AppState;
struct ProvisioningState;

void reset_provisioning(ProvisioningState& ps);
void initialize_provisioning(AppState& state, ProvisioningState& ps);
void load_provisioning_servers(AppState& state, ProvisioningState& ps);
void load_provisioning_instances(AppState& state, ProvisioningState& ps);
void load_provisioning_classes(AppState& state, ProvisioningState& ps);
void load_provisioning_clone_candidates(AppState& state, ProvisioningState& ps,
                                        const std::string& server, const std::string& klass);
void load_provisioning_source_autocomplete(AppState& state, ProvisioningState& ps,
                                           const std::string& server);

// Populate ps.preflight_checks without registering anything.
void run_provisioning_preflight(AppState& state, ProvisioningState& ps);

// Register device. Runs a final guard check, registers, clones if requested,
// verifies the device appeared in the DB, and sets ps.last_create_result.
void register_provisioning_device(AppState& state, ProvisioningState& ps);

// Save current server/class/clone config as a named template.
void save_provisioning_template(ProvisioningState& ps, const std::string& name);

// Apply a saved template back into the form fields.
void apply_provisioning_template(ProvisioningState& ps, int idx);

}  // namespace tango
