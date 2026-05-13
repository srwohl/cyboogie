#include "AdminActions.hpp"

#include <tango/tango.h>

#include <algorithm>
#include <cctype>
#include <utility>

#include <spdlog/spdlog.h>

#include "controller/AsyncDispatcher.hpp"
#include "db/TangoDbClient.hpp"
#include "db/TangoConnection.hpp"
#include "model/AppState.hpp"
#include "model/OperationLogEntry.hpp"

namespace tango {

namespace {

std::string normalize_host(std::string host) {
    std::transform(host.begin(), host.end(), host.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto dot = host.find('.');
    if (dot != std::string::npos) host.resize(dot);
    return host;
}

const char* admin_op_label(AdminOperation op) {
    switch (op) {
    case AdminOperation::StartServer: return "Start server";
    case AdminOperation::StopServer: return "Stop server";
    case AdminOperation::RestartServer: return "Restart server";
    }
    return "Server action";
}

bool is_db_error(const DbResult<std::string>& r, std::string& err) {
    if (std::holds_alternative<DbError>(r)) {
        err = std::get<DbError>(r).message;
        return true;
    }
    return false;
}

bool is_db_error(const DbResult<std::vector<std::string>>& r, std::string& err) {
    if (std::holds_alternative<DbError>(r)) {
        err = std::get<DbError>(r).message;
        return true;
    }
    return false;
}

bool send_starter_command(Tango::DeviceProxy& starter, const std::string& command_name,
                          const ActionTarget& target, std::string& failure) {
    try {
        const std::string server_instance = target.server_instance();
        Tango::DeviceData arg;
        arg << server_instance;
        starter.command_inout(command_name, arg);
        return true;
    } catch (const Tango::DevFailed& e) {
        failure = e.errors.length() > 0 ? std::string(e.errors[0].desc.in()) : "TANGO failure";
        return false;
    } catch (const std::exception& e) {
        failure = e.what();
        return false;
    }
}

}  // namespace

std::string ActionTarget::server_instance() const {
    if (server_name.empty() || instance_name.empty()) return {};
    return server_name + "/" + instance_name;
}

std::string ActionTarget::display_name() const {
    const auto si = server_instance();
    return si.empty() ? server_name : si;
}

std::string validate_admin_action(const AppState& state, AdminOperation,
                                  const ActionTarget& target) {
    if (state.read_only) return "Read-only mode is enabled";
    if (!state.conn || state.conn->state() != ConnState::Connected)
        return "Not connected to TANGO";
    if (target.server_name.empty() || target.instance_name.empty())
        return "Select a server instance node to run this action";
    if (state.dialogs.admin_action_in_progress)
        return "Another admin action is currently in progress";
    return {};
}

AdminActions::AdminActions(TangoDbClient& db_client, AsyncDispatcher& dispatcher)
    : db_client_(db_client), dispatcher_(dispatcher) {}

void AdminActions::execute_server_action(AppState& state, AdminOperation op,
                                         std::vector<ActionTarget> targets) {
    state.dialogs.admin_action_in_progress = true;
    show_progress(state.progress, admin_op_label(op), "Starting...", 0);

    dispatcher_.submit([this, &state, op, targets = std::move(targets)]() mutable {
        AdminActionResult result;
        result.type = op;
        result.targets = targets;
        const int total = static_cast<int>(targets.size());

        for (int i = 0; i < total; ++i) {
            const auto& target = targets[static_cast<size_t>(i)];
            std::string failure;
            if (!run_single_action(op, target, failure)) {
                result.failures.push_back(target.display_name() + ": " + failure);
            }

            const int done = i + 1;
            dispatcher_.post_to_main([&state, target_name = target.display_name(),
                                      done, total]() mutable {
                if (!state.progress.active) return;
                const int pct = total > 0 ? (done * 100) / total : 100;
                update_progress(state.progress,
                                target_name + " (" + std::to_string(done) + "/"
                                    + std::to_string(total) + ")",
                                pct);
            });
        }

        dispatcher_.post_to_main([&state, result = std::move(result)]() mutable {
            state.dialogs.admin_action_in_progress = false;
            hide_progress(state.progress);
            OperationLogEntry log;
            log.success = result.failures.empty();
            log.title = (result.type == AdminOperation::StartServer)
                ? "Start server"
                : (result.type == AdminOperation::StopServer ? "Stop server" : "Restart server");
            log.detail = std::to_string(result.targets.size()) + " target(s)";
            if (!result.failures.empty()) {
                log.detail += ", " + std::to_string(result.failures.size()) + " failure(s)";
            }
            for (const auto& f : result.failures) {
                log.failures.push_back(f);
            }
            state.operation_log.push_back(std::move(log));
            if (state.operation_log.size() > 100) {
                state.operation_log.erase(state.operation_log.begin());
            }
        });
    });
}

bool AdminActions::run_single_action(AdminOperation op, const ActionTarget& target,
                                     std::string& failure) const {
    auto host_result = db_client_.get_server_host(target.server_instance());
    if (is_db_error(host_result, failure)) {
        return false;
    }
    std::string target_host = normalize_host(std::get<std::string>(host_result));
    if (target_host.empty()) {
        failure = "Unable to resolve host for server";
        return false;
    }

    auto starters_result = db_client_.get_devices_for_class("Starter");
    if (is_db_error(starters_result, failure)) {
        return false;
    }
    const auto& starters = std::get<std::vector<std::string>>(starters_result);
    if (starters.empty()) {
        failure = "No Starter device found in database";
        return false;
    }

    std::string starter_device;
    for (const auto& dev : starters) {
        auto starter_host_result = db_client_.get_device_host(dev);
        std::string host_err;
        if (is_db_error(starter_host_result, host_err)) continue;
        if (normalize_host(std::get<std::string>(starter_host_result)) == target_host) {
            starter_device = dev;
            break;
        }
    }
    if (starter_device.empty()) {
        failure = "No Starter device found on host '" + target_host + "'";
        return false;
    }

    std::string command_name;
    if (op == AdminOperation::StartServer) command_name = "DevStart";
    else if (op == AdminOperation::StopServer) command_name = "DevStop";
    else command_name = "DevRestart";

    try {
        Tango::DeviceProxy starter(starter_device);
        return send_starter_command(starter, command_name, target, failure);
    } catch (const Tango::DevFailed& e) {
        failure = e.errors.length() > 0 ? std::string(e.errors[0].desc.in()) : "TANGO failure";
        return false;
    } catch (const std::exception& e) {
        failure = e.what();
        return false;
    }
}

}  // namespace tango
