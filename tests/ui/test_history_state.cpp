#include <chrono>
#include <memory>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "model/AppState.hpp"
#include "model/HistoryState.hpp"
#include "model/PropertyLoader.hpp"
#include "model/TangoPropertyFilter.hpp"
#include "ui/PropertyEditRow.hpp"
#include "ui/PropertyHistoryPanel.hpp"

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

}  // namespace

TEST_CASE("PropertyHistory state loads rows and restores a snapshot into the inspector",
          "[ui][history]") {
    MockTangoDbClient db;
    AsyncDispatcher dispatcher(2);
    AppState state{};
    state.db_client = &db;
    state.dispatcher = &dispatcher;
    state.property_inspector.loader = PropertyLoader{ PropertyLoader::Kind::Device,
                                                      "sys/modbus/001", {} };
    state.property_inspector.property_set = load_properties(
        *state.property_inspector.loader, db, TangoPropertyFilter{ state.show_system_props });
    sync_dirty_rows(state.property_inspector);

    auto& hs = state.property_history;
    hs.open = true;
    hs.loader = *state.property_inspector.loader;
    hs.property_key = "description";
    hs.property_display = "description";

    trigger_history_load(state);

    wait_until(dispatcher, [&]() {
        return !hs.table.load.loading && hs.table.load.loaded;
    });

    REQUIRE(hs.table.load.loaded);
    CHECK(hs.table.load.error.empty());
    CHECK(hs.table.rows.size() == 3);

    restore_history_row(state, 1);

    const int row_idx = 0;
    REQUIRE(state.property_inspector.dirty_rows.size() > static_cast<size_t>(row_idx));
    CHECK(state.property_inspector.dirty_rows[static_cast<size_t>(row_idx)].dirty);
    REQUIRE(!state.property_inspector.dirty_rows[static_cast<size_t>(row_idx)].values.empty());
    CHECK(state.property_inspector.dirty_rows[static_cast<size_t>(row_idx)].values[0]
          == "Fixture Modbus device (prev)");
    CHECK_FALSE(hs.restore_banner.empty());
}

TEST_CASE("History row selection tracks a primary and secondary row", "[ui][history]") {
    HistoryState hs{};

    select_history_row(hs, 0);
    CHECK(hs.selected_row == 0);
    CHECK(hs.second_selected_row == -1);

    select_history_row(hs, 1);
    CHECK(hs.selected_row == 0);
    CHECK(hs.second_selected_row == 1);
}
