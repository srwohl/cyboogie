#include "DbCache.hpp"

#include <string_view>

namespace tango {

std::optional<std::vector<std::string>> DbCache::get_list(const std::string& key) const {
    std::lock_guard lock(mutex_);
    auto it = map_.find(key);
    if (it == map_.end()) return std::nullopt;
    if (Clock::now() >= it->second.expires_at) return std::nullopt;
    return it->second.values;
}

void DbCache::put_list(const std::string& key, std::vector<std::string> values,
                       std::chrono::seconds ttl) {
    std::lock_guard lock(mutex_);
    map_[key] = Entry{ std::move(values), Clock::now() + ttl };
}

void DbCache::invalidate_prefix(const std::string& prefix) {
    std::lock_guard lock(mutex_);
    for (auto it = map_.begin(); it != map_.end();) {
        if (std::string_view(it->first).starts_with(prefix)) {
            it = map_.erase(it);
        } else {
            ++it;
        }
    }
}

void DbCache::invalidate_key(const std::string& key) {
    std::lock_guard lock(mutex_);
    map_.erase(key);
}

void DbCache::invalidate_all() {
    std::lock_guard lock(mutex_);
    map_.clear();
}

}  // namespace tango
