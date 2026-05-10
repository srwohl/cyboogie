#include "TreeModel.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <spdlog/spdlog.h>

#include "controller/AsyncDispatcher.hpp"
#include "db/DbCache.hpp"
#include "db/TangoDbClient.hpp"
#include "model/DeviceClassList.hpp"

namespace tango {

TreeModel::TreeModel(TangoDbClient& client, AsyncDispatcher& dispatcher, DbCache& cache,
                     Tab tab)
    : client_(client), dispatcher_(dispatcher), cache_(cache), tab_(tab) {
    clear();
}

TreeModel::~TreeModel() = default;

namespace {

NodeData root_node_for_tab(Tab tab) {
    switch (tab) {
    case Tab::Collection:
        return CollectionRootNode{};
    case Tab::Server:
        return ServerRootNode{};
    case Tab::Device:
        return DeviceRootNode{};
    case Tab::Class:
        return ClassRootNode{};
    case Tab::Alias:
        return AliasRootNode{};
    case Tab::AttAlias:
        return AttributeAliasRootNode{};
    case Tab::Property:
        return FreePropertyRootNode{};
    case Tab::Count:
        break;
    }
    return CollectionRootNode{};
}

}  // namespace

void TreeModel::clear() {
    nodes_.clear();
    selected_.clear();
    focused_.reset();

    const TabSpec& spec = tab_spec(tab_);
    alloc_node(root_node_for_tab(tab_), spec.root_label, NodeIcon::ServerRoot, -1);
}

int TreeModel::alloc_node(NodeData data, std::string display_name, NodeIcon icon, int parent_idx) {
    int idx = static_cast<int>(nodes_.size());
    TreeNode& node = nodes_.emplace_back();
    node.data = std::move(data);
    node.display_name = std::move(display_name);
    node.icon = icon;
    node.parent = parent_idx;
    if (parent_idx >= 0) nodes_[static_cast<size_t>(parent_idx)].children.push_back(idx);
    return idx;
}

void TreeModel::refresh(bool bypass_cache) {
    ++generation_;
    bypass_cache_ = bypass_cache;
    clear();
    nodes_[0].is_loading = true;
    async_load_root();
}

void TreeModel::refresh_node(int idx, bool bypass_cache) {
    if (idx < 0 || idx >= static_cast<int>(nodes_.size())) return;
    ++generation_;
    bypass_cache_ = bypass_cache;
    TreeNode& node = nodes_[static_cast<size_t>(idx)];
    node.children.clear();
    node.children_loaded = false;
    node.is_loading = true;
    dispatch_load(idx);
}

void TreeModel::expand(int idx) {
    if (idx < 0 || idx >= static_cast<int>(nodes_.size())) return;
    TreeNode& node = nodes_[static_cast<size_t>(idx)];
    if (node.children_loaded || node.is_loading) return;
    node.is_loading = true;
    dispatch_load(idx);
}

void TreeModel::dispatch_load(int idx) {
    TreeNode& node = nodes_[static_cast<size_t>(idx)];
    std::visit(
        [&](const auto& n) {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, ServerRootNode> || std::is_same_v<T, CollectionRootNode>
                          || std::is_same_v<T, DeviceRootNode> || std::is_same_v<T, ClassRootNode>
                          || std::is_same_v<T, AliasRootNode>
                          || std::is_same_v<T, AttributeAliasRootNode>
                          || std::is_same_v<T, FreePropertyRootNode>) {
                async_load_root();
            } else if constexpr (std::is_same_v<T, ServerNameNode>) {
                async_load_instances(idx, n.server_name);
            } else if constexpr (std::is_same_v<T, InstanceNode>) {
                async_load_classes(idx, n.full_name());
            } else if constexpr (std::is_same_v<T, ClassInServerNode>) {
                async_load_devices_in_server_class(idx, n.server_instance, n.class_name);
            } else if constexpr (std::is_same_v<T, DeviceDomainNode>) {
                async_load_families(idx, n.domain_name);
            } else if constexpr (std::is_same_v<T, DeviceFamilyNode>) {
                async_load_members(idx, n.domain_name, n.family_name);
            } else if constexpr (std::is_same_v<T, ClassNameNode>) {
                async_load_devices_for_class(idx, n.class_name);
            } else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) {
                async_load_free_property_names(idx, n.object_name);
            } else if constexpr (std::is_same_v<T, DeviceInServerNode>) {
                std::string dev = n.device_name;
                sync_add_device_task_nodes(idx, std::move(dev));
            } else if constexpr (std::is_same_v<T, DeviceMemberNode>) {
                std::string dev = n.full_name();
                sync_add_device_task_nodes(idx, std::move(dev));
            } else if constexpr (std::is_same_v<T, DeviceInClassNode>) {
                std::string dev = n.device_name;
                sync_add_device_task_nodes(idx, std::move(dev));
            } else if constexpr (std::is_same_v<T, DeviceAliasNode>) {
                std::string dev = n.device_name;
                sync_add_device_task_nodes(idx, std::move(dev));
            } else {
                node.children_loaded = true;
                node.is_loading = false;
            }
        },
        node.data);
}

