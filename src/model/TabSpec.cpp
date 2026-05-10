#include "TabSpec.hpp"

#include <cstddef>
#include <array>

namespace tango {

namespace {

constexpr std::array<TabSpec, kTabCount> kAllTabSpecs{{
    { Tab::Collection, "Col", "Collection view", "Collection" },
    { Tab::Server, "Srv", "Server view", "Servers" },
    { Tab::Device, "Dev", "Device view", "Devices" },
    { Tab::Class, "Cls", "Class view", "Classes" },
    { Tab::Alias, "Alias", "Device alias view", "Device Aliases" },
    { Tab::AttAlias, "Att", "Attribute alias view", "Attribute Aliases" },
    { Tab::Property, "Prop", "Free property view", "Free Properties" },
}};

}  // namespace

const TabSpec& tab_spec(Tab tab) {
    return kAllTabSpecs[static_cast<std::size_t>(tab)];
}

const std::array<TabSpec, kTabCount>& all_tab_specs() {
    return kAllTabSpecs;
}

}  // namespace tango
