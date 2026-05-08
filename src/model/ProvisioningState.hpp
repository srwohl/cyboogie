#pragma once

#include <optional>
#include <string>
#include <vector>

namespace tango {

struct ProvisioningState {
    struct DeviceEntry {
        std::string device;
        std::string klass;
        std::string label;
        std::string server_instance;
    };

    struct PreflightCheck {
        bool        passed{ false };
        std::string label;
        std::string detail;
    };

    struct PostCreateSummary {
        bool        success{ false };
        std::string device_name;
        std::string server_instance;
        std::string klass;
        bool        verified_in_db{ false };
        std::string error;
    };

    struct CloneTemplate {
        std::string name;
        std::string server_name;
        std::string klass;
        std::string source_device;
    };

    // Form inputs
    char server_name[128]{};
    char instance_name[128]{};
    char device_name[256]{};
    char manual_class_name[128]{};
    char clone_source[256]{};
    char new_template_name[64]{};

    // Loaded data
    std::vector<std::string>  servers;
    std::vector<std::string>  instances;
    std::vector<std::string>  classes;
    std::vector<DeviceEntry>  existing_devices;
    std::vector<DeviceEntry>  clone_candidates;
    std::vector<std::string>  source_autocomplete;
    std::vector<CloneTemplate> templates;

    // UI selection
    int selected_server{ -1 };
    int selected_instance{ -1 };
    int selected_class{ -1 };
    int selected_clone_source{ -1 };
    int selected_template{ -1 };

    // Workflow flags
    bool initialized{ false };
    bool register_server{ true };
    bool clone_enabled{ false };
    bool show_advanced_clone{ false };
    bool clone_db_only{ false };
    bool server_not_running_yet{ false };
    bool server_step_done{ false };
    bool server_connected{ false };
    bool classes_loaded{ false };
    bool show_template_save{ false };

    // Preflight
    std::vector<PreflightCheck> preflight_checks;
    bool preflight_passed{ false };
    bool preflight_ran{ false };

    // Post-create result
    std::optional<PostCreateSummary> last_create_result;

    // Status
    std::string message;
    bool        message_is_error{ false };
};

}  // namespace tango