void TreeModel::sync_add_device_task_nodes(int parent_idx, std::string device_name) {
    alloc_node(DevicePropertiesTaskNode{device_name},      "Properties",     NodeIcon::Device, parent_idx);
    alloc_node(DevicePollingTaskNode{device_name},         "Polling",        NodeIcon::Device, parent_idx);
    alloc_node(DeviceEventsTaskNode{device_name},          "Events",         NodeIcon::Device, parent_idx);
    alloc_node(DeviceAttributeConfigTaskNode{device_name}, "Attribute config", NodeIcon::Device, parent_idx);
    alloc_node(DeviceLoggingTaskNode{device_name},         "Logging",        NodeIcon::Device, parent_idx);
    // Access parent by index after all emplace_backs (references may have been invalidated).
    nodes_[static_cast<size_t>(parent_idx)].children_loaded = true;
    nodes_[static_cast<size_t>(parent_idx)].is_loading = false;
}

void TreeModel::set_filter(std::string_view filter) { filter_ = filter; }

bool TreeModel::is_selected(int idx) const {
    return std::find(selected_.begin(), selected_.end(), idx) != selected_.end();
}

void TreeModel::set_selected(int idx) {
    selected_.clear();
    selected_.push_back(idx);
    focused_ = idx;
}

void TreeModel::toggle_selected(int idx) {
    auto it = std::find(selected_.begin(), selected_.end(), idx);
    if (it != selected_.end()) {
        selected_.erase(it);
        if (focused_ == idx) focused_.reset();
    } else {
        selected_.push_back(idx);
        focused_ = idx;
    }
}

void TreeModel::clear_selection() {
    selected_.clear();
    focused_.reset();
}

static void collect_visible(const std::vector<TreeNode>& nodes, int idx, std::vector<int>& out) {
    if (idx < 0 || idx >= static_cast<int>(nodes.size())) return;
    out.push_back(idx);
    const TreeNode& node = nodes[static_cast<size_t>(idx)];
    if (!node.children.empty() || node.children_loaded) {
        for (int child : node.children) collect_visible(nodes, child, out);
    }
}

void TreeModel::move_focus(int delta) {
    std::vector<int> visible;
    visible.reserve(nodes_.size());
    for (int child : nodes_[0].children) collect_visible(nodes_, child, visible);
    if (visible.empty()) return;

    int cur_pos = 0;
    if (focused_) {
        auto it = std::find(visible.begin(), visible.end(), *focused_);
        if (it != visible.end()) cur_pos = static_cast<int>(it - visible.begin());
    }
    int new_pos = std::clamp(cur_pos + delta, 0, static_cast<int>(visible.size()) - 1);
    set_selected(visible[static_cast<size_t>(new_pos)]);
}

