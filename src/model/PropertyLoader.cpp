#include "PropertyLoader.hpp"

#include <variant>

#include "db/TangoDbClient.hpp"
#include "model/NodeTraits.hpp"

namespace tango {

// ─── resolve_property_loader ─────────────────────────────────────────────────

std::optional<PropertyLoader> resolve_property_loader(const NodeData& node_data) {
    if (const auto surface = property_surface_for(node_data)) {
        return PropertyLoader{ surface->kind, surface->owner, surface->sub_prefix };
    }
    return std::nullopt;
}

// ─── load_properties ─────────────────────────────────────────────────────────

PropertySet load_properties(const PropertyLoader& loader,
                            TangoDbClient& db,
                            const TangoPropertyFilter& filter) {
    PropertySet result;
    result.owner = loader.owner;
    switch (loader.kind) {
    case PropertyLoader::Kind::Device:
        result.owner_type = "device";
        result.owner_kind = PropertyOwnerKind::Device;
        break;
    case PropertyLoader::Kind::SubDevice:
        result.owner_type = "device";
        result.owner_kind = PropertyOwnerKind::SubDevice;
        break;
    case PropertyLoader::Kind::Class:
        result.owner_type = "class";
        result.owner_kind = PropertyOwnerKind::Class;
        break;
    case PropertyLoader::Kind::Object:
        result.owner_type = "object";
        result.owner_kind = PropertyOwnerKind::Object;
        break;
    }

    // ── Step 1: enumerate property names ─────────────────────────────────────
    // Mirrors Jive's getProperties() step 1: call get_X_property_list() then
    // filter the result.

    std::vector<std::string> names;  // full DB keys (may include "group/name")

    auto handle_error = [&](const DbError& e) -> PropertySet {
        result.error  = e.message;
        result.loaded = true;
        return result;
    };

    if (loader.kind == PropertyLoader::Kind::Device) {
        auto res = db.get_device_property_list(loader.owner, "*");
        if (std::holds_alternative<DbError>(res))
            return handle_error(std::get<DbError>(res));

        const auto& all = std::get<std::vector<std::string>>(res);
        names.reserve(all.size());
        for (const auto& name : all) {
            if (!filter.is_excluded_from_device_view(name))
                names.push_back(name);
        }

    } else if (loader.kind == PropertyLoader::Kind::SubDevice) {
        // Mirrors Jive's TaskSubDevicePropertyNode.getProperties():
        //   db.get_device_property_list(devName, subName + "/*")
        // The DB returns full keys like "network/timeout". We keep the full
        // key in names for the batch fetch; stripping happens in Step 2.
        const std::string wildcard = loader.sub_prefix + "/*";
        auto res = db.get_device_property_list(loader.owner, wildcard);
        if (std::holds_alternative<DbError>(res))
            return handle_error(std::get<DbError>(res));

        const auto& all = std::get<std::vector<std::string>>(res);
        names.reserve(all.size());
        for (const auto& name : all) {
            if (!filter.is_excluded_from_subdevice_view(name))
                names.push_back(name);
        }

    } else if (loader.kind == PropertyLoader::Kind::Class) {
        auto res = db.get_class_property_list(loader.owner, "*");
        if (std::holds_alternative<DbError>(res))
            return handle_error(std::get<DbError>(res));
        names = std::get<std::vector<std::string>>(res);

    } else {  // Object
        auto res = db.get_object_property_list(loader.owner, "*");
        if (std::holds_alternative<DbError>(res))
            return handle_error(std::get<DbError>(res));
        names = std::get<std::vector<std::string>>(res);
    }

    if (names.empty()) {
        result.loaded = true;
        return result;
    }

    // ── Step 2: batch-fetch values ────────────────────────────────────────────
    // Deviation from Jive: Jive calls get_X_property(owner, name) individually
    // for each name (N+1 round-trips). We batch all names in one call.

    DbResult<PropValues> vals_res;
    switch (loader.kind) {
    case PropertyLoader::Kind::Device:
    case PropertyLoader::Kind::SubDevice:
        vals_res = db.get_device_properties(loader.owner, names);
        break;
    case PropertyLoader::Kind::Class:
        vals_res = db.get_class_properties(loader.owner, names);
        break;
    case PropertyLoader::Kind::Object:
        vals_res = db.get_object_properties(loader.owner, names);
        break;
    }

    if (std::holds_alternative<DbError>(vals_res))
        return handle_error(std::get<DbError>(vals_res));

    // ── Step 3: build PropertyEntry list ─────────────────────────────────────

    const auto& pv = std::get<PropValues>(vals_res);
    result.entries.reserve(pv.size());

    // For SubDevice: strip the "prefix/" from the display key so the inspector
    // shows "timeout" instead of "network/timeout", matching Jive's behaviour
    // (cutIdx = subName.length() + 1 in TaskSubDevicePropertyNode.getProperties()).
    const size_t strip_len =
        loader.kind == PropertyLoader::Kind::SubDevice
        ? loader.sub_prefix.size() + 1   // "prefix/" length
        : 0;

    for (const auto& pe : pv) {
        PropertyEntry e;
        e.full_db_key = pe.name;
        e.key         = (strip_len > 0 && pe.name.size() > strip_len)
                        ? pe.name.substr(strip_len)
                        : pe.name;
        e.values      = pe.values;
        e.state       = !pe.in_db            ? PropState::Default
                        : pe.values.empty()  ? PropState::Empty
                                             : PropState::Set;
        result.entries.push_back(std::move(e));
    }

    result.loaded = true;
    return result;
}

}  // namespace tango
