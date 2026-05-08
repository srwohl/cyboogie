#pragma once

#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace tango {

class DbCache {
public:
    using Clock = std::chrono::steady_clock;

    std::optional<std::vector<std::string>> get_list(const std::string& key) const;
    void put_list(const std::string& key, std::vector<std::string> values,
                  std::chrono::seconds ttl);
    void invalidate_prefix(const std::string& prefix);
    void invalidate_key(const std::string& key);
    void invalidate_all();

private:
    struct Entry {
        std::vector<std::string> values;
        Clock::time_point expires_at;
    };

    mutable std::mutex mutex_;
    std::unordered_map<std::string, Entry> map_;
};

}  // namespace tango
