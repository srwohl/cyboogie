#include <chrono>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "model/TreeModel.hpp"

using namespace tango;

namespace {

template <typename Predicate>
void wait_until(AsyncDispatcher& dispatcher, Predicate&& ready) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        dispatcher.drain_main_queue();
        if (ready()) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    FAIL("timed out waiting for tree state");
}

}  // namespace

TEST_CASE("TreeModel caches display paths and ownership links on nodes", "[tree][paths]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    TreeModel tree(db, dispatcher, cache, Tab::Server);
    tree.refresh(true);

    wait_until(dispatcher, [&]() {
        const TreeNode* root = tree.node(0);
        return root && !root->is_loading;
    });

    const TreeNode* server = tree.node("server:Modbus");
    REQUIRE(server);
    tree.expand(server->index);

    wait_until(dispatcher, [&]() {
        return tree.node("instance:Modbus/tra1") != nullptr;
    });

    const TreeNode* instance = tree.node("instance:Modbus/tra1");
    REQUIRE(instance);
    tree.expand(instance->index);

    wait_until(dispatcher, [&]() {
        return tree.node("server_class:Modbus/tra1/Modbus") != nullptr;
    });

    const TreeNode* class_node = tree.node("server_class:Modbus/tra1/Modbus");
    REQUIRE(class_node);
    tree.expand(class_node->index);

    wait_until(dispatcher, [&]() {
        return tree.node("server_device:sys/modbus/001") != nullptr;
    });

    const TreeNode* device = tree.node("server_device:sys/modbus/001");
    REQUIRE(device);

    CHECK(device->display_path == "Servers > Modbus > tra1 > Modbus > sys/modbus/001");
    CHECK(device->owning_instance_idx == instance->index);
    CHECK(device->owning_server_idx == server->index);
}
