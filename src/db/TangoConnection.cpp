#include "TangoConnection.hpp"

#include <tango/tango.h>

#include <spdlog/spdlog.h>

namespace tango {

TangoConnection::TangoConnection() = default;

TangoConnection::~TangoConnection() {
    disconnect();
}

void TangoConnection::connect(const std::string& host, uint16_t port) {
    disconnect();
    host_ = host + ":" + std::to_string(port);
    state_ = ConnState::Connecting;
    try {
        db_ = std::make_unique<Tango::Database>(host, port);
        state_ = ConnState::Connected;
        spdlog::info("Connected to TANGO database at {}:{}", host, port);
    } catch (const Tango::DevFailed& e) {
        error_ = e.errors[0].desc.in();
        state_ = ConnState::Failed;
        spdlog::error("TANGO connect failed: {}", error_);
    } catch (const std::exception& e) {
        error_ = e.what();
        state_ = ConnState::Failed;
        spdlog::error("Connect failed: {}", error_);
    }
}

void TangoConnection::connect_from_env() {
    disconnect();
    const char* tango_host = std::getenv("TANGO_HOST");
    if (!tango_host) {
        error_ = "TANGO_HOST environment variable not set";
        state_ = ConnState::Failed;
        return;
    }
    host_ = tango_host;
    state_ = ConnState::Connecting;
    try {
        db_ = std::make_unique<Tango::Database>();
        state_ = ConnState::Connected;
        spdlog::info("Connected to TANGO database via TANGO_HOST={}", tango_host);
    } catch (const Tango::DevFailed& e) {
        error_ = e.errors[0].desc.in();
        state_ = ConnState::Failed;
        spdlog::error("TANGO connect_from_env failed: {}", error_);
    } catch (const std::exception& e) {
        error_ = e.what();
        state_ = ConnState::Failed;
        spdlog::error("Connect failed: {}", error_);
    }
}

void TangoConnection::disconnect() {
    if (db_) {
        db_.reset();
        spdlog::info("Disconnected from TANGO database");
    }
    state_ = ConnState::Disconnected;
    error_.clear();
}

}  // namespace tango
