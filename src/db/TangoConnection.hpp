#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace Tango {
class Database;
}

namespace tango {

enum class ConnState { Disconnected, Connecting, Connected, Failed };

class TangoConnection {
public:
    TangoConnection();
    ~TangoConnection();

    // Non-copyable, movable
    TangoConnection(const TangoConnection&) = delete;
    TangoConnection& operator=(const TangoConnection&) = delete;
    TangoConnection(TangoConnection&&) = default;
    TangoConnection& operator=(TangoConnection&&) = default;

    // Connect using explicit host:port. Synchronous in Phase 1.
    void connect(const std::string& host, uint16_t port);

    // Connect using TANGO_HOST env var.
    void connect_from_env();

    void disconnect();

    ConnState state() const { return state_; }
    const std::string& error() const { return error_; }
    const std::string& host() const { return host_; }

    // Returns nullptr if not connected.
    Tango::Database* db() const { return db_.get(); }

private:
    ConnState state_{ ConnState::Disconnected };
    std::string host_;
    std::string error_;
    std::unique_ptr<Tango::Database> db_;
};

}  // namespace tango
