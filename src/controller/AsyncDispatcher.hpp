#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace tango {

class AsyncDispatcher {
public:
    explicit AsyncDispatcher(std::size_t worker_count = 4);
    ~AsyncDispatcher();

    AsyncDispatcher(const AsyncDispatcher&) = delete;
    AsyncDispatcher& operator=(const AsyncDispatcher&) = delete;

    void submit(std::function<void()> task);
    void post_to_main(std::function<void()> fn);
    void drain_main_queue();

private:
    void worker_loop();

    std::atomic<bool> stop_{ false };
    std::vector<std::thread> workers_;

    std::mutex tasks_mutex_;
    std::condition_variable tasks_cv_;
    std::queue<std::function<void()>> tasks_;

    std::mutex main_mutex_;
    std::queue<std::function<void()>> main_queue_;
};

}  // namespace tango
