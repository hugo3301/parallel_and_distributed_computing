#pragma once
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
