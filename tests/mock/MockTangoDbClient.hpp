#pragma once
#include <functional>
#include <string>
#include <vector>

#include "db/TangoDbClient.hpp"
#include "db/TangoConnection.hpp"

namespace tango {

// Minimal stub connection that stays "connected" without touching TANGO.
class StubConnection : public TangoConnection {
public:
    StubConnection() = default;
};

}  // namespace tango
