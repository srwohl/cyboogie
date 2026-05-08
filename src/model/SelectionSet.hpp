#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "NodeTypes.hpp"

namespace tango {

struct SelectedNode {
    int         tab{ 0 };
    std::string stable_path_id;
    std::string display_path;
    NodeData    data;
};

class SelectionSet {
public:
    void add(SelectedNode node) {
        if (!contains(node.stable_path_id))
            items_.push_back(std::move(node));
    }

    void remove(std::string_view stable_path_id) {
        items_.erase(
            std::remove_if(items_.begin(), items_.end(),
                           [&](const SelectedNode& n) { return n.stable_path_id == stable_path_id; }),
            items_.end());
    }

    void toggle(SelectedNode node) {
        if (contains(node.stable_path_id))
            remove(node.stable_path_id);
        else
            add(std::move(node));
    }

    void clear() { items_.clear(); }

    bool contains(std::string_view stable_path_id) const {
        return std::any_of(items_.begin(), items_.end(),
                           [&](const SelectedNode& n) { return n.stable_path_id == stable_path_id; });
    }

    bool empty() const { return items_.empty(); }
    int  count() const { return static_cast<int>(items_.size()); }

    const std::vector<SelectedNode>& items() const { return items_; }

    std::vector<SelectedNode> instances() const { return filter<InstanceNode>(); }

    std::vector<SelectedNode> devices() const {
        std::vector<SelectedNode> result;
        for (const auto& item : items_) {
            if (std::holds_alternative<DeviceInServerNode>(item.data)
                || std::holds_alternative<DeviceMemberNode>(item.data)
                || std::holds_alternative<DeviceInClassNode>(item.data))
                result.push_back(item);
        }
        return result;
    }

    std::vector<SelectedNode> classes() const {
        std::vector<SelectedNode> result;
        for (const auto& item : items_) {
            if (std::holds_alternative<ClassNameNode>(item.data)
                || std::holds_alternative<ClassInServerNode>(item.data))
                result.push_back(item);
        }
        return result;
    }

    std::vector<SelectedNode> free_properties() const { return filter<FreePropertyNameNode>(); }
    std::vector<SelectedNode> free_property_objects() const { return filter<FreePropertyObjectNode>(); }

private:
    template <typename T>
    std::vector<SelectedNode> filter() const {
        std::vector<SelectedNode> result;
        for (const auto& item : items_)
            if (std::holds_alternative<T>(item.data)) result.push_back(item);
        return result;
    }

    std::vector<SelectedNode> items_;
};

}  // namespace tango
