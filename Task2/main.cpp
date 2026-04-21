#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "server.hpp"
#include "thread_pool_server.hpp"

// Количество задач на каждого клиента (5 < N < 10000)
static constexpr int N_TASKS = 1000;

// ── Клиент 1: вычисление sin(x), x ∈ [0, 2π] ──────────────────────────────
template<typename ServerT>
void client_sin(ServerT& srv, const std::string& filename) {
    std::mt19937_64 rng(42);
    std::uniform_real_distribution<double> dist(0.0, 2.0 * std::numbers::pi);

    std::vector<std::pair<double, size_t>> submitted;
    submitted.reserve(N_TASKS);

    for (int i = 0; i < N_TASKS; ++i) {
        double arg = dist(rng);
        size_t id  = srv.add_task([arg]() -> double { return std::sin(arg); });
        submitted.emplace_back(arg, id);
    }

    std::ofstream ofs(filename);
    ofs << "# Task: SIN\n# Format: arg result\n";
    ofs << std::fixed << std::setprecision(15);
    for (auto& [arg, id] : submitted)
        ofs << arg << " " << srv.request_result(id) << "\n";

    std::cout << "[SIN]  " << N_TASKS << " tasks -> " << filename << "\n";
}

// ── Клиент 2: вычисление sqrt(x), x ∈ [0, 10000] ──────────────────────────
template<typename ServerT>
void client_sqrt(ServerT& srv, const std::string& filename) {
    std::mt19937_64 rng(123);
    std::uniform_real_distribution<double> dist(0.0, 10000.0);

    std::vector<std::pair<double, size_t>> submitted;
    submitted.reserve(N_TASKS);

    for (int i = 0; i < N_TASKS; ++i) {
        double arg = dist(rng);
        size_t id  = srv.add_task([arg]() -> double { return std::sqrt(arg); });
        submitted.emplace_back(arg, id);
    }

    std::ofstream ofs(filename);
    ofs << "# Task: SQRT\n# Format: arg result\n";
    ofs << std::fixed << std::setprecision(15);
    for (auto& [arg, id] : submitted)
        ofs << arg << " " << srv.request_result(id) << "\n";

    std::cout << "[SQRT] " << N_TASKS << " tasks -> " << filename << "\n";
}

// ── Клиент 3: вычисление pow(base, exp) ────────────────────────────────────
template<typename ServerT>
void client_pow(ServerT& srv, const std::string& filename) {
    std::mt19937_64 rng(456);
    std::uniform_real_distribution<double> base_dist(0.1, 10.0);
    std::uniform_real_distribution<double> exp_dist(0.1, 5.0);

    std::vector<std::tuple<double, double, size_t>> submitted;
    submitted.reserve(N_TASKS);

    for (int i = 0; i < N_TASKS; ++i) {
        double base     = base_dist(rng);
        double exponent = exp_dist(rng);
        size_t id = srv.add_task([base, exponent]() -> double {
            return std::pow(base, exponent);
        });
        submitted.emplace_back(base, exponent, id);
    }

    std::ofstream ofs(filename);
    ofs << "# Task: POW\n# Format: base exponent result\n";
    ofs << std::fixed << std::setprecision(15);
    for (auto& [base, exponent, id] : submitted)
        ofs << base << " " << exponent << " " << srv.request_result(id) << "\n";

    std::cout << "[POW]  " << N_TASKS << " tasks -> " << filename << "\n";
}

// ── Запуск трёх клиентов с замером времени ─────────────────────────────────
template<typename ServerT>
void run_demo(ServerT& server, const std::string& prefix) {
    server.start();

    auto t0 = std::chrono::steady_clock::now();

    std::thread t1([&]() { client_sin (server, prefix + "results_sin.txt");  });
    std::thread t2([&]() { client_sqrt(server, prefix + "results_sqrt.txt"); });
    std::thread t3([&]() { client_pow (server, prefix + "results_pow.txt");  });
    t1.join(); t2.join(); t3.join();

    auto t1_end = std::chrono::steady_clock::now();
    server.stop();

    double ms = std::chrono::duration<double, std::milli>(t1_end - t0).count();
    std::cout << "Total wall time: " << ms << " ms\n\n";
}

int main() {
    std::cout << "=== Single-thread Server ===\n";
    {
        Server<double> srv;
        run_demo(srv, "");
    }

    std::cout << "=== Thread Pool Server (4 workers) ===\n";
    {
        ThreadPoolServer<double> pool(4);
        run_demo(pool, "pool_");
    }

    return 0;
}
