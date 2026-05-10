#pragma once
#include <string>
#include <vector>

namespace tango {

// Presence state for a property key in the database.
// Mirrors Jive's distinction between "key present with value" (Set),
// "key present with empty array" (Empty), and "key absent from DB — class or
// device default applies" (Default).
enum class PropState { Set, Empty, Default };

struct PropertyEntry {
    // Display key: for sub-device groups the "prefix/" is stripped so the
    // inspector shows "timeout" instead of "network/timeout", matching Jive's
    // TaskSubDevicePropertyNode behaviour (cutIdx = subName.length() + 1).
    std::string              key;

    // Raw DB key as stored in the database. Equals key for Device/Class/Object
    // kinds. For SubDevice: "prefix/display_key" — needed by Phase 3.2 write
    // ops to reconstruct the full key for put_device_property().
    std::string              full_db_key;

    std::vector<std::string> values;
    PropState                state{ PropState::Set };
    bool                     locked{ false };  // future: locked by running device
};

// Forward-declared here so PropertySet can store the kind without pulling in
// the full PropertyLoader header. The inspector reads owner_kind to decide
// which DB call to use for Phase 3.2 write operations.
enum class PropertyOwnerKind { Device, Class, Object, SubDevice };

struct PropertySet {
    std::string               owner;       // device name, class name, or object name
    std::string               owner_type;  // "device", "class", or "object"
    PropertyOwnerKind         owner_kind{ PropertyOwnerKind::Device };
    std::vector<PropertyEntry> entries;
    bool                      loaded{ false };
    std::string               error;
};

}  // namespace tango
