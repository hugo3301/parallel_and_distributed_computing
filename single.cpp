#include "algorithms.hpp"


// Сумма от first до last включительно. Используется в обеих версиях.
Sum sum_range(std::uint64_t first, std::uint64_t last)
{
    // У каждого вызова своя сумма, общей переменной между потоками нет.
    Sum storage = 0;
    for (; first <= last; ++first)
    {
        storage += first;
    }
    return storage;
}

// Считаем весь диапазон в основном потоке.
Sum sum_single(std::uint64_t n)
{
    return sum_range(1, n);
}
