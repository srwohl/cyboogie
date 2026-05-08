#pragma once
#include <string>
#include <variant>
#include <vector>

#include "TangoConnection.hpp"

namespace tango {

struct DbError {
    std::string message;
};

template <typename T>
using DbResult = std::variant<T, DbError>;

// Synchronous database client (Phase 1).
// Phase 2 will wrap this in a worker-thread + future pattern.
class TangoDbClient {
public:
    explicit TangoDbClient(TangoConnection& conn);

    // Server view queries
    DbResult<std::vector<std::string>> get_server_name_list();
    DbResult<std::vector<std::string>> get_instance_name_list(const std::string& server);

    // Returns list of class names exported by a server/instance (e.g. "Modbus/tra1")
    DbResult<std::vector<std::string>> get_server_class_list(const std::string& server_instance);

    // Returns raw string array: alternating class_name, device, device, class_name, device...
    // Caller parses using the 2-slash device naming convention.
    DbResult<std::vector<std::string>> get_device_class_list(const std::string& server_instance);

    // Device view queries (used in Phase 2, declared now for completeness)
    DbResult<std::vector<std::string>> get_device_domain(const std::string& wildcard = "*");
    DbResult<std::vector<std::string>> get_device_family(const std::string& domain,
                                                         const std::string& wildcard = "*");
    DbResult<std::vector<std::string>> get_device_member(const std::string& domain,
                                                         const std::string& family,
                                                         const std::string& wildcard = "*");
    DbResult<std::vector<std::string>> get_device_alias_list(const std::string& filter = "*");
    DbResult<std::string> get_device_from_alias(const std::string& alias);
    DbResult<std::vector<std::string>> get_attribute_alias_list(const std::string& filter = "*");
    DbResult<std::string> get_attribute_from_alias(const std::string& alias);
    DbResult<std::vector<std::string>> get_object_list(const std::string& wildcard = "*");
    DbResult<std::vector<std::string>> get_object_property_list(const std::string& object_name,
                                                                const std::string& wildcard = "*");

    // Property queries (used in Phase 3)
    DbResult<std::vector<std::string>> get_device_property_list(const std::string& device,
                                                                const std::string& wildcard = "*");

    // Admin/runtime helpers (Phase 2.4)
    DbResult<std::string> get_server_host(const std::string& server_instance);
    DbResult<std::vector<std::string>> get_devices_for_class(const std::string& class_name);
    DbResult<std::string> get_device_host(const std::string& device_name);

    // Returns true if the device is registered in the DB, false if not found.
    DbResult<bool> device_exists(const std::string& device_name);

private:
    TangoConnection& conn_;

    // Returns DbError if not connected.
    DbError not_connected() const;
};

}  // namespace tango
