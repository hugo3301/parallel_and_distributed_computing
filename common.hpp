#pragma once
#include <chrono>
#include <stdexcept>
#include <omp.h>

constexpr int cores = 6; //ядра
constexpr int repetitions = 10; //повторов

//псевдоним для монотонных часов
using Clock = std::chrono::steady_clock;

//измерить длительность переданного действия и вернуть время в секундах
template<class F> double timed(F action) {
    //запомнить время до выполнения функции или лямбды
    const auto start = Clock::now();
    // Таймер охватывает только переданное действие. Проверку результата вызываем отдельно.
    action();
    //перевести прошедший интервал в секунды с дробной частью
    return std::chrono::duration<double>(Clock::now() - start).count();
}
//если результаты однопотока и многопотока не равны, кидает исключение
void check(bool equal) {
    if (!equal) throw std::runtime_error("Results differ");
}
//проверяет, что OpenMP действительно создаёт ровно p потоков
void verify_team(int p) {
    int actual = 0;
    //запустить команду из p потоков, actual доступна всем участникам
    #pragma omp parallel num_threads(p) shared(actual)
    {
        //число участников команды записывает только один поток
        #pragma omp single //блокировка от гонки данных
        actual = omp_get_num_threads(); 
    }
    if (actual != p) throw std::runtime_error("Incorrect OpenMP thread count"); //если не используется 6 потоков возвращает ошибку
}

