#pragma once
#include <array>
#include <memory>
#include <string>

#include "model/NodeTypes.hpp"

struct GLFWwindow;

namespace tango {

class TangoConnection;
class TangoDbClient;
class TreeModel;
class AsyncDispatcher;
class DbCache;
class AdminActions;
struct AppState;

class App {
public:
    App();
    ~App();

    // Parses CLI args and sets initial state. Returns false on error.
    bool init(int argc, char** argv);

    // Runs the main loop. Blocks until the window is closed.
    void run();

private:
    void setup_imgui();
    void tick();
    void handle_global_keys();
    void shutdown();

    GLFWwindow* window_{ nullptr };

    std::unique_ptr<TangoConnection> conn_;
    std::unique_ptr<TangoDbClient>   db_client_;
    std::unique_ptr<AsyncDispatcher> dispatcher_;
    std::unique_ptr<DbCache>         db_cache_;
    std::unique_ptr<AdminActions>    admin_actions_;
    std::array<std::unique_ptr<TreeModel>, kTabCount> trees_;
    std::unique_ptr<AppState>        state_;
};

}  // namespace tango
