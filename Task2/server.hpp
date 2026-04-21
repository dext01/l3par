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

// Single-worker server.
// Task submission uses packaged_task<T()> + shared_future<T>:
//   - shared_future because multiple threads may call request_result for the same id
//   - packaged_task: server calls task(), which atomically sets the shared state
// Results stored in unordered_map (O(1) avg insert/find/erase vs O(log n) for map).
// Queue guarded by condition_variable to avoid busy-waiting.
template<typename T>
class Server {
public:
    Server() = default;

    ~Server() {
        if (running_.load()) stop();
    }

    void start() {
        running_ = true;
        worker_ = std::jthread([this](std::stop_token st) { run(st); });
    }

    void stop() {
        if (!running_.exchange(false)) return;
        worker_.request_stop();
        cv_.notify_all();
    }

    // Добавить задачу. Возвращает id, по которому можно запросить результат.
    size_t add_task(std::function<T()> func) {
        std::packaged_task<T()> pt(std::move(func));
        // shared_future позволяет вызывать get() несколько раз из разных потоков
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

    // Блокирующий вызов: ждёт, пока сервер не выполнит задачу с данным id.
    T request_result(size_t id) {
        std::shared_future<T> sf;
        {
            std::lock_guard<std::mutex> lk(results_mutex_);
            auto it = results_.find(id);
            if (it == results_.end())
                throw std::runtime_error("Unknown task id: " + std::to_string(id));
            sf = it->second;
        }
        // sf.get() блокирует без удержания мьютекса — сервер может работать свободно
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
            if (queue_.empty()) break;  // stop requested + пустая очередь = выход

            auto entry = std::move(queue_.front());
            queue_.pop();
            lk.unlock();

            entry.second();  // выполнить задачу → shared_future становится ready
        }
    }

    std::jthread worker_;

    std::queue<std::pair<size_t, std::packaged_task<T()>>> queue_;
    std::mutex queue_mutex_;
    std::condition_variable cv_;

    std::unordered_map<size_t, std::shared_future<T>> results_;
    std::mutex results_mutex_;

    std::atomic<size_t> next_id_{0};
    std::atomic<bool> running_{false};
};
