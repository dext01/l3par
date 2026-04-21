#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

// Thread Pool: несколько рабочих потоков обрабатывают очередь задач параллельно.
// Архитектура та же, что и Server<T>, только workers — вектор jthread.
// Подходит, когда задачи CPU-тяжёлые и их много.
template<typename T>
class ThreadPoolServer {
public:
    explicit ThreadPoolServer(size_t num_workers = std::thread::hardware_concurrency())
        : num_workers_(num_workers) {}

    ~ThreadPoolServer() {
        if (running_.load()) stop();
    }

    void start() {
        running_ = true;
        workers_.reserve(num_workers_);
        for (size_t i = 0; i < num_workers_; ++i)
            workers_.emplace_back([this](std::stop_token st) { run(st); });
    }

    void stop() {
        if (!running_.exchange(false)) return;
        for (auto& w : workers_) w.request_stop();
        cv_.notify_all();
    }

    size_t add_task(std::function<T()> func) {
        std::packaged_task<T()> pt(std::move(func));
        std::shared_future<T> sf = pt.get_future().share();
        const size_t id = next_id_++;

        {
            std::lock_guard<std::mutex> lk(results_mutex_);
            results_.emplace(id, sf);
        }
        {
            std::lock_guard<std::mutex> lk(queue_mutex_);
            queue_.emplace(id, std::move(pt));
        }
        cv_.notify_one();
        return id;
    }

    T request_result(size_t id) {
        std::shared_future<T> sf;
        {
            std::lock_guard<std::mutex> lk(results_mutex_);
            auto it = results_.find(id);
            if (it == results_.end())
                throw std::runtime_error("Unknown task id: " + std::to_string(id));
            sf = it->second;
        }
        T val = sf.get();
        {
            std::lock_guard<std::mutex> lk(results_mutex_);
            results_.erase(id);
        }
        return val;
    }

private:
    void run(std::stop_token st) {
        for (;;) {
            std::unique_lock<std::mutex> lk(queue_mutex_);
            cv_.wait(lk, [&] { return !queue_.empty() || st.stop_requested(); });
            if (queue_.empty()) break;

            auto entry = std::move(queue_.front());
            queue_.pop();
            lk.unlock();

            entry.second();
        }
    }

    size_t num_workers_;
    std::vector<std::jthread> workers_;

    std::queue<std::pair<size_t, std::packaged_task<T()>>> queue_;
    std::mutex queue_mutex_;
    std::condition_variable cv_;

    std::unordered_map<size_t, std::shared_future<T>> results_;
    std::mutex results_mutex_;

    std::atomic<size_t> next_id_{0};
    std::atomic<bool> running_{false};
};
