#pragma once
#include <charconv>
#include <chrono>
#include <stdexcept>
#include <cstdint>
#include <vector>
#include <random>
#include <utility>
#include <string_view>

inline int size_arg(int argc, char** argv) {
    if (argc == 1) return 4096;
    if (argc != 2) throw std::invalid_argument("usage: executable [matrix_side]");
    std::string_view s(argv[1]);
    int n = 0;
    auto r = std::from_chars(s.data(), s.data() + s.size(), n);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || n < 1 || n > 4096)
        throw std::invalid_argument("matrix_side must be in [1,4096]");
    return n;
}
using Cell = std::int8_t;
using Result = std::int32_t;
inline std::pair<std::vector<Cell>,std::vector<Cell>> inputs(int n) {
    // Столбцы B храним как строки для последовательного чтения.
    std::vector<Cell> a(n*n), bt(n*n);
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> value(-128,127);
    for (int i=0;i<n;++i) for (int j=0;j<n;++j) {
        a[i*n+j]=static_cast<Cell>(value(generator));
        bt[j*n+i]=static_cast<Cell>(value(generator));
    }
    return {std::move(a),std::move(bt)};
}
inline void multiply_rows(const Cell* a, const Cell* b, Result* c, int rows, int n) {
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < n; ++j) {
            int sum = 0;
            for (int k = 0; k < n; ++k)
                sum += a[i*n+k] * b[j*n+k];
            c[i*n+j] = sum;
        }
}
using Clock = std::chrono::steady_clock;
inline double ms(Clock::time_point begin, Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - begin).count();
}
