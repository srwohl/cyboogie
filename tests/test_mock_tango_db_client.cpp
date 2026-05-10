#include <chrono>
#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "model/NodeTypes.hpp"
#include "model/TreeModel.hpp"

using namespace tango;

namespace {

template <typename T>
T require_value(const DbResult<T>& result) {
    REQUIRE(std::holds_alternative<T>(result));
    return std::get<T>(result);
}

template <typename Predicate>
void wait_for_tree(TreeModel& tree, AsyncDispatcher& dispatcher, Predicate&& ready) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        dispatcher.drain_main_queue();
        if (ready(tree)) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    FAIL("tree did not finish loading");
}

std::vector<std::string> child_names(const TreeModel& tree, int parent_idx) {
    std::vector<std::string> out;
    const auto& nodes = tree.nodes();
    REQUIRE(parent_idx >= 0);
    REQUIRE(parent_idx < static_cast<int>(nodes.size()));
    for (int child : nodes[static_cast<std::size_t>(parent_idx)].children) {
        out.push_back(nodes[static_cast<std::size_t>(child)].display_name);
    }
    return out;
}

}  // namespace

TEST_CASE("MockTangoDbClient exposes the full fixture topology", "[mockdb]") {
    MockTangoDbClient db;

    CHECK(require_value(db.get_server_name_list()) ==
          std::vector<std::string>{ "Modbus", "PySerial", "TangoTest" });
    CHECK(require_value(db.get_instance_name_list("Modbus")) == std::vector<std::string>{ "tra1" });
    CHECK(require_value(db.get_instance_name_list("PySerial")) == std::vector<std::string>{ "com1" });
    CHECK(require_value(db.get_instance_name_list("TangoTest")) == std::vector<std::string>{ "test" });

    CHECK(require_value(db.get_server_class_list("Modbus/tra1")) == std::vector<std::string>{ "Modbus" });
    CHECK(require_value(db.get_device_class_list("Modbus/tra1")) ==
          std::vector<std::string>{ "sys/modbus/001", "Modbus" });

    CHECK(require_value(db.get_device_domain()) == std::vector<std::string>{ "sys" });
    CHECK(require_value(db.get_device_family("sys")) ==
          std::vector<std::string>{ "modbus", "serial", "test" });
    CHECK(require_value(db.get_device_member("sys", "modbus")) == std::vector<std::string>{ "001" });
    CHECK(require_value(db.get_device_member("sys", "serial")) == std::vector<std::string>{ "001" });
    CHECK(require_value(db.get_device_member("sys", "test")) == std::vector<std::string>{ "001" });

    CHECK(require_value(db.get_device_alias_list()) ==
          std::vector<std::string>{ "backup_device", "my_device" });
    CHECK(require_value(db.get_device_from_alias("my_device")) == "sys/modbus/001");
    CHECK(require_value(db.get_attribute_alias_list()) ==
          std::vector<std::string>{ "state_alias", "temperature_alias" });
    CHECK(require_value(db.get_attribute_from_alias("temperature_alias"))
          == "sys/modbus/001/temperature");

    CHECK(require_value(db.get_object_list()) ==
          std::vector<std::string>{ "system/diagnostics", "system/mock" });
    CHECK(require_value(db.get_object_property_list("system/mock")) ==
          std::vector<std::string>{ "category", "enabled", "labels", "owner", "title" });

    CHECK(require_value(db.device_exists("sys/modbus/001")));
    CHECK_FALSE(require_value(db.device_exists("sys/missing/001")));
}

TEST_CASE("MockTangoDbClient returns property values and histories", "[mockdb]") {
    MockTangoDbClient db;

    auto props = require_value(db.get_device_properties(
        "sys/modbus/001", { "description", "polled_attr", "polled_cmd", "missing" }));
    REQUIRE(props.size() == 4);
    CHECK(props[0].name == "description");
    CHECK(props[0].values == std::vector<std::string>{ "Fixture Modbus device" });
    CHECK(props[1].values == std::vector<std::string>{ "temperature", "1000", "voltage", "2000" });
    CHECK(props[2].values == std::vector<std::string>{ "Scan", "5000" });
    CHECK_FALSE(props[3].in_db);

    auto history = require_value(db.get_device_property_history("sys/modbus/001", "polled_attr"));
    REQUIRE(history.size() == 3);
    CHECK_FALSE(history[0].is_deleted);
    CHECK(history[0].values == std::vector<std::string>{ "temperature", "1000", "voltage", "2000" });
    CHECK(history[1].values == std::vector<std::string>{ "temperature (prev)", "1000 (prev)",
                                                         "voltage (prev)", "2000 (prev)" });
    CHECK(history[2].is_deleted);

    auto class_props = require_value(db.get_class_properties("Modbus", { "class_version", "driver" }));
    REQUIRE(class_props.size() == 2);
    CHECK(class_props[0].values == std::vector<std::string>{ "1" });

    auto object_history = require_value(db.get_object_property_history("system/mock", "title"));
    REQUIRE(object_history.size() == 3);
    CHECK(object_history[0].property_name == "title");
}

