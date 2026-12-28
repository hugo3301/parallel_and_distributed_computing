#include "common.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

//структура для хранения растрового RGB‑изображения
struct Image {
    int width = 0, height = 0; //размеры
    std::vector<std::uint8_t> rgb;
};

namespace {
//чтение little-endian чисел из байтовый буфер
unsigned read_le(const std::vector<unsigned char>& b, int pos, int count) {
    unsigned value = 0;
    for (int i = 0; i < count; ++i) value |= unsigned(b.at(pos + i)) << (8 * i);
    return value;
}
//запись little-endian чисел в байтовый буфер
void write_le(std::vector<unsigned char>& b, int pos, unsigned value, int count) {
    for (int i = 0; i < count; ++i) b.at(pos + i) = (value >> (8 * i)) & 255;
}
}

// читает несжатый 24-битный BMP и конвертирует BGR→RGB
Image load_bmp(const std::string& path) {
    //получить «сырые» 54 байта заголовка в память, чтобы дальше разбирать их по полям
    std::ifstream file(path, std::ios::binary);
    std::vector<unsigned char> header(54);
    if (!file.read(reinterpret_cast<char*>(header.data()), 54))
        throw std::runtime_error("Cannot read BMP: " + path);
    //убедиться, что это именно тот формат, который мы умеем читать — несжатый 24-битный BMP с BITMAPINFOHEADER
    if (header[0] != 'B' || header[1] != 'M' || read_le(header, 14, 4) < 40 ||
        read_le(header, 26, 2) != 1 || read_le(header, 28, 2) != 24 ||
        read_le(header, 30, 4) != 0)
        throw std::runtime_error("Expected uncompressed 24-bit BMP: " + path);
    //получить w, h и определить ориентацию изображения
    int w = static_cast<std::int32_t>(read_le(header, 18, 4));
    int h = static_cast<std::int32_t>(read_le(header, 22, 4));
    if (w <= 0 || h == 0 || h == std::numeric_limits<int>::min() || w > 16384 || std::abs(h) > 16384)
        throw std::runtime_error("Invalid BMP dimensions");
    // При отрицательной высоте первая строка файла уже соответствует верху изображения.
    const bool top_down = h < 0;
    h = std::abs(h);
    //подготовить память под результат и под одну строку файла
    Image out{w, h, std::vector<std::uint8_t>(std::size_t(w) * h * 3)};
    // В BMP каждая строка вместе с дополнением занимает целое число четырёхбайтовых слов.
    std::vector<unsigned char> row((std::size_t(w) * 3 + 3) & ~std::size_t(3));
    //прочитать файл построчно и разложить пиксели в правильном порядке
    file.seekg(read_le(header, 10, 4));
    for (int y = 0; y < h; ++y) {
        if (!file.read(reinterpret_cast<char*>(row.data()), row.size()))
            throw std::runtime_error("Truncated BMP");
        const int dest_y = top_down ? y : h - 1 - y;
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c)
                out.rgb[(std::size_t(dest_y) * w + x) * 3 + c] = row[x * 3 + 2 - c];
    }
    return out;
}
//записать Image обратно в 24-битный BMP
void save_bmp(const Image& image, const std::string& path) {
    //Подготовка
    const std::size_t stride = (std::size_t(image.width) * 3 + 3) & ~std::size_t(3);
    std::vector<unsigned char> header(54, 0), row(stride, 0);
    //Заполнение заголовка
    header[0] = 'B'; header[1] = 'M';
    write_le(header, 2, 54 + stride * image.height, 4);
    write_le(header, 10, 54, 4); write_le(header, 14, 40, 4);
    write_le(header, 18, image.width, 4); write_le(header, 22, image.height, 4);
    write_le(header, 26, 1, 2); write_le(header, 28, 24, 2);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(header.data()), header.size());
    //Запись пикселей
    for (int y = image.height - 1; y >= 0; --y) {
        for (int x = 0; x < image.width; ++x)
            for (int c = 0; c < 3; ++c)
                //Конверсия RGB→BGR
                row[x * 3 + c] = image.rgb[(std::size_t(y) * image.width + x) * 3 + 2 - c];
        file.write(reinterpret_cast<const char*>(row.data()), row.size());
    }
    //Проверка записи
    if (!file) throw std::runtime_error("Cannot write BMP: " + path);
}

