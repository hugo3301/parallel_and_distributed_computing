#include "algorithms.hpp"

#include <algorithm>
#include <immintrin.h>
#include <stdexcept>
#include <thread>

// разрешение компилятору использовать avx2
__attribute__((target("avx2")))

Sum sum_range_simd(std::uint64_t first, std::uint64_t last)
{
    Sum total = 0;
    const __m256i step = _mm256_set1_epi64x(4); //вектор с 64 битными дорожками (все 4)

    while (first <= last && last - first >= 3)
    {
        // Через каждый блок переносим сумму в 128 бит, иначе 64-битные части переполнятся.
        const std::uint64_t groups = std::min<std::uint64_t>(
            (last - first + 1) / 4, 1ULL << 20);
        __m256i values = _mm256_set_epi64x(first + 3, first + 2, first + 1, first); //зарузка в регистор первых значний
        __m256i sums = _mm256_setzero_si256(); //регистор аккум
        for (std::uint64_t i = 0; i < groups; ++i)
        {
            sums += values; //сложение 4 пар
            values += step; //сдвиг всех дорожек на 4
        }

        std::uint64_t parts[4]; // для выгрузки результатов
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(parts), sums); //копирование число из регистра в массив 
        
        //перелив 64 битных сумм в общий пул
        for (std::uint64_t part : parts)
        {
            total += part;
        }
        //сдвиг начала на 4
        first += groups * 4;
    }

    // В конце могут остаться 1–3 числа, для них обычное сложение.
    for (; first <= last; ++first)
    {
        total += first;
    }
    return total;
}

// Разбиение такое же, как в обычной многопоточной версии.
Sum sum_threads_simd(std::uint64_t n, unsigned thread_count)
{
    if (thread_count == 0)
    {
        throw std::invalid_argument("thread_count = 0");
    }
    std::vector<Sum> partial(thread_count, 0);
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    const std::uint64_t base = n / thread_count;
    const std::uint64_t remainder = n % thread_count;
    std::uint64_t first = 1;

    for (unsigned i = 0; i < thread_count; ++i)
    {
        const std::uint64_t count = base + (i < remainder ? 1 : 0);
        if (count == 0)
        {
            continue;
        }
        const std::uint64_t last = first + count - 1;
        workers.emplace_back([first, last, i, &partial]() {
            partial[i] = sum_range_simd(first, last);
        });
        first = last + 1;
    }
    for (std::thread& worker : workers)
    {
        worker.join();
    }
    Sum total = 0;
    for (Sum part : partial)
    {
        total += part;
    }
    return total;
}
