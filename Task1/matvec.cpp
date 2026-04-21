#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::high_resolution_clock;

// Читаем MemAvailable из /proc/meminfo (Linux), возвращаем в ГБ
long long available_memory_gb() {
    std::ifstream f("/proc/meminfo");
    std::string key;
    long long val;
    while (f >> key >> val) {
        if (key == "MemAvailable:") return val / (1024 * 1024);
    }
    return 999;  // если не удалось прочитать — считаем памяти достаточно
}

// Параллельная инициализация A (M×N) и y.
// Каждый поток пишет свои строки → Linux first-touch NUMA policy.
void init_parallel(std::vector<double>& A, std::vector<double>& x,
                   std::vector<double>& y, int M, int N, int num_threads) {
    std::vector<std::thread> threads;
    threads.reserve(num_threads);

    for (int t = 0; t < num_threads; ++t) {
        int r0 = static_cast<long long>(t)     * M / num_threads;
        int r1 = static_cast<long long>(t + 1) * M / num_threads;
        threads.emplace_back([&A, &y, r0, r1, N, t]() {
            std::mt19937_64 rng(static_cast<uint64_t>(t) + 1);
            std::uniform_real_distribution<double> dist(-1.0, 1.0);
            for (int i = r0; i < r1; ++i) {
                double* row = A.data() + static_cast<long long>(i) * N;
                for (int j = 0; j < N; ++j) row[j] = dist(rng);
                y[i] = 0.0;
            }
        });
    }
    // x маленький (≤ 320 КБ) — инициализируем в главном потоке
    std::mt19937_64 rng_x(9999);
    std::uniform_real_distribution<double> dist(-1.0, 1.0);
    for (int j = 0; j < N; ++j) x[j] = dist(rng_x);

    for (auto& th : threads) th.join();
}

// Параллельное умножение A (M×N) * x → y. Возвращает время (с).
double matvec(const std::vector<double>& A, const std::vector<double>& x,
              std::vector<double>& y, int M, int N, int num_threads) {
    std::vector<std::thread> threads;
    threads.reserve(num_threads);

    auto t0 = Clock::now();
    for (int t = 0; t < num_threads; ++t) {
        int r0 = static_cast<long long>(t)     * M / num_threads;
        int r1 = static_cast<long long>(t + 1) * M / num_threads;
        threads.emplace_back([&A, &x, &y, r0, r1, N]() {
            for (int i = r0; i < r1; ++i) {
                const double* row = A.data() + static_cast<long long>(i) * N;
                double sum = 0.0;
                for (int j = 0; j < N; ++j) sum += row[j] * x[j];
                y[i] = sum;
            }
        });
    }
    for (auto& th : threads) th.join();
    return std::chrono::duration<double>(Clock::now() - t0).count();
}

// Проверка корректности на маленькой матрице
bool verify() {
    const int M = 512, N = 512;
    std::vector<double> A(M * N), x(N), y1(M), yp(M);
    init_parallel(A, x, y1, M, N, 1);
    yp = y1;
    matvec(A, x, y1, M, N, 1);
    matvec(A, x, yp, M, N, 4);
    for (int i = 0; i < M; ++i)
        if (std::abs(y1[i] - yp[i]) > 1e-9 * std::abs(y1[i]) + 1e-9)
            return false;
    return true;
}

void run_benchmark(int M, int N, std::ofstream& csv) {
    const std::vector<int> Ps = {1, 2, 4, 7, 8, 16, 20, 40};
    constexpr int WARMUP  = 3;
    constexpr int REPEATS = 100;

    double size_gib = static_cast<double>(M) * N * 8.0 / (1 << 30);
    long long need_gb = static_cast<long long>(std::ceil(size_gib)) + 2;

    std::cout << "\n=== Matrix " << M << "x" << N
              << "  (A ≈ " << std::fixed << std::setprecision(1)
              << size_gib << " GiB) ===\n";

    long long avail = available_memory_gb();
    if (avail < need_gb) {
        std::cout << "  Пропускаем: доступно " << avail << " ГБ, нужно ~"
                  << need_gb << " ГБ\n";
        return;
    }
    std::cout << "  Доступно памяти: " << avail << " ГБ — OK\n\n";

    std::cout << std::setw(8)  << "Threads"
              << std::setw(12) << "T_min (s)"
              << std::setw(12) << "T_avg (s)"
              << std::setw(8)  << "S_p"
              << "\n" << std::string(40, '-') << "\n";

    std::vector<double> A(static_cast<long long>(M) * N), x(N), y(M);
    double T1_min = 0.0, T1_avg = 0.0;

    for (int p : Ps) {
        init_parallel(A, x, y, M, N, p);
        for (int r = 0; r < WARMUP; ++r) matvec(A, x, y, M, N, p);

        double t_min = std::numeric_limits<double>::max();
        double t_sum = 0.0;
        for (int r = 0; r < REPEATS; ++r) {
            double t = matvec(A, x, y, M, N, p);
            t_sum += t;
            if (t < t_min) t_min = t;
        }
        double t_avg = t_sum / REPEATS;

        if (p == 1) { T1_min = t_min; T1_avg = t_avg; }
        double S_min = T1_min / t_min;
        double S_avg = T1_avg / t_avg;

        std::cout << std::setw(8)  << p
                  << std::setw(12) << std::fixed << std::setprecision(4) << t_min
                  << std::setw(12) << std::fixed << std::setprecision(4) << t_avg
                  << std::setw(8)  << std::fixed << std::setprecision(3) << S_min
                  << "\n" << std::flush;

        // Сохраняем сразу — данные не теряются при прерывании
        csv << M << "," << p << ","
            << std::fixed << std::setprecision(6) << t_min  << ","
            << std::fixed << std::setprecision(6) << t_avg  << ","
            << std::fixed << std::setprecision(4) << S_min  << ","
            << std::fixed << std::setprecision(4) << S_avg  << "\n";
        csv.flush();
    }
}

int main() {
    std::cout << "Matrix × Vector Multiplication Benchmark\n";
    std::cout << "Hardware threads: " << std::thread::hardware_concurrency() << "\n";

    std::cout << "\n[Correctness check 512x512] ";
    std::cout << (verify() ? "PASSED" : "FAILED") << "\n";

    // CSV: каждая строка сохраняется сразу после вычисления
    std::ofstream csv("results.csv");
    csv << "size,threads,t_min,t_avg,s_min,s_avg\n";

    run_benchmark(20000, 20000, csv);
    run_benchmark(40000, 40000, csv);

    std::cout << "\nРезультаты сохранены в results.csv\n";
    return 0;
}