//пиксели с малой суммой RGB (тёмные) заменяются на чёрный
void filter_single(const Image& input, Image& output, std::vector<int>& intensity) {
    const std::size_t count = intensity.size();
    int max_sum = 0;
    //интенсивность всего изображения
    for (std::size_t i = 0; i < count; ++i) {
        // Храним 3*I: сравнение точно эквивалентно I < 0.1*Imax,
        // дробная интенсивность не округляется.
        intensity[i] = input.rgb[3*i] + input.rgb[3*i+1] + input.rgb[3*i+2];
        max_sum = std::max(max_sum, intensity[i]);
    }
    //обнуление интесивности
    // Пиксель ровно на границе 10 % сохраняет исходный цвет.
    for (std::size_t i = 0; i < count; ++i)
        for (int c = 0; c < 3; ++c)
            output.rgb[3*i+c] = 10 * intensity[i] < max_sum ? 0 : input.rgb[3*i+c];
}
//фильтр с OpenMP
void filter_openmp(const Image& input, Image& output, std::vector<int>& intensity, int threads) {
    const std::size_t count = intensity.size();
    int max_sum = 0;
    //распределить пиксели между потоками, reduction объединит их локальные максимумы
    #pragma omp parallel for num_threads(threads) schedule(static) reduction(max:max_sum) default(none) shared(input, intensity, count)
    for (std::size_t i = 0; i < count; ++i) {
        intensity[i] = input.rgb[3*i] + input.rgb[3*i+1] + input.rgb[3*i+2];
        max_sum = std::max(max_sum, intensity[i]);
    }
    // Барьер в конце первого цикла гарантирует готовность max_sum.
    //каждый поток обрабатывает свои пиксели, поэтому записи не пересекаются
    // Второй проход начинается после редукции, когда порог уже одинаков для всех потоков.
    #pragma omp parallel for num_threads(threads) schedule(static) default(none) shared(input, output, intensity, count, max_sum)
    for (std::size_t i = 0; i < count; ++i)
        for (int c = 0; c < 3; ++c)
            output.rgb[3*i+c] = 10 * intensity[i] < max_sum ? 0 : input.rgb[3*i+c];
}

// каждый метод измеряется 10 раз, чтение и запись вне таймера.
void run_images() {
    //перебрать три размера изображений из задания
    for (const char* dimensions : {"1024x768", "1280x960", "2048x1536"}) {
        //составить имя файла и загрузить исходное изображение
        const std::string name = std::string("input_") + dimensions;
        const Image input = load_bmp("images/" + name + ".bmp");
        //заранее подготовить выходные изображения и массив сумм RGB
        Image single = input, parallel = input;
        std::vector<int> intensity(std::size_t(input.width) * input.height);
        //прогреть обе реализации и проверить совпадение всех цветовых компонент
        filter_single(input, single, intensity);
        filter_openmp(input, parallel, intensity, cores);
        check(single.rgb == parallel.rgb);
        //открыть CSV для записи времени каждого запуска, при ошибке записи будет исключение
        std::ofstream csv("results/" + name + ".csv");
        csv.exceptions(std::ios::failbit | std::ios::badbit);
        csv << "width,height,method,threads,run,seconds,equal\n" << std::setprecision(9);
        //накопленное время: элемент 0 для однопотока, элемент 1 для OpenMP
        double totals[2] = {};
        for (int run = 1; run <= repetitions; ++run)
            for (int order = 0; order < 2; ++order) {
                //чередовать порядок методов между повторами: 0 — однопоток, 1 — OpenMP
                const int method = (order + run) % 2;
                //выбрать выходное изображение по ссылке, без создания новой копии
                Image& out = method ? parallel : single;
                //лямбда захватывает данные по ссылке, таймер охватывает только фильтрацию
                const double seconds = timed([&] {
                    if (method) filter_openmp(input, out, intensity, cores);
                    else filter_single(input, out, intensity);
                });
                //сравнить результат с однопоточным и добавить время к сумме своего метода
                // При запуске OpenMP первым эталон уже есть после прогрева на этом изображении.
                check(out.rgb == single.rgb);
                totals[method] += seconds;
                //сохранить параметры и время запуска в CSV, затем вывести их в консоль
                csv << input.width << ',' << input.height << ','
                    << (method ? "openmp" : "single") << ',' << (method ? cores : 1)
                    << ',' << run << ',' << seconds << ",yes\n" << std::flush;
                std::cout << dimensions << ' ' << (method ? "OpenMP" : "Single")
                          << " run=" << run << " time=" << seconds << " equal=yes\n";
            }
        //сохранить обработанное изображение после всех замеров
        save_bmp(parallel, "results/" + name + "_filtered.bmp");
        //среднее — сумма времён, делённая на число повторов; ускорение — отношение времён
        std::cout << "Mean single=" << totals[0] / repetitions
                  << " OpenMP=" << totals[1] / repetitions
                  << " speedup=" << totals[0] / totals[1] << '\n';
    }
}

int main() {
    try {
        //фиксирование количества потоков
        omp_set_dynamic(0); //запрет на изменение количества потоков
        std::filesystem::create_directories("results");//создание папки если нет
        std::cout << std::fixed << std::setprecision(6);//настройка знаков после запятой
        //проверить фактическое число потоков и выполнить обработку изображений
        verify_team(cores);
        run_images();
    } catch (const std::exception& e) {
        //вывести сообщение об ошибке и завершить программу с ненулевым кодом
        std::cerr << e.what() << '\n';
        return 1;
    }
}
