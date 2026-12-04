#include "algorithms.hpp"

#include <functional>
#include <thread>
#include <vector>
#include <stdexcept>

// Считаем свой участок и сохраняем сумму в ячейку этого потока.
void sum_worker(std::uint64_t first, std::uint64_t last, Sum& result)
{
    result = sum_range(first, last);
}

// Делим диапазон, запускаем потоки и складываем их результаты.
Sum sum_threads(std::uint64_t n, unsigned thread_count)
{
    if (thread_count == 0)
    {
        throw std::invalid_argument("thread_count = 0");
    }
    
    std::vector<Sum> partial(thread_count, 0); //массив для каждого потока
    std::vector<std::thread> workers; //вектор потока
    workers.reserve(thread_count);

    // рапределение области вычисления
    const std::uint64_t base = n / thread_count;
    const std::uint64_t remainder = n % thread_count;
    std::uint64_t first = 1;

    for (unsigned i = 0; i < thread_count; ++i)
    {
        std::uint64_t count = base;
        if (i < remainder)
        {
            ++count;
        }
        if (count == 0)
        {
            
            continue;
        }

        std::uint64_t last = first + count - 1;
        // std::ref нужен для записи в partial[i], а не в его копию.
        workers.emplace_back(sum_worker, first, last, std::ref(partial[i]));
        first = last + 1;
    }

    // Ждём все потоки, потом можно читать частичные суммы.
    for (std::thread& worker : workers)
    {
        worker.join();
    }

    // Собираем общую сумму в основном потоке.
    Sum total = 0;
    for (Sum value : partial)
    {
        total += value;
    }
    return total;
}
