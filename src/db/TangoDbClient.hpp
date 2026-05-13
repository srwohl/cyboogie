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

    struct LiveDeviceSummary {
        std::string device_name;
        std::string class_name;
        std::string server_instance;
        std::string db_host;
        std::string server_host;
        std::string dev_type;
        std::string doc_url;
        std::string state_name;
        std::string status_text;
        std::string started_date;
        std::string stopped_date;
        long        server_version{ 0 };
        long        pid{ -1 };
        int         ping_us{ -1 };
        bool        exported{ false };
        std::vector<std::string> polling_status;
    };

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
    virtual DbResult<LiveDeviceSummary> get_live_device_summary(const std::string& device_name);

    // Returns true if the device is registered in the DB, false if not found.
    virtual DbResult<bool> device_exists(const std::string& device_name);

    // Attribute property queries (Phase 4)
    // TANGO stores per-attribute configuration (labels, alarms, event thresholds, etc.)
    // as "attribute properties" — a separate DB namespace from device/class properties.
    // AttrPropEntry: one attribute's properties as returned by get_device/class_attribute_property.
    struct AttrPropEntry {
        std::string attr_name;
        PropValues  props;  // same PropEntry type as device/class props
    };
    using AttrPropList = std::vector<AttrPropEntry>;

    virtual DbResult<std::vector<std::string>> get_device_attribute_list(
        const std::string& device);

    // Query attribute / command names directly from the live device server.
    // Returns DbError if the device is unreachable — callers fall back to DB as needed.
    virtual DbResult<std::vector<std::string>> get_live_attribute_names(
        const std::string& device);
    virtual DbResult<std::vector<std::string>> get_live_command_names(
        const std::string& device);
    virtual DbResult<std::vector<std::string>> get_device_pipe_list(
        const std::string& device);

    virtual DbResult<AttrPropList> get_device_attribute_properties(
        const std::string& device, const std::vector<std::string>& attr_names);
    virtual DbVoidResult put_device_attribute_properties(
        const std::string& device, const AttrPropList& attrs);
    virtual DbVoidResult delete_device_attribute_properties(
        const std::string& device, const std::vector<std::string>& attr_names);

    virtual DbResult<std::vector<std::string>> get_class_attribute_list(
        const std::string& class_name);
    virtual DbResult<AttrPropList> get_class_attribute_properties(
        const std::string& class_name, const std::vector<std::string>& attr_names);
    virtual DbVoidResult put_class_attribute_properties(
        const std::string& class_name, const AttrPropList& attrs);
    virtual DbVoidResult delete_class_attribute_properties(
        const std::string& class_name, const std::vector<std::string>& attr_names);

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
