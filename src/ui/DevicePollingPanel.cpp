#include "DevicePollingPanel.hpp"

#include <algorithm>
#include <string>
#include <type_traits>
#include <variant>

#include "TaskPanel.hpp"
#include "model/AppState.hpp"
#include "model/NodeTypes.hpp"
#include "model/TreeModel.hpp"
#include "db/TangoDbClient.hpp"
#include "controller/AsyncDispatcher.hpp"

namespace tango {

// ── Polling loader ────────────────────────────────────────────────────────────
// The only part that knows about polled_attr / polled_cmd and their pair format.

static std::string device_for_polling(const AppState& state) {
    const TreeModel* tree = state.active_tree();
    if (!tree || state.focused_node < 0
        || state.focused_node >= static_cast<int>(tree->nodes().size()))
        return {};
    const auto& node = tree->nodes()[static_cast<size_t>(state.focused_node)];
    return std::visit([](const auto& n) -> std::string {
        using T = std::decay_t<decltype(n)>;
        if constexpr (std::is_same_v<T, DevicePollingTaskNode>) return n.device_name;
        return {};
    }, node.data);
}

static void load_polling(AppState& state) {
    const std::string device = device_for_polling(state);
    auto& t = state.polling_table;
    t.loaded_for_path = state.current_path;
    if (device.empty()) { t.loaded = false; t.loading = false; return; }

    t.loading = true;
    t.loaded  = false;
    t.error.clear();
    ++t.request_token;

    const uint64_t token = t.request_token;
    auto* db             = state.db_client;
    auto* dispatcher     = state.dispatcher;

    dispatcher->submit([db, dispatcher, &t, token, device]() mutable {
        auto res = db->get_device_properties(device, { "polled_attr", "polled_cmd" });

        std::vector<std::vector<std::string>> rows;
        std::string error;

        if (std::holds_alternative<DbError>(res)) {
            error = std::get<DbError>(res).message;
        } else {
            for (const auto& pe : std::get<PropValues>(res)) {
                if (!pe.in_db || pe.values.empty()) continue;
                const bool is_cmd = (pe.name == "polled_cmd");
                const auto& vals  = pe.values;
                for (int i = 0; i + 1 < static_cast<int>(vals.size()); i += 2)
                    rows.push_back({ vals[static_cast<size_t>(i)],
                                     is_cmd ? "command" : "attribute",
                                     vals[static_cast<size_t>(i + 1)] });
            }
            std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
                if (a[1] != b[1]) return a[1] < b[1];  // attribute before command
                return a[0] < b[0];
            });
        }

        dispatcher->post_to_main([&t, token,
                                   rows  = std::move(rows),
                                   error = std::move(error)]() mutable {
            if (t.request_token != token) return;
            t.loading      = false;
            t.loaded       = true;
            t.error        = std::move(error);
            t.column_names = { "Name", "Type", "Period (ms)" };
            t.rows         = std::move(rows);
        });
    });
}

// ── Public entry point ────────────────────────────────────────────────────────

void render_polling_panel(AppState& state) {
    if (!state.polling_table.loading
        && state.polling_table.loaded_for_path != state.current_path)
        load_polling(state);
    render_task_table(state.polling_table);
}

}  // namespace tango
