#include "App.hpp"

#include <cstddef>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <spdlog/spdlog.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "MainWindow.hpp"
#include "Theme.hpp"
#include "controller/AdminActions.hpp"
#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "MockTangoDbClient.hpp"
#include "db/TangoConnection.hpp"
#include "db/TangoDbClient.hpp"
#include "model/AppState.hpp"
#include "model/TabSpec.hpp"
#include "model/TreeModel.hpp"

namespace tango {

#ifndef TANGO_ASSET_DIR
#define TANGO_ASSET_DIR "assets"
#endif

static void glfw_error_callback(int error, const char* desc) {
    spdlog::error("GLFW error {}: {}", error, desc);
}

static void refresh_active_tree(AppState& state, bool bypass_cache) {
    TreeModel* tree = state.active_tree();
    if (tree == nullptr) return;
    if (state.focused_node >= 0) {
        tree->refresh_node(state.focused_node, bypass_cache);
    } else {
        tree->refresh(bypass_cache);
    }
}

class MockTangoConnection : public TangoConnection {
public:
    void connect(const std::string&, uint16_t) override {}
    void connect_from_env() override {}
    void disconnect() override {}

    ConnState state() const override { return ConnState::Connected; }
    const std::string& error() const override { return error_; }
    const std::string& host() const override { return host_; }
    Tango::Database* db() const override { return nullptr; }

private:
    std::string host_{ "mock" };
    std::string error_;
};

App::App() = default;
App::~App() { shutdown(); }

bool App::init(int argc, char** argv) {
    // ----------------------------------------------------------------
    // Parse CLI args
    // ----------------------------------------------------------------
    std::string cli_host;
    int         cli_port = 0;
    bool        mock_mode = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
            std::string hp = argv[++i];
            auto colon = hp.find(':');
            if (colon != std::string::npos) {
                cli_host = hp.substr(0, colon);
                cli_port = std::stoi(hp.substr(colon + 1));
            } else {
                cli_host = hp;
                cli_port = 10000;
            }
        } else if (std::strcmp(argv[i], "--readonly") == 0) {
            // set after state is created
        } else if (std::strcmp(argv[i], "--mock") == 0) {
            mock_mode = true;
        }
    }

    // ----------------------------------------------------------------
    // GLFW + OpenGL
    // ----------------------------------------------------------------
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        spdlog::error("GLFW init failed");
        return false;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(1280, 800, "boogie - TANGO database browser", nullptr, nullptr);
    if (!window_) {
        spdlog::error("GLFW window creation failed");
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1);  // vsync

    // ----------------------------------------------------------------
    // ImGui
    // ----------------------------------------------------------------
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    setup_imgui();
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // ----------------------------------------------------------------
    // App objects
    // ----------------------------------------------------------------
    if (mock_mode) {
        conn_ = std::make_unique<MockTangoConnection>();
    } else {
        conn_ = std::make_unique<TangoConnection>();
    }
    if (mock_mode) {
        db_client_ = std::make_unique<MockTangoDbClient>();
    } else {
        db_client_ = std::make_unique<TangoDbClient>(*conn_);
    }
    dispatcher_ = std::make_unique<AsyncDispatcher>(4);
    db_cache_   = std::make_unique<DbCache>();
    admin_actions_ = std::make_unique<AdminActions>(*db_client_, *dispatcher_);
    state_      = std::make_unique<AppState>();
    for (const TabSpec& spec : all_tab_specs()) {
        trees_[static_cast<std::size_t>(spec.tab)] =
            std::make_unique<TreeModel>(*db_client_, *dispatcher_, *db_cache_, spec.tab);
    }

    state_->conn         = conn_.get();
    state_->db_client    = db_client_.get();
    state_->dispatcher   = dispatcher_.get();
    state_->db_cache     = db_cache_.get();
    state_->admin_actions = admin_actions_.get();
    state_->active_tab   = static_cast<int>(Tab::Server);
    for (std::size_t i = 0; i < trees_.size(); ++i) {
        state_->trees[i] = trees_[i].get();
    }

    // Parse --readonly after state is created
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--readonly") == 0) {
            state_->read_only = true;
        }
    }

    // ----------------------------------------------------------------
    // Initial connection
    // ----------------------------------------------------------------
    if (mock_mode) {
        for (auto& tree : trees_) {
            if (tree) tree->refresh(true);
        }
    } else {
        if (!cli_host.empty()) {
            strncpy(state_->connect_host, cli_host.c_str(), sizeof(state_->connect_host) - 1);
            state_->connect_port = cli_port;
            conn_->connect(cli_host, static_cast<uint16_t>(cli_port));
        } else {
            // Try TANGO_HOST env var
            conn_->connect_from_env();
        }

        if (conn_->state() == ConnState::Connected) {
            refresh_active_tree(*state_, false);
        } else if (conn_->state() == ConnState::Failed) {
            // Show connect dialog on startup if auto-connect failed
            state_->dialogs.show_connect = true;
        }
    }

    return true;
}

