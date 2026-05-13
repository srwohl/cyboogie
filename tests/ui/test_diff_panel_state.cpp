#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "MockTangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/PropertyLoader.hpp"
#include "model/TangoPropertyFilter.hpp"
#include "ui/DiffPanel.hpp"
#include "ui/PropertyEditRow.hpp"

using namespace tango;

namespace {

}  // namespace

TEST_CASE("open_diff_import parses .res clipboard data into diff rows", "[ui][diff]") {
    MockTangoDbClient db;
    AppState state{};
    state.db_client = &db;
    state.property_inspector.loader = PropertyLoader{ PropertyLoader::Kind::Device,
                                                      "sys/modbus/001", {} };
    state.property_inspector.property_set = load_properties(
        *state.property_inspector.loader, db, TangoPropertyFilter{ state.show_system_props });

    const std::string clipboard_text =
        "\n# --- sys/modbus/001 properties\n\nsys/modbus/001->new_property: alpha";

    open_diff_import_text(state, clipboard_text);

    CHECK(state.diff_state.open);
    CHECK(state.diff_state.can_apply);
    CHECK(state.diff_state.error.empty());
    REQUIRE(!state.diff_state.rows.empty());
    CHECK(state.diff_state.rows[0].status == "added");
    CHECK(state.diff_state.rows[0].key == "new_property");

    stage_diff_as_dirty(state);

    CHECK_FALSE(state.diff_state.open);
    REQUIRE(state.property_inspector.dirty_rows.size() == 1);
    CHECK(state.property_inspector.dirty_rows[0].key == "new_property");
    CHECK(state.property_inspector.dirty_rows[0].values == std::vector<std::string>{ "alpha" });
    CHECK(state.property_inspector.dirty_rows[0].dirty);
}
