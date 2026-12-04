#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>

#include "algorithms.hpp"

constexpr unsigned thread_count = 6;
constexpr unsigned repetitions = 10;

// Проверка процессора и поддержки AVX2 операционной системой.
bool has_avx2()
{
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2");
}

// перевод сумму в строку.
static std::string to_decimal(Sum value)
{
    std::string text;
    do
    {
        text.push_back(static_cast<char>('0' + value % 10));
        value /= 10;
    } while (value > 0);
    std::reverse(text.begin(), text.end());
    return text;
}

// Три реализации из задания 1, по 10 замеров каждой.
void run_task1(std::uint64_t n)
{
    const char* names[] = {"Single", "Threads", "Threads+SIMD"};
    for (unsigned method = 0; method < 3; ++method)
    {
        for (unsigned run = 1; run <= repetitions; ++run)
        {
            const auto start = std::chrono::steady_clock::now();
            Sum result;
            if (method == 0)
                result = sum_single(n);
            else if (method == 1)
                result = sum_threads(n, thread_count);
            else
                result = sum_threads_simd(n, thread_count);
            const auto finish = std::chrono::steady_clock::now();
            const double seconds = std::chrono::duration<double>(finish - start).count();
            std::cout << names[method] << ' ' << run << ": sum=" << to_decimal(result)
                      << ", time=" << seconds << " s" << std::endl;
        }
    }
}

// Данные готовим один раз, замеряем только умножение.
void run_task2(std::size_t size)
{
    Matrix a, b;
    generate_matrices(a, b, size); //заполнение матриц
    const Matrix bt = transpose(b, size); //транспонимарование b 
    MatrixResult single(size * size), multi(size * size); //выделние памяти для результата
    const char* names[] = {"Single", "Threads"};
    bool equal = true;

    for (unsigned method = 0; method < 2; ++method)
    {
        MatrixResult& result = method == 0 ? single : multi;
        for (unsigned run = 1; run <= repetitions; ++run)
        {
            const auto start = std::chrono::steady_clock::now();
            if (method == 0)
                matrix_single(a, bt, result, size);
            else
                matrix_threads(a, bt, result, size, thread_count);

            const auto finish = std::chrono::steady_clock::now();
            const double seconds = std::chrono::duration<double>(finish - start).count();
            // Контрольное число вместо вывода миллионов элементов.
            const auto checksum = std::accumulate(result.begin(), result.end(), std::int64_t{0});
            std::cout << names[method] << ' ' << run << ": checksum=" << checksum
                      << ", time=" << seconds << " s" << std::endl;
            //проверка
            if (method == 1 && result != single)
                equal = false; // Проверка всех элементов вне замера.
        }
    }
    std::cout << "Equal: " << (equal ? "yes" : "no") << std::endl;
}

// Выбираем задание
int main()
{
    int task;
    long long size;
    std::cout << "Task (1/2): ";
    if (!(std::cin >> task) || (task != 1 && task != 2))
        return 1;

    std::cout << (task == 1 ? "n: " : "Size: ");
    if (!(std::cin >> size) || size < 0 ||
        (task == 1 && size > 10000000000LL) ||
        (task == 2 && (size == 0 || size > 4096)))
    {
        std::cerr << "Invalid size\n";
        return 1;
    }

    std::cout << std::fixed << std::setprecision(6);
    if (task == 1)
    {
        if (!has_avx2())
        {
            std::cerr << "AVX2 unavailable\n";
            return 1;
        }
        run_task1(static_cast<std::uint64_t>(size));
    }
    else
        run_task2(static_cast<std::size_t>(size));
    return 0;
}
