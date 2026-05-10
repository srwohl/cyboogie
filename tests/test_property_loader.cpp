#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "model/NodeTypes.hpp"
#include "model/PropertyLoader.hpp"
#include "model/TangoPropertyFilter.hpp"

using namespace tango;

namespace {

const PropertyEntry* find_entry(const PropertySet& set, const std::string& key) {
    auto it = std::find_if(set.entries.begin(), set.entries.end(),
                           [&](const PropertyEntry& entry) { return entry.key == key; });
    return it == set.entries.end() ? nullptr : &*it;
}

}  // namespace

TEST_CASE("TangoPropertyFilter classifies all Tango property categories", "[property][filter]") {
    TangoPropertyFilter filter{};

    CHECK(filter.is_poll_cfg("is_polled"));
    CHECK(filter.is_poll_cfg("polling_period"));
    CHECK(filter.is_system_item("polled_attr"));
    CHECK(filter.is_system_item("non_auto_polled_cmd"));
    CHECK(filter.is_log_cfg("logging_level"));
    CHECK(filter.is_log_cfg("current_logging_target"));
    CHECK(filter.is_hdb_cfg("is_archived"));

    CHECK(filter.is_excluded_from_device_view("group/timeout"));
    CHECK(filter.is_excluded_from_subdevice_view("logging_path"));
    CHECK_FALSE(filter.is_excluded_from_device_view("description"));

    TangoPropertyFilter show_all{ .show_system = true };
    CHECK_FALSE(show_all.is_excluded_from_device_view("polled_attr"));
    CHECK_FALSE(show_all.is_excluded_from_device_view("logging_level"));
    CHECK_FALSE(show_all.is_excluded_from_device_view("is_archived"));
    CHECK(show_all.is_excluded_from_device_view("group/timeout"));
}

TEST_CASE("PropertyLoader resolves device, class, object, and subdevice nodes", "[property][loader]") {
    CHECK(resolve_property_loader(DeviceEventsTaskNode{ "sys/modbus/001" }).has_value() == false);
    CHECK(resolve_property_loader(DeviceAttributeConfigTaskNode{ "sys/modbus/001" }).has_value() == false);
    CHECK(resolve_property_loader(DeviceLoggingTaskNode{ "sys/modbus/001" }).has_value() == false);

    auto device = resolve_property_loader(DevicePropertiesTaskNode{ "sys/modbus/001" });
    REQUIRE(device.has_value());
    CHECK(device->kind == PropertyLoader::Kind::Device);
    CHECK(device->owner == "sys/modbus/001");

    auto subdevice = resolve_property_loader(SubDevicePropertiesTaskNode{ "sys/modbus/001", "group" });
    REQUIRE(subdevice.has_value());
    CHECK(subdevice->kind == PropertyLoader::Kind::SubDevice);
    CHECK(subdevice->sub_prefix == "group");
}

TEST_CASE("PropertyLoader keeps long multiline values and filters Tango system properties",
          "[property][loader]") {
    MockTangoDbClient db;

    PropertyLoader device_loader{ PropertyLoader::Kind::Device, "sys/modbus/001", {} };

    auto filtered = load_properties(device_loader, db, TangoPropertyFilter{ false });
    REQUIRE(filtered.loaded);
    REQUIRE(filtered.error.empty());

    CHECK(find_entry(filtered, "description") != nullptr);
    const PropertyEntry* long_text = find_entry(filtered, "long_text");
    REQUIRE(long_text != nullptr);
    REQUIRE(long_text->values.size() == 10);
    CHECK(long_text->values.front() == "line 1");
    CHECK(long_text->values.back() == "line 10");

    CHECK(find_entry(filtered, "is_polled") == nullptr);
    CHECK(find_entry(filtered, "polled_attr") == nullptr);
    CHECK(find_entry(filtered, "logging_level") == nullptr);
    CHECK(find_entry(filtered, "is_archived") == nullptr);
    CHECK(find_entry(filtered, "group/timeout") == nullptr);

    auto expanded = load_properties(device_loader, db, TangoPropertyFilter{ true });
    REQUIRE(expanded.loaded);
    REQUIRE(expanded.error.empty());

    CHECK(find_entry(expanded, "is_polled") != nullptr);
    CHECK(find_entry(expanded, "polled_attr") != nullptr);
    CHECK(find_entry(expanded, "non_auto_polled_attr") != nullptr);
    CHECK(find_entry(expanded, "logging_level") != nullptr);
    CHECK(find_entry(expanded, "is_archived") != nullptr);
    CHECK(find_entry(expanded, "group/timeout") == nullptr);
}

TEST_CASE("PropertyLoader strips subdevice prefixes and preserves values", "[property][loader]") {
    MockTangoDbClient db;

    PropertyLoader sub_loader{ PropertyLoader::Kind::SubDevice, "sys/modbus/001", "group" };
    auto set = load_properties(sub_loader, db, TangoPropertyFilter{ false });
    REQUIRE(set.loaded);
    REQUIRE(set.error.empty());

    const PropertyEntry* timeout = find_entry(set, "timeout");
    REQUIRE(timeout != nullptr);
    CHECK(timeout->full_db_key == "group/timeout");
    CHECK(timeout->values == std::vector<std::string>{ "5000" });

    const PropertyEntry* mode = find_entry(set, "mode");
    REQUIRE(mode != nullptr);
    CHECK(mode->full_db_key == "group/mode");
    CHECK(mode->values == std::vector<std::string>{ "automatic" });
}
