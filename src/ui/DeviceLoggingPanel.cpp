#include "DeviceLoggingPanel.hpp"

#include <string>
#include <string_view>
#include <variant>

#include "TaskPanel.hpp"
#include "model/AppState.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TaskTableState.hpp"
#include "model/TreeModel.hpp"
#include "db/TangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"

namespace tango {

// ── Logging loader ────────────────────────────────────────────────────────────

static std::string device_for_logging(const AppState& state) {
    const TreeNode* node = state.focused_tree_node();
    if (!node) return {};
    const auto target = task_target_for(node->data);
    if (!target || target->task != TaskKind::DeviceLogging) return {};
    return target->owner;
}

static TaskTableState& logging_table(AppState& state) {
    return state.task_table(RightPanelKind::Logging);
}

static void load_logging(AppState& state) {
    const std::string device = device_for_logging(state);
    auto& t = logging_table(state);
    t.load.loaded_for_path = state.current_path;
    if (device.empty()) { t.load.loaded = false; t.load.loading = false; return; }

    t.load.loading = true;
    t.load.loaded  = false;
    t.load.error.clear();
    ++t.load.request_token;

    const uint64_t token = t.load.request_token;
    auto* db             = state.db_client;
    auto* dispatcher     = state.dispatcher;

    dispatcher->submit([db, dispatcher, &t, token, device]() mutable {
        // Some stacks write current_* while others use cur_* for runtime values.
        auto res = db->get_device_properties(
            device, { "logging_level", "cur_logging_level", "current_logging_level",
                      "logging_target", "cur_logging_target", "current_logging_target",
                      "logging_rft" });

        std::vector<std::vector<std::string>> rows;
        std::string error;

        if (std::holds_alternative<DbError>(res)) {
            error = std::get<DbError>(res).message;
        } else {
            // Build rows in a fixed display order matching Jive's panel layout.
            struct Row { const char* label; const char* key; };
            constexpr Row kOrder[] = {
                { "Logging level",          "logging_level"         },
                { "Current logging level",  "current_logging_level" },
                { "Logging target",         "logging_target"        },
                { "Current logging target", "current_logging_target"},
                { "Logging RFT",            "logging_rft"           },
            };
            const auto& props = std::get<PropValues>(res);
            for (const auto& row : kOrder) {
                std::string val;
                for (const auto& pe : props) {
                    const bool key_match =
                        pe.name == row.key
                        || (std::string_view{ row.key } == "current_logging_level"
                            && pe.name == "cur_logging_level")
                        || (std::string_view{ row.key } == "current_logging_target"
                            && pe.name == "cur_logging_target");
                    if (key_match && pe.in_db && !pe.values.empty()) {
                        for (size_t i = 0; i < pe.values.size(); ++i) {
                            if (i) val += ", ";
                            val += pe.values[i];
                        }
                    }
                }
                rows.push_back({ row.label, val });
            }
        }

        dispatcher->post_to_main([&t, token,
                                   rows  = std::move(rows),
                                   error = std::move(error)]() mutable {
            if (t.load.request_token != token) return;
            t.load.loading = false;
            t.load.loaded  = true;
            t.load.error   = std::move(error);
            t.column_names = { "Property", "Value" };
            t.rows         = std::move(rows);
        });
    });
}

// ── Public entry point ────────────────────────────────────────────────────────

void render_logging_panel(AppState& state) {
    auto& table = logging_table(state);
    if (!table.load.loading && table.load.loaded_for_path != state.current_path)
        load_logging(state);
    render_task_table(table);
}

}  // namespace tango
