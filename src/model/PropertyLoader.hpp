#pragma once
#include <optional>
#include <string>

#include "NodeTypes.hpp"
#include "PropertySet.hpp"
#include "TangoPropertyFilter.hpp"

namespace tango {

class TangoDbClient;

// C++ equivalent of Jive's PropertyNode abstract class hierarchy.
//
// Jive expresses per-node-kind load/write differences via OOP:
//   PropertyNode (abstract)
//     TaskDevicePropertyNode    — device props, filters system items + slash-names
//     TaskClassPropertyNode     — class props, no system filter
//     TaskFreePropertyNode      — object/free props
//     TaskSubDevicePropertyNode — device props scoped to a "group/" prefix
//
// Deviation from Jive: we use a plain struct + free functions instead of
// virtual dispatch. Reason: async closures capture loaders by value with
// zero heap allocation. A polymorphic PropertyNode* would require shared_ptr
// for thread-safe lifetime management across the worker/main-thread boundary.
// At four variants the switch is small enough that OOP adds ceremony without
// payoff.  If new kinds appear (e.g. attribute-property in Phase 4.1), add to
// the Kind enum and extend the two free functions below.

struct PropertyLoader {
    enum class Kind { Device, Class, Object, SubDevice };

    Kind        kind;
    std::string owner;      // device/class/object name — Jive: getName()
    std::string sub_prefix; // SubDevice only: "groupname" (no trailing slash).
                            // DB wildcard: sub_prefix + "/*".
                            // Full DB write key: sub_prefix + "/" + display_key.
};

// Resolve the appropriate loader for the focused tree node.
// Returns nullopt when the node kind has no property inspector surface
// (e.g. root nodes, polling/event task nodes).
//
// Mirrors how Jive's MainPanel.valueChanged() selects the PropertyNode to
// pass to PropertyPanel.setSource().
std::optional<PropertyLoader> resolve_property_loader(const NodeData& node_data);

// Synchronous property load — call on a worker thread.
// Mirrors Jive's PropertyNode.getProperties() → String[][].
//
// Deviation from Jive: Jive issues one get_device_property() call per name
// (N+1 queries). We batch all names in one get_device_properties() call.
//
// The returned PropertySet is complete (loaded=true) even on partial error;
// error field is non-empty when the DB call failed.
PropertySet load_properties(const PropertyLoader& loader,
                            TangoDbClient& db,
                            const TangoPropertyFilter& filter);

}  // namespace tango
