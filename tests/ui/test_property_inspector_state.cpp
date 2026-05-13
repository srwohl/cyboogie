#include <chrono>
#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "model/AppState.hpp"
#include "model/NodeTypes.hpp"
#include "model/PropertyLoader.hpp"
#include "model/TangoPropertyFilter.hpp"
#include "model/TreeModel.hpp"
#include "ui/PropertyApply.hpp"
#include "ui/PropertyEditRow.hpp"
#include "ui/PropertyInspector.hpp"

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
    FAIL("timed out waiting for async UI state");
}

std::unique_ptr<TreeModel> load_device_props_tree(MockTangoDbClient& db,
                                                  AsyncDispatcher& dispatcher,
                                                  DbCache& cache) {
    auto tree = std::make_unique<TreeModel>(db, dispatcher, cache, Tab::Device);
    tree->refresh(true);

    wait_until(dispatcher, [&]() {
        const TreeNode* root = tree->node(0);
        return root && !root->is_loading;
    });

    const TreeNode* domain = tree->node("domain:sys");
    REQUIRE(domain);
    tree->expand(domain->index);

    wait_until(dispatcher, [&]() {
        return tree->node("family:sys/modbus") != nullptr;
    });

    const TreeNode* family = tree->node("family:sys/modbus");
    REQUIRE(family);
    tree->expand(family->index);

    wait_until(dispatcher, [&]() {
        return tree->node("member:sys/modbus/001") != nullptr;
    });

    const TreeNode* member = tree->node("member:sys/modbus/001");
    REQUIRE(member);
    tree->expand(member->index);

    wait_until(dispatcher, [&]() {
        return tree->node("device_props:sys/modbus/001") != nullptr;
    });

    return tree;
}

int row_index_for_key(const PropertyInspectorState& pi, const std::string& key) {
    for (int i = 0; i < static_cast<int>(pi.dirty_rows.size()); ++i) {
        if (pi.dirty_rows[static_cast<size_t>(i)].key == key
            || pi.dirty_rows[static_cast<size_t>(i)].original_key == key) {
            return i;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("PropertyInspector trigger_load populates the inspector state machine", "[ui][property]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    AppState state{};
    state.db_client = &db;
    state.dispatcher = &dispatcher;

    auto tree = load_device_props_tree(db, dispatcher, cache);
    state.trees[static_cast<size_t>(Tab::Device)] = tree.get();
    state.active_tab = static_cast<int>(Tab::Device);
    state.focused_node = tree->node("device_props:sys/modbus/001")->index;
    state.current_path = "device:sys/modbus/001";

    trigger_property_inspector_load(state);
    CHECK(state.property_inspector.load.loading);

    wait_until(dispatcher, [&]() {
        return !state.property_inspector.load.loading && state.property_inspector.property_set.loaded;
    });

    const auto& pi = state.property_inspector;
    REQUIRE(pi.property_set.loaded);
    CHECK(pi.property_set.error.empty());
    CHECK(pi.property_set.entries.size() >= 4);
    CHECK(pi.loader.has_value());
    CHECK(pi.loader->kind == PropertyLoader::Kind::Device);
    CHECK(pi.loader->owner == "sys/modbus/001");

    REQUIRE(!pi.property_set.entries.empty());
    CHECK(pi.property_set.entries[0].key == "description");

    begin_edit(state.property_inspector, 0);
    CHECK(state.property_inspector.editing_row == 0);
    CHECK(std::string(state.property_inspector.edit_key_buf) == "description");

    state.property_inspector.edit_vals_text = "Fixture Modbus device (edited)";
    commit_edit(state.property_inspector);
    REQUIRE(state.property_inspector.dirty_rows.size() > 0);
    CHECK(state.property_inspector.dirty_rows[0].dirty);
    CHECK(state.property_inspector.dirty_rows[0].values
          == std::vector<std::string>{ "Fixture Modbus device (edited)" });
}

TEST_CASE("PropertyInspector apply_all_dirty writes and preserves row errors on failure",
          "[ui][property]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    AppState state{};
    state.db_client = &db;
    state.dispatcher = &dispatcher;

    auto tree = load_device_props_tree(db, dispatcher, cache);
    state.trees[static_cast<size_t>(Tab::Device)] = tree.get();
    state.active_tab = static_cast<int>(Tab::Device);
    state.focused_node = tree->node("device_props:sys/modbus/001")->index;
    state.current_path = "device:sys/modbus/001";

    trigger_property_inspector_load(state);
    wait_until(dispatcher, [&]() {
        return !state.property_inspector.load.loading && state.property_inspector.property_set.loaded;
    });

    begin_edit(state.property_inspector, 0);
    state.property_inspector.edit_vals_text = "Fixture Modbus device (edited)";
    commit_edit(state.property_inspector);
    REQUIRE(state.property_inspector.dirty_rows.size() > 0);

    apply_all_dirty(state);
    wait_until(dispatcher, [&]() { return db.put_call_count() == 1; });
    wait_until(dispatcher, [&]() { return !state.property_inspector.dirty_rows[0].in_flight; });

    CHECK(db.put_call_count() == 1);
    CHECK_FALSE(state.property_inspector.dirty_rows[0].dirty);
    CHECK(state.property_inspector.dirty_rows[0].error.empty());

    begin_edit(state.property_inspector, 0);
    state.property_inspector.edit_vals_text = "Fixture Modbus device (error)";
    commit_edit(state.property_inspector);
    REQUIRE(state.property_inspector.dirty_rows.size() > 0);

    db.set_error_on_next_put(true);
    apply_all_dirty(state);
    wait_until(dispatcher, [&]() { return db.put_call_count() == 2; });
    wait_until(dispatcher, [&]() { return !state.property_inspector.dirty_rows[0].in_flight; });

    CHECK(db.put_call_count() == 2);
    CHECK(state.property_inspector.dirty_rows[0].dirty);
    CHECK_FALSE(state.property_inspector.dirty_rows[0].error.empty());
}

TEST_CASE("PropertyInspector apply_all_dirty can delete a staged row", "[ui][property]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    DbCache cache;

    AppState state{};
    state.db_client = &db;
    state.dispatcher = &dispatcher;

    auto tree = load_device_props_tree(db, dispatcher, cache);
    state.trees[static_cast<size_t>(Tab::Device)] = tree.get();
    state.active_tab = static_cast<int>(Tab::Device);
    state.focused_node = tree->node("device_props:sys/modbus/001")->index;
    state.current_path = "device:sys/modbus/001";

    trigger_property_inspector_load(state);
    wait_until(dispatcher, [&]() {
        return !state.property_inspector.load.loading && state.property_inspector.property_set.loaded;
    });

    REQUIRE(!state.property_inspector.dirty_rows.empty());
    const int row_idx = row_index_for_key(state.property_inspector, "description");
    REQUIRE(row_idx >= 0);

    auto& row = state.property_inspector.dirty_rows[static_cast<size_t>(row_idx)];
    row.marked_deleted = true;
    row.dirty = true;

    apply_all_dirty(state);
    wait_until(dispatcher, [&]() { return db.delete_call_count() == 1; });
    wait_until(dispatcher, [&]() { return !row.in_flight; });

    CHECK(db.delete_call_count() == 1);
    CHECK_FALSE(row.dirty);
    CHECK_FALSE(row.marked_deleted);
    CHECK(row.error.empty());
}
