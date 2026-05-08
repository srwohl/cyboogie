#include <spdlog/spdlog.h>

#include "ui/App.hpp"

int main(int argc, char** argv) {
    spdlog::set_level(spdlog::level::debug);
    spdlog::set_pattern("[%H:%M:%S.%e] [%^%l%$] %v");

    tango::App app;
    if (!app.init(argc, argv)) {
        return 1;
    }
    app.run();
    return 0;
}
