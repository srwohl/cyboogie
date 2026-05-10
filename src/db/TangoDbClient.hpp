#pragma once
#include <optional>
#include <string>
#include <variant>
#include <utility>
#include <vector>

#include <tango/tango.h>

#include "TangoConnection.hpp"

namespace tango {

struct DbError {
    std::string message;
};

template <typename T>
using DbResult = std::variant<T, DbError>;

// Void DB operation result: std::nullopt = success, has_value = error.
using DbVoidResult = std::optional<DbError>;

// Single property key + its values as returned by the DB.
// in_db == false means the key was not found (property uses class/device default).
struct PropEntry {
    std::string              name;
    std::vector<std::string> values;
    bool                     in_db{ true };
};
using PropValues = std::vector<PropEntry>;

// One snapshot from the Tango DB property history.
// Mirrors Jive's DbHistory: getDate()/getName()/getValue()/isDeleted().
struct DbHistoryEntry {
    std::string              timestamp;
    std::string              property_name;
    std::vector<std::string> values;
    bool                     is_deleted{ false };
};

// Synchronous database client (Phase 1).
// Phase 2 will wrap this in a worker-thread + future pattern.
class TangoDbClient {
public:
    explicit TangoDbClient(TangoConnection& conn);
    virtual ~TangoDbClient() = default;

    // Server view queries
    virtual DbResult<std::vector<std::string>> get_server_name_list();
    virtual DbResult<std::vector<std::string>> get_instance_name_list(const std::string& server);

    // Returns list of class names exported by a server/instance (e.g. "Modbus/tra1")
    virtual DbResult<std::vector<std::string>> get_server_class_list(
        const std::string& server_instance);

    // Returns raw string array: alternating class_name, device, device, class_name, device...
    // Caller parses using the 2-slash device naming convention.
    virtual DbResult<std::vector<std::string>> get_device_class_list(
        const std::string& server_instance);

    // Device view queries (used in Phase 2, declared now for completeness)
    virtual DbResult<std::vector<std::string>> get_device_domain(
        const std::string& wildcard = "*");
    virtual DbResult<std::vector<std::string>> get_device_family(
        const std::string& domain, const std::string& wildcard = "*");
    virtual DbResult<std::vector<std::string>> get_device_member(
        const std::string& domain, const std::string& family, const std::string& wildcard = "*");
    virtual DbResult<std::vector<std::string>> get_device_alias_list(
        const std::string& filter = "*");
    virtual DbResult<std::string> get_device_from_alias(const std::string& alias);
    virtual DbResult<std::vector<std::string>> get_attribute_alias_list(
        const std::string& filter = "*");
    virtual DbResult<std::string> get_attribute_from_alias(const std::string& alias);
    virtual DbResult<std::vector<std::string>> get_object_list(
        const std::string& wildcard = "*");
    virtual DbResult<std::vector<std::string>> get_object_property_list(
        const std::string& object_name, const std::string& wildcard = "*");

    // Property history queries (Phase 3.3)
    // Mirrors Jive's db.get_device_property_history() / get_class_property_history() /
    // get_property_history(). Returns snapshots newest-first; is_deleted entries mark
    // a deletion event (value = empty, display as "DELETED").
    virtual DbResult<std::vector<DbHistoryEntry>> get_device_property_history(
        const std::string& device, const std::string& property_name);
    virtual DbResult<std::vector<DbHistoryEntry>> get_class_property_history(
        const std::string& class_name, const std::string& property_name);
    virtual DbResult<std::vector<DbHistoryEntry>> get_object_property_history(
        const std::string& object_name, const std::string& property_name);

    // Property queries (Phase 3)
    virtual DbResult<std::vector<std::string>> get_device_property_list(
        const std::string& device, const std::string& wildcard = "*");
    virtual DbResult<PropValues> get_device_properties(const std::string& device,
                                                       const std::vector<std::string>& names);

    virtual DbResult<std::vector<std::string>> get_class_property_list(
        const std::string& class_name, const std::string& wildcard = "*");
    virtual DbResult<PropValues> get_class_properties(const std::string& class_name,
                                                      const std::vector<std::string>& names);

    virtual DbResult<PropValues> get_object_properties(const std::string& object_name,
                                                       const std::vector<std::string>& names);

    // Admin/runtime helpers (Phase 2.4)
    virtual DbResult<std::string> get_server_host(const std::string& server_instance);
    virtual DbResult<std::vector<std::string>> get_devices_for_class(
        const std::string& class_name);
    virtual DbResult<std::string> get_device_host(const std::string& device_name);

    // Returns true if the device is registered in the DB, false if not found.
    virtual DbResult<bool> device_exists(const std::string& device_name);

    // Property write / delete (Phase 3.2)
    // Mirrors Jive's TaskDevicePropertyNode.setProperty / deleteProperty.
    // DbVoidResult: std::nullopt = success, has_value = error.
    //
    // put_*: writes all entries in one DB round-trip (batch).
    // delete_*: deletes all named keys in one DB round-trip.
    // Rename = delete_*(old_key) + put_*(new_key, values) — caller responsibility.

    virtual DbVoidResult put_device_properties(const std::string& device,
                                               const std::vector<PropEntry>& props);
    virtual DbVoidResult delete_device_properties(const std::string& device,
                                                  const std::vector<std::string>& keys);

    virtual DbVoidResult put_class_properties(const std::string& class_name,
                                              const std::vector<PropEntry>& props);
    virtual DbVoidResult delete_class_properties(const std::string& class_name,
                                                 const std::vector<std::string>& keys);

    virtual DbVoidResult put_object_properties(const std::string& object,
                                               const std::vector<PropEntry>& props);
    virtual DbVoidResult delete_object_properties(const std::string& object,
                                                  const std::vector<std::string>& keys);

private:
    template<typename T, typename F>
    DbResult<T> db_call(F&& fn) {
        if (!conn_.db()) return DbError{ "Not connected to TANGO database" };
        try {
            return std::forward<F>(fn)();
        } catch (const Tango::DevFailed& e) {
            return DbError{ std::string(e.errors[0].desc.in()) };
        }
    }

    template<typename F>
    DbVoidResult db_call_void(F&& fn) {
        if (!conn_.db()) return DbError{ "Not connected to TANGO database" };
        try {
            std::forward<F>(fn)();
            return std::nullopt;
        } catch (const Tango::DevFailed& e) {
            return DbError{ std::string(e.errors[0].desc.in()) };
        }
    }

    TangoConnection& conn_;
};

}  // namespace tango
