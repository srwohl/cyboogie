#include "DevicePipePanel.hpp"

#include <string>
#include <variant>
#include <vector>

#include "TaskPanel.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TaskTableState.hpp"
#include "model/TreeModel.hpp"

namespace tango {

static std::string device_for_pipes(const AppState& state) {
    const TreeNode* node = state.focused_tree_node();
    if (!node) return {};
    const auto target = task_target_for(node->data);
    if (!target || target->task != TaskKind::DevicePipes) return {};
    return target->owner;
}

static TaskTableState& pipe_table(AppState& state) {
    return state.task_table(RightPanelKind::Pipes);
}

static void load_pipes(AppState& state) {
    const std::string device = device_for_pipes(state);
    auto& t = pipe_table(state);
    t.load.loaded_for_path = state.current_path;
    if (device.empty()) { t.load.loaded = false; t.load.loading = false; return; }

    t.load.loading = true;
    t.load.loaded  = false;
    t.load.error.clear();
    ++t.load.request_token;

    const uint64_t token     = t.load.request_token;
    auto* db                 = state.db_client;
    auto* dispatcher         = state.dispatcher;

    dispatcher->submit([db, dispatcher, &t, token, device]() mutable {
        auto res = db->get_device_pipe_list(device);

        std::vector<std::vector<std::string>> rows;
        std::string error;

        if (std::holds_alternative<DbError>(res)) {
            error = std::get<DbError>(res).message;
        } else {
            for (const auto& pipe_name : std::get<std::vector<std::string>>(res))
                rows.push_back({ pipe_name });
        }

        dispatcher->post_to_main([&t, token,
                                   rows  = std::move(rows),
                                   error = std::move(error)]() mutable {
            if (t.load.request_token != token) return;
            t.load.loading = false;
            t.load.loaded  = true;
            t.load.error   = std::move(error);
            t.column_names = { "Pipe" };
            t.rows         = std::move(rows);
        });
    });
}

void render_pipe_panel(AppState& state) {
    auto& table = pipe_table(state);
    if (!table.load.loading && table.load.loaded_for_path != state.current_path)
        load_pipes(state);
    render_task_table(table);
}

}  // namespace tango
