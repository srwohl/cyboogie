#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "NodeTraits.hpp"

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

    std::vector<SelectedNode> instances() const { return filter_group(SelectionGroup::Instance); }

    std::vector<SelectedNode> devices() const {
        return filter_group(SelectionGroup::Device);
    }

    std::vector<SelectedNode> classes() const {
        return filter_group(SelectionGroup::Class);
    }

    std::vector<SelectedNode> free_properties() const {
        return filter_group(SelectionGroup::FreeProperty);
    }

    std::vector<SelectedNode> free_property_objects() const {
        return filter_group(SelectionGroup::FreePropertyObject);
    }

private:
    std::vector<SelectedNode> filter_group(SelectionGroup group) const {
        std::vector<SelectedNode> result;
        for (const auto& item : items_) {
            const auto item_group = selection_group_for(item.data);
            if (item_group && *item_group == group) result.push_back(item);
        }
        return result;
    }

    std::vector<SelectedNode> items_;
};

}  // namespace tango
