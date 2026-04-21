#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

static constexpr double EPS_ABS = 1e-8;   // абсолютный порог
static constexpr double EPS_REL = 1e-10;  // относительный порог для pow

// ── Тест результатов sin ────────────────────────────────────────────────────
int test_sin(const std::string& filename) {
    std::ifstream ifs(filename);
    if (!ifs.is_open())
        throw std::runtime_error("Cannot open: " + filename);

    int ok = 0, fail = 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        double arg, result;
        if (!(std::istringstream(line) >> arg >> result)) continue;

        double expected = std::sin(arg);
        if (std::abs(result - expected) > EPS_ABS) {
            std::cerr << std::fixed << std::setprecision(15)
                      << "  FAIL sin(" << arg << "): expected=" << expected
                      << " got=" << result << "\n";
            ++fail;
        } else {
            ++ok;
        }
    }
    std::cout << "SIN:  " << ok << " passed, " << fail << " failed\n";
    return fail;
}

// ── Тест результатов sqrt ───────────────────────────────────────────────────
int test_sqrt(const std::string& filename) {
    std::ifstream ifs(filename);
    if (!ifs.is_open())
        throw std::runtime_error("Cannot open: " + filename);

    int ok = 0, fail = 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        double arg, result;
        if (!(std::istringstream(line) >> arg >> result)) continue;

        double expected = std::sqrt(arg);
        if (std::abs(result - expected) > EPS_ABS) {
            std::cerr << std::fixed << std::setprecision(15)
                      << "  FAIL sqrt(" << arg << "): expected=" << expected
                      << " got=" << result << "\n";
            ++fail;
        } else {
            ++ok;
        }
    }
    std::cout << "SQRT: " << ok << " passed, " << fail << " failed\n";
    return fail;
}

// ── Тест результатов pow ────────────────────────────────────────────────────
int test_pow(const std::string& filename) {
    std::ifstream ifs(filename);
    if (!ifs.is_open())
        throw std::runtime_error("Cannot open: " + filename);

    int ok = 0, fail = 0;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        double base, exponent, result;
        if (!(std::istringstream(line) >> base >> exponent >> result)) continue;

        double expected = std::pow(base, exponent);
        // для pow используем относительный + абсолютный порог
        double tol = EPS_REL * std::abs(expected) + EPS_ABS;
        if (std::abs(result - expected) > tol) {
            std::cerr << std::fixed << std::setprecision(15)
                      << "  FAIL pow(" << base << "," << exponent
                      << "): expected=" << expected << " got=" << result << "\n";
            ++fail;
        } else {
            ++ok;
        }
    }
    std::cout << "POW:  " << ok << " passed, " << fail << " failed\n";
    return fail;
}

// ── Точка входа: ./test_results [prefix] ───────────────────────────────────
int main(int argc, char** argv) {
    std::string prefix = (argc > 1) ? argv[1] : "";
    std::cout << "=== Verifying results";
    if (!prefix.empty()) std::cout << " (prefix=\"" << prefix << "\")";
    std::cout << " ===\n";

    int total_fails = 0;
    try {
        total_fails += test_sin (prefix + "results_sin.txt");
        total_fails += test_sqrt(prefix + "results_sqrt.txt");
        total_fails += test_pow (prefix + "results_pow.txt");
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    std::cout << "\n";
    if (total_fails == 0)
        std::cout << "All tests PASSED.\n";
    else
        std::cout << total_fails << " test(s) FAILED.\n";

    return (total_fails == 0) ? 0 : 1;
}