TEST_CASE("MockTangoDbClient mutates fixture state on writes", "[mockdb]") {
    MockTangoDbClient db;

    REQUIRE(db.put_call_count() == 0);
    REQUIRE(db.delete_call_count() == 0);

    CHECK_FALSE(db.put_device_properties("sys/modbus/001",
        { PropEntry{ "new_prop", { "abc" }, true } }).has_value());
    CHECK(db.put_call_count() == 1);

    auto after_put = require_value(db.get_device_properties("sys/modbus/001", { "new_prop" }));
    REQUIRE(after_put.size() == 1);
    CHECK(after_put[0].in_db);
    CHECK(after_put[0].values == std::vector<std::string>{ "abc" });

    CHECK_FALSE(db.delete_device_properties("sys/modbus/001", { "new_prop" }).has_value());
    CHECK(db.delete_call_count() == 1);

    auto after_delete = require_value(db.get_device_properties("sys/modbus/001", { "new_prop" }));
    REQUIRE(after_delete.size() == 1);
    CHECK_FALSE(after_delete[0].in_db);

    db.set_error_on_next_put(true);
    auto err = db.put_device_properties("sys/modbus/001",
        { PropEntry{ "another_prop", { "x" }, true } });
    REQUIRE(err.has_value());
    CHECK(err->message == "Mock put failure");
}

TEST_CASE("MockTangoDbClient drives TreeModel smoke coverage for all tabs", "[mockdb][tree]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    auto load_tree = [&](Tab tab) {
        auto tree = std::make_unique<TreeModel>(db, dispatcher, cache, tab);
        tree->refresh(true);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            const auto& nodes = t.nodes();
            return !nodes.empty() && !nodes[0].is_loading && nodes.size() > 1;
        });
        return tree;
    };

    {
        auto tree = load_tree(Tab::Server);
        CHECK(child_names(*tree, 0) ==
              std::vector<std::string>{ "Modbus", "PySerial", "TangoTest" });
    }

    {
        auto tree = load_tree(Tab::Device);
        auto domain_idx = tree->find_by_stable_path_id("domain:sys");
        REQUIRE(domain_idx.has_value());
        tree->expand(*domain_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("family:sys/modbus").has_value()
                && t.find_by_stable_path_id("family:sys/serial").has_value()
                && t.find_by_stable_path_id("family:sys/test").has_value();
        });
        CHECK(child_names(*tree, *domain_idx) ==
              std::vector<std::string>{ "modbus", "serial", "test" });

        auto family_idx = tree->find_by_stable_path_id("family:sys/modbus");
        REQUIRE(family_idx.has_value());
        tree->expand(*family_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("member:sys/modbus/001").has_value();
        });
        CHECK(child_names(*tree, *family_idx) == std::vector<std::string>{ "001" });

        auto member_idx = tree->find_by_stable_path_id("member:sys/modbus/001");
        REQUIRE(member_idx.has_value());
        tree->expand(*member_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("device_polling:sys/modbus/001").has_value();
        });
        CHECK(tree->find_by_stable_path_id("device_props:sys/modbus/001").has_value());
        CHECK(tree->find_by_stable_path_id("device_polling:sys/modbus/001").has_value());
        CHECK(tree->find_by_stable_path_id("device_events:sys/modbus/001").has_value());
        CHECK(tree->find_by_stable_path_id("device_attconf:sys/modbus/001").has_value());
        CHECK(tree->find_by_stable_path_id("device_logging:sys/modbus/001").has_value());
    }

    {
        auto tree = load_tree(Tab::Class);
        CHECK(child_names(*tree, 0) ==
              std::vector<std::string>{ "Modbus", "PySerial", "TangoTest" });

        auto class_idx = tree->find_by_stable_path_id("class:Modbus");
        REQUIRE(class_idx.has_value());
        tree->expand(*class_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("class_device:Modbus/sys/modbus/001").has_value();
        });
        CHECK(tree->find_by_stable_path_id("class_device:Modbus/sys/modbus/001").has_value());
    }

    {
        auto tree = load_tree(Tab::Alias);
        CHECK(child_names(*tree, 0) ==
              std::vector<std::string>{
                  "backup_device -> sys/test/001",
                  "my_device -> sys/modbus/001",
              });

        auto alias_idx = tree->find_by_stable_path_id("alias:my_device");
        REQUIRE(alias_idx.has_value());
        tree->expand(*alias_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("device_polling:sys/modbus/001").has_value();
        });
        CHECK(tree->find_by_stable_path_id("device_polling:sys/modbus/001").has_value());
    }

    {
        auto tree = load_tree(Tab::AttAlias);
        CHECK(child_names(*tree, 0) ==
              std::vector<std::string>{
                  "state_alias -> sys/test/001/state",
                  "temperature_alias -> sys/modbus/001/temperature",
              });
        auto alias_idx = tree->find_by_stable_path_id("att_alias:temperature_alias");
        REQUIRE(alias_idx.has_value());
        CHECK(tree->nodes()[static_cast<std::size_t>(*alias_idx)].display_name
              == "temperature_alias -> sys/modbus/001/temperature");
    }

    {
        auto tree = load_tree(Tab::Property);
        CHECK(child_names(*tree, 0) ==
              std::vector<std::string>{ "system/diagnostics", "system/mock" });

        auto object_idx = tree->find_by_stable_path_id("object:system/mock");
        REQUIRE(object_idx.has_value());
        tree->expand(*object_idx);
        wait_for_tree(*tree, dispatcher, [](const TreeModel& t) {
            return t.find_by_stable_path_id("property:system/mock/title").has_value();
        });
        CHECK(tree->find_by_stable_path_id("property:system/mock/title").has_value());
    }
}
