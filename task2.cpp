#include "common.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

//исходные матрицы — 8-битные числа, результат — 32-битные суммы произведений
using Matrix = std::vector<std::int8_t>;
using MatrixResult = std::vector<std::int32_t>;
//число строк и столбцов каждой квадратной матрицы
constexpr std::size_t matrix_size = 2048;

// Фиксированный seed
void generate_matrices(Matrix& a, Matrix& b, std::size_t size)
{
    //выделение памяти
    a.resize(size * size);
    b.resize(size * size);
    //одинаковое начальное состояние генератора даёт воспроизводимые матрицы
    std::mt19937 generator(42);
    //равномерное распределение по всему диапазону знакового int8_t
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
    //выделить отдельный массив, исходную B не изменять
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
    //обработать только строки от first включительно до last не включительно
    for (std::size_t i = first; i < last; ++i)
    {
        //перебрать столбцы результата в выбранной строке
        for (std::size_t j = 0; j < size; ++j)
        {
            // При size <= 4096 даже крайние значения int8_t помещаются в int32_t.
            std::int32_t sum = 0;
            //скалярное произведение строки A и строки BT, то есть столбца исходной B
            for (std::size_t k = 0; k < size; ++k)
            {
                //расширить элементы до int32_t перед умножением и накоплением
                sum += static_cast<std::int32_t>(a[i * size + k]) *
                       static_cast<std::int32_t>(bt[j * size + k]);
            }
            //записать полностью вычисленный элемент результата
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
    //подготовить контейнер потоков; reserve выделяет память, но ещё не запускает потоки
    std::vector<std::thread> workers;
    workers.reserve(thread_count);
    //основное число строк на поток и остаток, который раздадим первым потокам
    const std::size_t base = size / thread_count;
    const std::size_t remainder = size % thread_count;
    std::size_t first = 0;
    for (unsigned i = 0; i < thread_count; ++i)
    {
        //первым remainder потокам дать по одной дополнительной строке
        const std::size_t count = base + (i < remainder ? 1 : 0);
        if (count == 0)
        {
            continue;
        }
        //запустить поток на своём диапазоне строк, матрицы передать по ссылкам
        // cref и ref передают матрицы по ссылке. Границы участка каждый поток получает по значению.
        workers.emplace_back(matrix_rows, std::cref(a), std::cref(bt),
                             std::ref(c), size, first, first + count);
        //начало диапазона для следующего потока
        first += count;
    }
    //дождаться всех потоков, после этого матрица результата готова
    // До выхода из функции должны завершиться все записи в C.
    for (std::thread& worker : workers)
    {
        worker.join();
    }
}

//распределить строки результата средствами OpenMP
void matrix_openmp(const Matrix& a, const Matrix& bt, MatrixResult& c,
                   std::size_t size, int threads)
{
    //static заранее распределяет итерации; входы общие, каждый поток пишет свои строки C
    #pragma omp parallel for num_threads(threads) schedule(static) default(none) shared(a, bt, c, size)
    for (std::size_t i = 0; i < size; ++i)
        //одна итерация внешнего цикла вычисляет одну строку
        matrix_rows(a, bt, c, size, i, i + 1);
}

// Задание 3: SVG-график строится на C++ по сохранённым временам.
// p=1,3,5,...,2*n (при n=6 последняя точка с шагом 2 равна 11).
void draw_graph() {
    //открыть сохранённые результаты, умножение матриц здесь не выполняется
    std::ifstream csv("results/matrix.csv");
    if (!csv) throw std::runtime_error("Missing results/matrix.csv");
    //сумма времён и число замеров для каждого количества потоков p
    double totals[2 * cores + 1] = {};
    int counts[2 * cores + 1] = {};
    std::string line, field;
    std::getline(csv, line); //пропустить строку с названиями столбцов
    while (std::getline(csv, line)) {
        //разбить строку CSV на отдельные поля по запятым
        std::istringstream row(line);
        std::vector<std::string> fields;
        while (std::getline(row, field, ',')) fields.push_back(field);
        //проверить число полей, размер матриц и совпадение с эталоном
        if (fields.size() != 7 || fields[0] != std::to_string(matrix_size) || fields[5] != "yes")
            throw std::runtime_error("Invalid matrix measurement");
        const int p = std::stoi(fields[2]);
        //для графика взять только OpenMP и нечётные p из заданной сетки
        // В CSV есть и другие методы. Для графика берём только точки OpenMP с нечётным p.
        if (fields[1] == "openmp" && p >= 1 && p <= 2 * cores && p % 2 == 1) {
            totals[p] += std::stod(fields[4]);
            ++counts[p];
        }
    }
    //рассчитать среднее время каждой точки и найти верхнюю границу шкалы
    double maximum = 0;
    for (int p = 1; p <= 2 * cores; p += 2) {
        if (!counts[p]) throw std::runtime_error("Missing graph measurements");
        totals[p] /= counts[p];
        maximum = std::max(maximum, totals[p]);
    }
    maximum = std::ceil(maximum / 50) * 50; //округлить границу вверх до кратного 50 секунд
    //SVG — текстовый формат изображения, его можно записать обычным файловым потоком
    std::ofstream svg("results/threads.svg");
    svg.exceptions(std::ios::failbit | std::ios::badbit);
    svg << "<svg xmlns='http://www.w3.org/2000/svg' width='900' height='500' viewBox='0 0 900 500'>"
        << "<rect width='900' height='500' fill='white'/><g font-family='Arial' font-size='16' fill='black'>"
        << "<text x='450' y='28' text-anchor='middle'>OpenMP: "
        << matrix_size << " x " << matrix_size << ", int8_t, -O0</text>";
    //нарисовать горизонтальную сетку и подписать значения времени
    for (int i = 0; i <= 6; ++i) {
        const double y = 420 - i * 60, value = maximum * i / 6;
        svg << "<path d='M85 " << y << " H850' stroke='#ddd'/>"
            << "<text x='75' y='" << y + 5 << "' text-anchor='end'>" << std::fixed << std::setprecision(0) << value << "</text>";
    }
    //перевести количество потоков и время в координаты рисунка
    auto x = [](int p) { return 85.0 + (p - 1) * 76.5; };
    //ось Y в SVG направлена вниз, поэтому большее время даёт меньшую координату
    auto y = [&](int p) { return 420.0 - totals[p] / maximum * 360; };
    //нарисовать оси и соединить средние времена ломаной линией
    svg << "<path d='M85 60 V420 H850' stroke='black' fill='none'/><polyline fill='none' stroke='#1268b5' stroke-width='3' points='";
    svg << std::setprecision(2);
    for (int p = 1; p <= 2 * cores; p += 2) svg << x(p) << ',' << y(p) << ' ';
    svg << "'/>";
    //отметить точки окружностями и подписать количество потоков
    for (int p = 1; p <= 2 * cores; p += 2)
        svg << "<circle cx='" << x(p) << "' cy='" << y(p) << "' r='5' fill='#1268b5'/>"
            << "<text x='" << x(p) << "' y='445' text-anchor='middle'>" << p << "</text>";
    //подписать оси и закрыть SVG-документ
    svg << "<text x='450' y='480' text-anchor='middle'>Threads p</text>"
        << "<text x='20' y='240' transform='rotate(-90 20 240)' text-anchor='middle'>Time, seconds</text></g></svg>";
    std::cout << "Graph: results/threads.svg\n";
}

// Задание 2 и замеры для задания 3. Все элементы сверяются с эталоном.
void run_matrices() {
    //создать одинаковые исходные данные для всех трёх реализаций
    Matrix a, b;
    generate_matrices(a, b, matrix_size);
    //транспонировать B и выделить память до начала измерений
    const Matrix bt = transpose(b, matrix_size);
    MatrixResult reference(matrix_size * matrix_size), out(reference.size());
    //открыть CSV с параметрами, временем и результатом проверки каждого запуска
    std::ofstream csv("results/matrix.csv");
    csv.exceptions(std::ios::failbit | std::ios::badbit);
    csv << "size,method,threads,run,seconds,equal,checksum\n" << std::setprecision(9);
    const char* names[] = {"single", "std_thread", "openmp"};
    double totals[3] = {};
    //общая лямбда для измерения выбранного метода и проверки его результата
    auto measure = [&](int method, int p, int run) {
        //таймер охватывает только умножение, данные захватываются по ссылке
        const double seconds = timed([&] {
            if (method == 0) matrix_single(a, bt, out, matrix_size);
            else if (method == 1) matrix_threads(a, bt, out, matrix_size, p);
            else matrix_openmp(a, bt, out, matrix_size, p);
        });
        //первый однопоточный результат сохранить как эталон
        if (method == 0 && run == 1) reference = out;
        //сравнить все элементы, затем дополнительно вычислить контрольную сумму в int64_t
        check(out == reference);
        // Сумма всех элементов может выйти за пределы int, поэтому начинаем накопление с 64-битного нуля.
        const auto checksum = std::accumulate(out.begin(), out.end(), std::int64_t{0});
        //записать замер в CSV и вывести параметры запуска в консоль
        csv << matrix_size << ',' << names[method] << ',' << p << ',' << run
            << ',' << seconds << ",yes," << checksum << '\n' << std::flush;
        std::cout << names[method] << " p=" << p << " run=" << run
                  << " time=" << seconds << " equal=yes checksum=" << checksum << std::endl;
        return seconds;
    };
    //по 10 запусков каждого метода, порядок методов меняется по кругу
    for (int run = 1; run <= repetitions; ++run)
        for (int order = 0; order < 3; ++order) {
            const int method = (order + run - 1) % 3; //0 — однопоток, 1 — std::thread, 2 — OpenMP
            totals[method] += measure(method, method == 0 ? 1 : cores, run);
        }
    //вывести среднее время и ускорение относительно однопоточной реализации
    for (int method = 0; method < 3; ++method)
        std::cout << names[method] << " mean=" << totals[method] / repetitions
                  << " speedup=" << totals[0] / totals[method] << '\n';
    // Для каждой точки факультативного графика — три повторения.
    for (int run = 1; run <= 3; ++run)
        for (int i = 0; i < cores; ++i) {
            //нечётные повторы проходят p от 1 до 11, чётные — в обратном порядке
            const int p = run % 2 ? 1 + 2 * i : 2 * cores - 1 - 2 * i;
            //проверить команду потоков и измерить OpenMP для выбранной точки графика
            verify_team(p);
            measure(2, p, run);
        }
    //закрыть файл перед чтением его данных при построении графика
    csv.close();
    draw_graph();
}

int main(int argc, char** argv) {
    try {
        // Только график из готового CSV, без повторного умножения.
        if (argc == 2 && std::string(argv[1]) == "graph") {
            draw_graph();
            return 0;
        }
        if (argc != 1) {
            //при неизвестных аргументах вывести допустимый вариант запуска
            std::cerr << "Usage: task2.exe [graph]\n";
            return 1;
        }
        //запретить автоматическое изменение числа потоков и подготовить папку результатов
        omp_set_dynamic(0);
        std::filesystem::create_directories("results");
        std::cout << std::fixed << std::setprecision(6);
        //проверить число потоков и выполнить замеры умножения
        verify_team(cores);
        run_matrices();
    } catch (const std::exception& e) {
        //вывести ошибку чтения, записи или вычислений и вернуть ненулевой код
        std::cerr << e.what() << '\n';
        return 1;
    }
}