std::string TreeModel::display_path(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(nodes_.size())) return {};
    std::string path;
    int cur = idx;
    while (cur >= 0) {
        const std::string& name = nodes_[static_cast<size_t>(cur)].display_name;
        if (!name.empty()) path = path.empty() ? name : name + " > " + path;
        cur = nodes_[static_cast<size_t>(cur)].parent;
    }
    return path;
}

std::string TreeModel::stable_node_path_id(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(nodes_.size())) return {};
    const TreeNode& node = nodes_[static_cast<size_t>(idx)];
    return std::visit(
        [&](const auto& n) -> std::string {
            using T = std::decay_t<decltype(n)>;
            if constexpr (std::is_same_v<T, ServerRootNode>) return "server_root";
            else if constexpr (std::is_same_v<T, CollectionRootNode>) return "collection_root";
            else if constexpr (std::is_same_v<T, DeviceRootNode>) return "device_root";
            else if constexpr (std::is_same_v<T, ClassRootNode>) return "class_root";
            else if constexpr (std::is_same_v<T, AliasRootNode>) return "alias_root";
            else if constexpr (std::is_same_v<T, AttributeAliasRootNode>) return "attribute_alias_root";
            else if constexpr (std::is_same_v<T, FreePropertyRootNode>) return "free_property_root";
            else if constexpr (std::is_same_v<T, ServerNameNode>) return "server:" + n.server_name;
            else if constexpr (std::is_same_v<T, InstanceNode>) return "instance:" + n.full_name();
            else if constexpr (std::is_same_v<T, ClassInServerNode>) return "server_class:" + n.server_instance + "/" + n.class_name;
            else if constexpr (std::is_same_v<T, DeviceInServerNode>) return "server_device:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceDomainNode>) return "domain:" + n.domain_name;
            else if constexpr (std::is_same_v<T, DeviceFamilyNode>) return "family:" + n.domain_name + "/" + n.family_name;
            else if constexpr (std::is_same_v<T, DeviceMemberNode>) return "member:" + n.full_name();
            else if constexpr (std::is_same_v<T, ClassNameNode>) return "class:" + n.class_name;
            else if constexpr (std::is_same_v<T, DeviceInClassNode>) return "class_device:" + n.class_name + "/" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceAliasNode>) return "alias:" + n.alias;
            else if constexpr (std::is_same_v<T, AttributeAliasNode>) return "att_alias:" + n.alias;
            else if constexpr (std::is_same_v<T, FreePropertyObjectNode>) return "object:" + n.object_name;
            else if constexpr (std::is_same_v<T, FreePropertyNameNode>) return "property:" + n.object_name + "/" + n.property_name;
            else if constexpr (std::is_same_v<T, DevicePropertiesTaskNode>)      return "device_props:" + n.device_name;
            else if constexpr (std::is_same_v<T, DevicePollingTaskNode>)         return "device_polling:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceEventsTaskNode>)          return "device_events:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceAttributeConfigTaskNode>) return "device_attconf:" + n.device_name;
            else if constexpr (std::is_same_v<T, DeviceLoggingTaskNode>)         return "device_logging:" + n.device_name;
            else if constexpr (std::is_same_v<T, ClassPropertiesTaskNode>)       return "class_props:" + n.class_name;
            else if constexpr (std::is_same_v<T, ClassAttributeConfigTaskNode>)  return "class_attconf:" + n.class_name;
            else if constexpr (std::is_same_v<T, ErrorNode>) return "error:" + n.message;
            else return display_path(idx);
        },
        node.data);
}

std::optional<int> TreeModel::find_by_stable_path_id(std::string_view stable_path_id) const {
    for (int idx = 0; idx < static_cast<int>(nodes_.size()); ++idx) {
        if (stable_node_path_id(idx) == stable_path_id) return idx;
    }
    return std::nullopt;
}

std::optional<int> TreeModel::find_by_display_path(std::string_view display_path) const {
    for (int idx = 0; idx < static_cast<int>(nodes_.size()); ++idx) {
        if (this->display_path(idx) == display_path) return idx;
    }
    return std::nullopt;
}

