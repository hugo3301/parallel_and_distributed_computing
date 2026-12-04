#include "algorithms.hpp"

#include <functional>
#include <random>
#include <stdexcept>
#include <thread>

// Фиксированный seed
void generate_matrices(Matrix& a, Matrix& b, std::size_t size)
{
    //выделение памяти
    a.resize(size * size);
    b.resize(size * size);
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> value(-128, 127);
    //запролнение
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        a[i] = static_cast<std::int8_t>(value(generator));
        b[i] = static_cast<std::int8_t>(value(generator));
    }
}

// Столбцы B становятся строками, чтобы внутренний цикл читал память подряд.
Matrix transpose(const Matrix& b, std::size_t size)
{
    Matrix bt(b.size());
    for (std::size_t i = 0; i < size; ++i)
    {
        for (std::size_t j = 0; j < size; ++j)
        {   
            //меняет местами строку i и столбец j
            bt[j * size + i] = b[i * size + j];
        }
    }
    return bt;
}

// Считаем строки [first, last). Общий цикл умнрожения для одного и нескольких потоков.
static void matrix_rows(const Matrix& a, const Matrix& bt, MatrixResult& c,
                        std::size_t size, std::size_t first, std::size_t last)
{
    for (std::size_t i = first; i < last; ++i)
    {
        for (std::size_t j = 0; j < size; ++j)
        {
            // При size <= 4096 даже крайние значения int8_t помещаются в int32_t.
            std::int32_t sum = 0;
            for (std::size_t k = 0; k < size; ++k)
            {
                sum += static_cast<std::int32_t>(a[i * size + k]) *
                       static_cast<std::int32_t>(bt[j * size + k]);
            }
            c[i * size + j] = sum;
        }
    }
}

// Все строки считает основной поток.
void matrix_single(const Matrix& a, const Matrix& bt, MatrixResult& c,
                   std::size_t size)
{
    matrix_rows(a, bt, c, size, 0, size);
}

// Каждый поток записывает свои строки C, пересечений по записи нет.
void matrix_threads(const Matrix& a, const Matrix& bt, MatrixResult& c,
                    std::size_t size, unsigned thread_count)
{
    if (thread_count == 0)
    {
        throw std::invalid_argument("thread_count = 0");
    }
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    const std::size_t base = size / thread_count;
    const std::size_t remainder = size % thread_count;
    std::size_t first = 0;
    for (unsigned i = 0; i < thread_count; ++i)
    {
        const std::size_t count = base + (i < remainder ? 1 : 0);
        if (count == 0)
        {
            continue;
        }
        workers.emplace_back(matrix_rows, std::cref(a), std::cref(bt),
                             std::ref(c), size, first, first + count);
        first += count;
    }
    for (std::thread& worker : workers)
    {
        worker.join();
    }
}
