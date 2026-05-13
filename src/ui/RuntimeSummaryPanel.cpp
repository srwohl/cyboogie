#include "RuntimeSummaryPanel.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include <imgui.h>

#include "TaskPanel.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/DeviceClassList.hpp"
#include "model/TaskNodeSpec.hpp"
#include "model/TaskTableState.hpp"
#include "model/TreeModel.hpp"

namespace tango {

namespace {

std::string normalize_host(std::string host) {
    std::transform(host.begin(), host.end(), host.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto dot = host.find('.');
    if (dot != std::string::npos) host.resize(dot);
    return host;
}

std::string join_lines(const std::vector<std::string>& values) {
    std::string out;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i) out += '\n';
        out += values[i];
    }
    return out;
}

std::optional<InstanceNode> focused_instance(const AppState& state) {
    const TreeNode* node = state.focused_tree_node();
    if (!node) return std::nullopt;
    if (const auto* inst = std::get_if<InstanceNode>(&node->data))
        return *inst;
    return std::nullopt;
}

TaskTableState& summary_table(AppState& state) {
    return state.task_table(RightPanelKind::RuntimeSummary);
}

}  // namespace

static void load_runtime_summary(AppState& state) {
    const auto instance = focused_instance(state);
    auto& t = summary_table(state);
    t.load.loaded_for_path = state.current_path;
    if (!instance) { t.load.loaded = false; t.load.loading = false; return; }

    t.load.loading = true;
    t.load.loaded  = false;
    t.load.error.clear();
    ++t.load.request_token;

    const uint64_t token         = t.load.request_token;
    const std::string server     = instance->server_name;
    const std::string inst_name  = instance->instance_name;
    const std::string full_name  = instance->full_name();
    auto* db                     = state.db_client;
    auto* dispatcher             = state.dispatcher;

    dispatcher->submit([db, dispatcher, &t, token, server, inst_name, full_name]() mutable {
        std::vector<std::vector<std::string>> rows;
        std::string error;

        auto host_res = db->get_server_host(full_name);
        auto dc_res   = db->get_device_class_list(full_name);
        auto starter_res = db->get_devices_for_class("Starter");

        if (std::holds_alternative<DbError>(host_res)) {
            error = std::get<DbError>(host_res).message;
        } else if (std::holds_alternative<DbError>(dc_res)) {
            error = std::get<DbError>(dc_res).message;
        } else if (std::holds_alternative<DbError>(starter_res)) {
            error = std::get<DbError>(starter_res).message;
        } else {
            const std::string host = std::get<std::string>(host_res);
            const auto parsed = parse_device_class_list(
                std::get<std::vector<std::string>>(dc_res), full_name);

            std::vector<std::string> classes;
            std::vector<std::string> devices;
            std::unordered_set<std::string> seen_classes;
            for (const auto& entry : parsed) {
                devices.push_back(entry.device);
                if (seen_classes.insert(entry.class_name).second)
                    classes.push_back(entry.class_name);
            }

            std::vector<std::string> starters_on_host;
            for (const auto& starter : std::get<std::vector<std::string>>(starter_res)) {
                auto starter_host_res = db->get_device_host(starter);
                if (std::holds_alternative<DbError>(starter_host_res))
                    continue;
                if (normalize_host(std::get<std::string>(starter_host_res)) == normalize_host(host))
                    starters_on_host.push_back(starter);
            }

            std::sort(classes.begin(), classes.end());
            std::sort(devices.begin(), devices.end());
            std::sort(starters_on_host.begin(), starters_on_host.end());

            rows = {
                { "Server", server },
                { "Instance", inst_name },
                { "Server instance", full_name },
                { "Host", host },
                { "Device count", std::to_string(devices.size()) },
                { "Class count", std::to_string(classes.size()) },
                { "Starter devices on host",
                  starters_on_host.empty() ? "None found" : join_lines(starters_on_host) },
                { "Classes", classes.empty() ? "None" : join_lines(classes) },
                { "Devices", devices.empty() ? "None" : join_lines(devices) },
            };
        }

        dispatcher->post_to_main([&t, token,
                                   rows  = std::move(rows),
                                   error = std::move(error)]() mutable {
            if (t.load.request_token != token) return;
            t.load.loading = false;
            t.load.loaded  = true;
            t.load.error   = std::move(error);
            t.column_names = { "Field", "Value" };
            t.rows         = std::move(rows);
        });
    });
}

void render_runtime_summary_panel(AppState& state) {
    auto& table = summary_table(state);
    if (!table.load.loading && table.load.loaded_for_path != state.current_path)
        load_runtime_summary(state);

    ImGui::TextDisabled("Server-instance runtime/admin summary");
    render_task_table(table);
}

}  // namespace tango