std::optional<int> TreeModel::find_owning_instance_for_device(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(nodes_.size())) return std::nullopt;
    const TreeNode& node = nodes_[static_cast<size_t>(idx)];
    if (!std::holds_alternative<DeviceInServerNode>(node.data)) return std::nullopt;
    const auto& dev = std::get<DeviceInServerNode>(node.data);

    for (int i = 0; i < static_cast<int>(nodes_.size()); ++i) {
        const TreeNode& candidate = nodes_[static_cast<size_t>(i)];
        if (!std::holds_alternative<InstanceNode>(candidate.data)) continue;
        const auto& inst = std::get<InstanceNode>(candidate.data);
        if (inst.full_name() == dev.server_instance) return i;
    }
    return std::nullopt;
}

std::optional<int> TreeModel::find_owning_server_for_device(int idx) const {
    auto owning_instance = find_owning_instance_for_device(idx);
    if (!owning_instance) return std::nullopt;
    const TreeNode& instance_node = nodes_[static_cast<size_t>(*owning_instance)];
    if (!std::holds_alternative<InstanceNode>(instance_node.data)) return std::nullopt;
    const auto& inst = std::get<InstanceNode>(instance_node.data);

    for (int i = 0; i < static_cast<int>(nodes_.size()); ++i) {
        const TreeNode& candidate = nodes_[static_cast<size_t>(i)];
        if (!std::holds_alternative<ServerNameNode>(candidate.data)) continue;
        const auto& server = std::get<ServerNameNode>(candidate.data);
        if (server.server_name == inst.server_name) return i;
    }
    return std::nullopt;
}

void TreeModel::enqueue_result(LoadResult r) {
    dispatcher_.post_to_main([this, r = std::move(r)]() mutable {
        if (r.generation != generation_) return;
        int pidx = r.parent_idx;
        if (pidx < 0 || pidx >= static_cast<int>(nodes_.size())) return;

        TreeNode& parent = nodes_[static_cast<size_t>(pidx)];
        parent.is_loading = false;
        parent.children_loaded = true;

        if (!r.error.empty()) {
            spdlog::warn("Tree load error for '{}': {}", parent.display_name, r.error);
            alloc_node(ErrorNode{ r.error }, "Error: " + r.error, NodeIcon::Error, pidx);
            return;
        }
        for (auto& child : r.new_nodes) {
            alloc_node(child.data, child.display_name, child.icon, pidx);
        }
    });
}

