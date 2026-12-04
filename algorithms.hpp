#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

// Для суммы до 10 млрд нужен запас: 64 бит не хватает.
using Sum = unsigned __int128;

// Сумма от 1 до n в одном потоке.
Sum sum_single(std::uint64_t n);

// Общий цикл суммирования, включая first и last.
Sum sum_range(std::uint64_t first, std::uint64_t last);

// Сумма от 1 до n с разбиением на thread_count потоков.
Sum sum_threads(std::uint64_t n, unsigned thread_count);

// Те же диапазоны, но сложение по 4 числа через AVX2. n не больше 10 млрд.
Sum sum_range_simd(std::uint64_t first, std::uint64_t last);
Sum sum_threads_simd(std::uint64_t n, unsigned thread_count);

using Matrix = std::vector<std::int8_t>;
using MatrixResult = std::vector<std::int32_t>;

// Матрицы хранятся построчно, элемент (i, j) находится по индексу i * size + j.
void generate_matrices(Matrix& a, Matrix& b, std::size_t size);
Matrix transpose(const Matrix& b, std::size_t size);

// bt — заранее транспонированная B. Память под c выделяется до замера.
void matrix_single(const Matrix& a, const Matrix& bt, MatrixResult& c,
                   std::size_t size);
void matrix_threads(const Matrix& a, const Matrix& bt, MatrixResult& c,
                    std::size_t size, unsigned thread_count);

// Функция рабочего потока, результат возвращается через ссылку.
void sum_worker(
    std::uint64_t first,
    std::uint64_t last,
    Sum& result
);