void App::setup_imgui() {
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    io.IniFilename = "imgui.ini";

    // Keep the text font focused on text. Icons are supplied by the bundled
    // Font Awesome font below so we do not depend on system symbol coverage.
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    builder.AddRanges(io.Fonts->GetGlyphRangesGreek());

    static ImVector<ImWchar> glyph_ranges;
    builder.BuildRanges(&glyph_ranges);

    // Candidate fonts, in preference order. All ship on Ubuntu/Debian/conda.
    const char* font_candidates[] = {
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        nullptr,
    };

    bool loaded = false;
    for (const char** p = font_candidates; *p && !loaded; ++p) {
        if (FILE* f = fopen(*p, "rb")) {
            fclose(f);
            ImFontConfig cfg;
            cfg.OversampleH = 2;
            cfg.OversampleV = 2;
            io.Fonts->AddFontFromFileTTF(*p, 16.f, &cfg, glyph_ranges.Data);
            loaded = true;
            spdlog::info("Loaded font: {}", *p);
        }
    }
    if (!loaded) {
        // Absolute fallback: built-in ProggyClean.
        spdlog::warn("No system font found; falling back to built-in ASCII font");
        io.Fonts->AddFontDefault();
    }

    static constexpr ImWchar icon_ranges[] = { 0xf000, 0xf8ff, 0 };
    const std::string icon_font_path = std::string(TANGO_ASSET_DIR) + "/fonts/fa-solid-900.ttf";
    if (FILE* f = std::fopen(icon_font_path.c_str(), "rb")) {
        std::fclose(f);
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.PixelSnapH = true;
        cfg.GlyphMinAdvanceX = 16.f;
        io.Fonts->AddFontFromFileTTF(icon_font_path.c_str(), 14.f, &cfg, icon_ranges);
        spdlog::info("Loaded icon font: {}", icon_font_path);
    } else {
        spdlog::warn("Icon font not found: {}", icon_font_path);
    }

    Theme::apply_dark();
}

void App::run() {
    while (!glfwWindowShouldClose(window_)) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        tick();

        ImGui::Render();

        int fb_w, fb_h;
        glfwGetFramebufferSize(window_, &fb_w, &fb_h);
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.13f, 0.14f, 0.15f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window_);
    }
}

void App::tick() {
    handle_global_keys();
    if (dispatcher_) dispatcher_->drain_main_queue();
    render_main_window(*state_);
}

void App::handle_global_keys() {
    // F5: refresh
    if (ImGui::IsKeyPressed(ImGuiKey_F5)) {
        refresh_active_tree(*state_, true);
    }

    // Alt+Left: navigate back
    if (ImGui::GetIO().KeyAlt && ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        if (auto e = state_->nav_history.go_back()) {
            state_->apply_nav_entry(*e);
        }
    }

    // Alt+Right: navigate forward
    if (ImGui::GetIO().KeyAlt && ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        if (auto e = state_->nav_history.go_forward()) {
            state_->apply_nav_entry(*e);
        }
    }

    // Number keys switch tabs in registry order.
    if (!ImGui::GetIO().WantTextInput) {
        const auto& specs = all_tab_specs();
        for (int i = 0; i < static_cast<int>(specs.size()); ++i) {
            ImGuiKey k = static_cast<ImGuiKey>(static_cast<int>(ImGuiKey_1) + i);
            if (ImGui::IsKeyPressed(k)) {
                state_->active_tab = static_cast<int>(specs[static_cast<std::size_t>(i)].tab);
            }
        }
    }

    // Ctrl+K: connect dialog
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K)) {
        state_->dialogs.show_connect = true;
    }

    // Ctrl+P: global jump bar
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_P)) {
        state_->show_global_jump = true;
        state_->focus_global_jump = true;
        state_->global_jump_status.clear();
    }

    // Ctrl+N: quick device setup
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N)) {
        state_->dialogs.show_device_setup = true;
    }
}

void App::shutdown() {
    if (window_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        glfwDestroyWindow(window_);
        glfwTerminate();
        window_ = nullptr;
    }
}

}  // namespace tango