void TreeModel::async_load_list(int parent_idx, std::string cache_key, std::chrono::seconds ttl,
                                std::function<bool(std::vector<std::string>&, std::string&)> fetch,
                                std::function<TreeNode(const std::string&)> make_node) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    dispatcher_.submit([this, parent_idx, gen, bypass,
                        key = std::move(cache_key), ttl,
                        fetch = std::move(fetch),
                        make_node = std::move(make_node)]() mutable {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        std::vector<std::string> items;
        bool have_data = false;

        if (!bypass) {
            if (auto cached = cache_.get_list(key)) {
                items = std::move(*cached);
                have_data = true;
            }
        }
        if (!have_data) {
            std::string err;
            if (!fetch(items, err)) {
                lr.error = std::move(err);
                enqueue_result(std::move(lr));
                return;
            }
            cache_.put_list(key, items, ttl);
        }

        std::sort(items.begin(), items.end());
        for (const auto& item : items)
            lr.new_nodes.push_back(make_node(item));
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_root() {
    switch (tab_) {
    case Tab::Collection:
    case Tab::Server:
        async_load_servers(0);
        break;
    case Tab::Device:
        async_load_domains(0);
        break;
    case Tab::Class:
        async_load_class_names(0);
        break;
    case Tab::Alias:
        async_load_device_aliases(0);
        break;
    case Tab::AttAlias:
        async_load_attribute_aliases(0);
        break;
    case Tab::Property:
        async_load_free_property_objects(0);
        break;
    case Tab::Count:
        break;
    }
}

void TreeModel::async_load_servers(int parent_idx) {
    async_load_list(parent_idx, "server_names", std::chrono::seconds(30),
        [this](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_server_name_list();
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [](const std::string& s) -> TreeNode {
            return { .data = ServerNameNode{s}, .display_name = s, .icon = NodeIcon::Server };
        });
}

void TreeModel::async_load_instances(int parent_idx, std::string server_name) {
    async_load_list(parent_idx, "instances:" + server_name, std::chrono::seconds(30),
        [this, server_name](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_instance_name_list(server_name);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [server_name](const std::string& inst) -> TreeNode {
            return { .data = InstanceNode{server_name, inst}, .display_name = inst, .icon = NodeIcon::Instance };
        });
}

void TreeModel::async_load_classes(int parent_idx, std::string server_instance) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    dispatcher_.submit(
        [this, parent_idx, server_instance = std::move(server_instance), gen, bypass]() {
            LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
            const std::string key = "device_class_list:" + server_instance;
            std::vector<std::string> raw;
            bool have_data = false;

            if (!bypass) {
                if (auto cached = cache_.get_list(key)) { raw = *cached; have_data = true; }
            }
            if (!have_data) {
                auto result = client_.get_device_class_list(server_instance);
                if (std::holds_alternative<DbError>(result)) {
                    lr.error = std::get<DbError>(result).message;
                    enqueue_result(std::move(lr));
                    return;
                }
                raw = std::get<std::vector<std::string>>(result);
                cache_.put_list(key, raw, std::chrono::seconds(30));
            }

            auto classes = classes_from_device_class_list(raw);
            std::sort(classes.begin(), classes.end());
            for (const auto& cls : classes)
                lr.new_nodes.push_back({ .data = ClassInServerNode{server_instance, cls},
                                         .display_name = cls, .icon = NodeIcon::Class });
            enqueue_result(std::move(lr));
        });
}

void TreeModel::async_load_devices_in_server_class(int parent_idx, std::string server_instance,
                                                    std::string class_name) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    dispatcher_.submit([this, parent_idx, server_instance = std::move(server_instance),
                        class_name = std::move(class_name), gen, bypass]() {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        const std::string key = "device_class_list:" + server_instance;
        std::vector<std::string> raw;
        bool have_data = false;

        if (!bypass) {
            if (auto cached = cache_.get_list(key)) { raw = *cached; have_data = true; }
        }
        if (!have_data) {
            auto result = client_.get_device_class_list(server_instance);
            if (std::holds_alternative<DbError>(result)) {
                lr.error = std::get<DbError>(result).message;
                enqueue_result(std::move(lr));
                return;
            }
            raw = std::get<std::vector<std::string>>(result);
            cache_.put_list(key, raw, std::chrono::seconds(30));
        }

        auto devices = devices_for_class(raw, class_name);
        std::sort(devices.begin(), devices.end());
        for (const auto& device : devices)
            lr.new_nodes.push_back({ .data = DeviceInServerNode{device, server_instance, class_name},
                                     .display_name = device, .icon = NodeIcon::Device });
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_domains(int parent_idx) {
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    async_load_list(parent_idx, "device_domains:" + wildcard, std::chrono::seconds(30),
        [this, wildcard](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_device_domain(wildcard);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [](const std::string& domain) -> TreeNode {
            return { .data = DeviceDomainNode{domain}, .display_name = domain, .icon = NodeIcon::Server };
        });
}

void TreeModel::async_load_families(int parent_idx, std::string domain_name) {
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    async_load_list(parent_idx, "device_families:" + domain_name + ":" + wildcard, std::chrono::seconds(30),
        [this, domain_name, wildcard](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_device_family(domain_name, wildcard);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [domain_name](const std::string& family) -> TreeNode {
            return { .data = DeviceFamilyNode{domain_name, family}, .display_name = family, .icon = NodeIcon::Instance };
        });
}

void TreeModel::async_load_members(int parent_idx, std::string domain_name, std::string family_name) {
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    async_load_list(parent_idx,
        "device_members:" + domain_name + "/" + family_name + ":" + wildcard,
        std::chrono::seconds(30),
        [this, domain_name, family_name, wildcard](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_device_member(domain_name, family_name, wildcard);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [domain_name, family_name](const std::string& member) -> TreeNode {
            return { .data = DeviceMemberNode{domain_name, family_name, member},
                     .display_name = member, .icon = NodeIcon::Device };
        });
}

void TreeModel::async_load_class_names(int parent_idx) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    dispatcher_.submit([this, parent_idx, gen, bypass]() {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        const std::string key = "all_classes";
        std::vector<std::string> classes;
        bool have_data = false;

        if (!bypass) {
            if (auto cached = cache_.get_list(key)) { classes = *cached; have_data = true; }
        }
        if (!have_data) {
            std::unordered_map<std::string, bool> class_set;
            auto server_result = client_.get_server_name_list();
            if (std::holds_alternative<DbError>(server_result)) {
                lr.error = std::get<DbError>(server_result).message;
                enqueue_result(std::move(lr));
                return;
            }
            for (const auto& server : std::get<std::vector<std::string>>(server_result)) {
                auto instances_result = client_.get_instance_name_list(server);
                if (std::holds_alternative<DbError>(instances_result)) continue;
                for (const auto& instance : std::get<std::vector<std::string>>(instances_result)) {
                    auto raw_result = client_.get_device_class_list(server + "/" + instance);
                    if (std::holds_alternative<DbError>(raw_result)) continue;
                    for (const auto& cls : classes_from_device_class_list(
                             std::get<std::vector<std::string>>(raw_result)))
                        class_set[cls] = true;
                }
            }
            classes.reserve(class_set.size());
            for (const auto& [cls, _] : class_set) { (void)_; classes.push_back(cls); }
            cache_.put_list(key, classes, std::chrono::seconds(30));
        }

        std::sort(classes.begin(), classes.end());
        for (const auto& cls : classes)
            lr.new_nodes.push_back({ .data = ClassNameNode{cls}, .display_name = cls, .icon = NodeIcon::Class });
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_devices_for_class(int parent_idx, std::string class_name) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    dispatcher_.submit([this, parent_idx, class_name = std::move(class_name), gen, bypass]() {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        const std::string key = "class_devices:" + class_name;
        std::vector<std::string> devices;
        bool have_data = false;

        if (!bypass) {
            if (auto cached = cache_.get_list(key)) { devices = *cached; have_data = true; }
        }
        if (!have_data) {
            std::unordered_map<std::string, bool> device_set;
            auto server_result = client_.get_server_name_list();
            if (std::holds_alternative<DbError>(server_result)) {
                lr.error = std::get<DbError>(server_result).message;
                enqueue_result(std::move(lr));
                return;
            }
            for (const auto& server : std::get<std::vector<std::string>>(server_result)) {
                auto instances_result = client_.get_instance_name_list(server);
                if (std::holds_alternative<DbError>(instances_result)) continue;
                for (const auto& instance : std::get<std::vector<std::string>>(instances_result)) {
                    auto raw_result = client_.get_device_class_list(server + "/" + instance);
                    if (std::holds_alternative<DbError>(raw_result)) continue;
                    for (const auto& device : devices_for_class(
                             std::get<std::vector<std::string>>(raw_result), class_name))
                        device_set[device] = true;
                }
            }
            devices.reserve(device_set.size());
            for (const auto& [device, _] : device_set) { (void)_; devices.push_back(device); }
            cache_.put_list(key, devices, std::chrono::seconds(30));
        }

        std::sort(devices.begin(), devices.end());
        for (const auto& device : devices)
            lr.new_nodes.push_back({ .data = DeviceInClassNode{class_name, device},
                                     .display_name = device, .icon = NodeIcon::Device });
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_device_aliases(int parent_idx) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    dispatcher_.submit([this, parent_idx, gen, bypass, wildcard]() {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        const std::string key = "device_aliases:" + wildcard;

        auto build_nodes = [&](const std::vector<std::string>& aliases) {
            for (const auto& alias : aliases) {
                auto target = client_.get_device_from_alias(alias);
                const std::string resolved = std::holds_alternative<DbError>(target)
                    ? "(unresolved)" : std::get<std::string>(target);
                lr.new_nodes.push_back({ .data = DeviceAliasNode{alias, resolved},
                                         .display_name = alias + " -> " + resolved,
                                         .icon = NodeIcon::Device });
            }
        };

        std::vector<std::string> aliases;
        bool have_data = false;
        if (!bypass) {
            if (auto cached = cache_.get_list(key)) { aliases = std::move(*cached); have_data = true; }
        }
        if (!have_data) {
            auto result = client_.get_device_alias_list(wildcard);
            if (std::holds_alternative<DbError>(result)) {
                lr.error = std::get<DbError>(result).message;
                enqueue_result(std::move(lr));
                return;
            }
            aliases = std::move(std::get<std::vector<std::string>>(result));
            cache_.put_list(key, aliases, std::chrono::seconds(30));
        }
        std::sort(aliases.begin(), aliases.end());
        build_nodes(aliases);
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_attribute_aliases(int parent_idx) {
    const auto gen = generation_;
    const bool bypass = bypass_cache_;
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    dispatcher_.submit([this, parent_idx, gen, bypass, wildcard]() {
        LoadResult lr{ .parent_idx = parent_idx, .generation = gen };
        const std::string key = "attribute_aliases:" + wildcard;

        auto build_nodes = [&](const std::vector<std::string>& aliases) {
            for (const auto& alias : aliases) {
                auto target = client_.get_attribute_from_alias(alias);
                const std::string resolved = std::holds_alternative<DbError>(target)
                    ? "(unresolved)" : std::get<std::string>(target);
                lr.new_nodes.push_back({ .data = AttributeAliasNode{alias, resolved},
                                         .display_name = alias + " -> " + resolved,
                                         .icon = NodeIcon::Device });
            }
        };

        std::vector<std::string> aliases;
        bool have_data = false;
        if (!bypass) {
            if (auto cached = cache_.get_list(key)) { aliases = std::move(*cached); have_data = true; }
        }
        if (!have_data) {
            auto result = client_.get_attribute_alias_list(wildcard);
            if (std::holds_alternative<DbError>(result)) {
                lr.error = std::get<DbError>(result).message;
                enqueue_result(std::move(lr));
                return;
            }
            aliases = std::move(std::get<std::vector<std::string>>(result));
            cache_.put_list(key, aliases, std::chrono::seconds(30));
        }
        std::sort(aliases.begin(), aliases.end());
        build_nodes(aliases);
        enqueue_result(std::move(lr));
    });
}

void TreeModel::async_load_free_property_objects(int parent_idx) {
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    async_load_list(parent_idx, "free_property_objects:" + wildcard, std::chrono::seconds(30),
        [this, wildcard](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_object_list(wildcard);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [](const std::string& obj) -> TreeNode {
            return { .data = FreePropertyObjectNode{obj}, .display_name = obj, .icon = NodeIcon::Server };
        });
}

void TreeModel::async_load_free_property_names(int parent_idx, std::string object_name) {
    const std::string wildcard = filter_.empty() ? "*" : filter_;
    async_load_list(parent_idx,
        "free_property_names:" + object_name + ":" + wildcard,
        std::chrono::seconds(30),
        [this, object_name, wildcard](std::vector<std::string>& out, std::string& err) {
            auto r = client_.get_object_property_list(object_name, wildcard);
            if (std::holds_alternative<DbError>(r)) { err = std::get<DbError>(r).message; return false; }
            out = std::move(std::get<std::vector<std::string>>(r));
            return true;
        },
        [object_name](const std::string& property) -> TreeNode {
            return { .data = FreePropertyNameNode{object_name, property},
                     .display_name = property, .icon = NodeIcon::Class };
        });
}

}  // namespace tango
