#pragma once
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <cstdint>
#include <vector>

#include "NodeTypes.hpp"

namespace tango {

class TangoDbClient;
class AsyncDispatcher;
class DbCache;

enum class TreeViewKind {
    Collection = 0,
    Server = 1,
    Device = 2,
    Class = 3,
    Alias = 4,
    AttributeAlias = 5,
    FreeProperty = 6,
};

enum class NodeIcon {
    ServerRoot,
    Server,
    Instance,
    Class,
    Device,
    Loading,
    Error,
};

struct TreeNode {
    NodeData         data;
    std::string      display_name;
    NodeIcon         icon{ NodeIcon::Device };
    int              parent{ -1 };
    std::vector<int> children;
    bool             children_loaded{ false };
    bool             is_loading{ false };
};

struct LoadResult {
    int                       parent_idx;
    std::uint64_t             generation{ 0 };
    std::vector<TreeNode>     new_nodes;
    std::string               error;
};

class TreeModel {
public:
    TreeModel(TangoDbClient& client, AsyncDispatcher& dispatcher, DbCache& cache, TreeViewKind view_kind);
    ~TreeModel();

    void refresh(bool bypass_cache = false);
    void refresh_node(int idx, bool bypass_cache = false);
    void expand(int idx);

    void set_filter(std::string_view filter);
    const std::string& filter() const { return filter_; }
    TreeViewKind view_kind() const { return view_kind_; }

    const std::vector<TreeNode>& nodes() const { return nodes_; }
    int root_idx() const { return 0; }

    bool is_selected(int idx) const;
    void set_selected(int idx);
    void toggle_selected(int idx);
    void clear_selection();
    const std::vector<int>& selected() const { return selected_; }
    std::optional<int> focused() const { return focused_; }

    void move_focus(int delta);

    std::string display_path(int idx) const;
    std::string stable_node_path_id(int idx) const;
    std::optional<int> find_by_stable_path_id(std::string_view stable_path_id) const;
    std::optional<int> find_by_display_path(std::string_view display_path) const;
    std::optional<int> find_owning_instance_for_device(int idx) const;
    std::optional<int> find_owning_server_for_device(int idx) const;

private:
    int alloc_node(NodeData data, std::string display_name, NodeIcon icon, int parent_idx);
    void clear();

    void async_load_root();
    void async_load_servers(int parent_idx);
    void async_load_instances(int parent_idx, std::string server_name);
    void async_load_classes(int parent_idx, std::string server_instance);
    void async_load_devices_in_server_class(int parent_idx, std::string server_instance, std::string class_name);

    void async_load_domains(int parent_idx);
    void async_load_families(int parent_idx, std::string domain_name);
    void async_load_members(int parent_idx, std::string domain_name, std::string family_name);

    void async_load_class_names(int parent_idx);
    void async_load_devices_for_class(int parent_idx, std::string class_name);

    void async_load_device_aliases(int parent_idx);
    void async_load_attribute_aliases(int parent_idx);

    void async_load_free_property_objects(int parent_idx);
    void async_load_free_property_names(int parent_idx, std::string object_name);

    void dispatch_load(int idx);
    void async_load_list(int parent_idx, std::string cache_key, std::chrono::seconds ttl,
                         std::function<bool(std::vector<std::string>&, std::string&)> fetch,
                         std::function<TreeNode(const std::string&)> make_node);

    void enqueue_result(LoadResult r);

    TangoDbClient&    client_;
    AsyncDispatcher&  dispatcher_;
    DbCache&          cache_;
    TreeViewKind      view_kind_;
    std::vector<TreeNode> nodes_;
    std::vector<int>  selected_;
    std::optional<int> focused_;
    std::string       filter_;

    std::uint64_t generation_{ 0 };
    bool          bypass_cache_{ false };
};

}  // namespace tango
