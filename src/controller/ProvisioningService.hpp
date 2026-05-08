#pragma once

#include <string>

namespace tango {

struct AppState;
struct ProvisioningState;

class ProvisioningService {
public:
    void reset(ProvisioningState& ps) const;
    void initialize(AppState& state, ProvisioningState& ps) const;
    void load_servers(AppState& state, ProvisioningState& ps) const;
    void load_instances(AppState& state, ProvisioningState& ps) const;
    void load_classes(AppState& state, ProvisioningState& ps) const;
    void load_clone_candidates(AppState& state, ProvisioningState& ps,
                               const std::string& server, const std::string& klass) const;
    void load_source_autocomplete(AppState& state, ProvisioningState& ps,
                                  const std::string& server) const;

    // Populate ps.preflight_checks without registering anything.
    void run_preflight(AppState& state, ProvisioningState& ps) const;

    // Register device. Runs a final guard check, registers, clones if requested,
    // verifies the device appeared in the DB, and sets ps.last_create_result.
    void register_device(AppState& state, ProvisioningState& ps) const;

    // Save current server/class/clone config as a named template.
    void save_template(ProvisioningState& ps, const std::string& name) const;

    // Apply a saved template back into the form fields.
    void apply_template(ProvisioningState& ps, int idx) const;
};

}  // namespace tango
