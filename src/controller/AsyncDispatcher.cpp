#include "AsyncDispatcher.hpp"

namespace tango {

AsyncDispatcher::AsyncDispatcher(std::size_t worker_count) {
    if (worker_count == 0) worker_count = 1;
    workers_.reserve(worker_count);
    for (std::size_t i = 0; i < worker_count; ++i) {
        workers_.emplace_back([this]() { worker_loop(); });
    }
}

AsyncDispatcher::~AsyncDispatcher() {
    stop_.store(true);
    tasks_cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) worker.join();
    }
}

void AsyncDispatcher::submit(std::function<void()> task) {
    {
        std::lock_guard lock(tasks_mutex_);
        tasks_.push(std::move(task));
    }
    tasks_cv_.notify_one();
}

void AsyncDispatcher::post_to_main(std::function<void()> fn) {
    std::lock_guard lock(main_mutex_);
    main_queue_.push(std::move(fn));
}

void AsyncDispatcher::drain_main_queue() {
    std::queue<std::function<void()>> local;
    {
        std::lock_guard lock(main_mutex_);
        std::swap(local, main_queue_);
    }
    while (!local.empty()) {
        auto fn = std::move(local.front());
        local.pop();
        fn();
    }
}

void AsyncDispatcher::worker_loop() {
    while (!stop_.load()) {
        std::function<void()> task;
        {
            std::unique_lock lock(tasks_mutex_);
            tasks_cv_.wait(lock, [this]() { return stop_.load() || !tasks_.empty(); });
            if (stop_.load() && tasks_.empty()) return;
            task = std::move(tasks_.front());
            tasks_.pop();
        }
        task();
    }
}

}  // namespace tango
