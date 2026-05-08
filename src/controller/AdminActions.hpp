#pragma once

#include <string>
#include <vector>

namespace tango {

class TangoDbClient;
class AsyncDispatcher;
struct AppState;

enum class AdminOperation {
    StartServer,
    StopServer,
    RestartServer,
};

struct ActionTarget {
    std::string collection_name{ "default" };
    std::string host_name{ "unknown" };
    std::string server_name;
    std::string instance_name;

    std::string server_instance() const;
    std::string display_name() const;
};

std::string validate_admin_action(const AppState& state, AdminOperation op,
                                  const ActionTarget& target);

struct AdminActionResult {
    AdminOperation type{ AdminOperation::RestartServer };
    std::vector<ActionTarget> targets;
    std::vector<std::string> failures;
};

class AdminActions {
public:
    AdminActions(TangoDbClient& db_client, AsyncDispatcher& dispatcher);

    void execute_server_action(AppState& state, AdminOperation op, std::vector<ActionTarget> targets);

private:
    bool run_single_action(AdminOperation op, const ActionTarget& target, std::string& failure) const;

    TangoDbClient& db_client_;
    AsyncDispatcher& dispatcher_;
};

}  // namespace tango
