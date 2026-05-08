#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/NodeTypes.hpp"

namespace tango {

class TangoDbClient;

struct NodeLocation {
    int                      tab{ 0 };
    std::string              display_path;
    std::string              stable_path_id;
    std::vector<std::string> reveal_path_ids;
};

class NodeLocator {
public:
    explicit NodeLocator(TangoDbClient& db_client);

    std::optional<NodeLocation> locate_query(std::string_view query) const;
    std::optional<NodeLocation> locate_device(std::string_view device_name) const;
    std::optional<NodeLocation> locate_server_admin(std::string_view server_instance) const;
    std::optional<NodeLocation> locate_related(const NodeData& node) const;
    std::optional<NodeLocation> locate_server_for_device(std::string_view device_name) const;

private:
    TangoDbClient& db_client_;
};

}  // namespace tango
