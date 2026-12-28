#pragma once
#include "bmp.hpp"
#include <chrono>
#include <random>
#include <numeric>
using namespace std;
using Byte = unsigned char;
using Clock = chrono::steady_clock;
constexpr int N = 2048, repeats = 10;

double elapsed(Clock::time_point t) {
    return chrono::duration<double,milli>(Clock::now()-t).count();
}

// Сравниваем суммы каналов без округления при делении на три.
int intensity(const Byte* rgb, int i) {
    return rgb[3*i]+rgb[3*i+1]+rgb[3*i+2];
}
// CPU формирует эталон для поэлементной проверки фильтра OpenCL.
void cpuFilter(const Byte* src, Byte* dst, int n) {
    int peak = 0;
    for (int i=0; i<n; ++i) peak = max(peak, intensity(src,i));
    // После поиска максимума сравниваем все пиксели с одним порогом в 10 %.
    for (int i=0; i<n; ++i)
        for (int c=0; c<3; ++c)
            dst[3*i+c] = 10*intensity(src,i)<peak ? 0 : src[3*i+c];
}

// Строка j матрицы BT содержит столбец j исходной B. Оба массива читаются подряд.
void cpuMatrix(const int8_t* a, const int8_t* bt, int32_t* c) {
    for (int i=0; i<N; ++i)
        for (int j=0; j<N; ++j) {
            int sum=0;
            for (int k=0; k<N; ++k)
                sum += a[i*N+k]*bt[j*N+k];
            c[i*N+j]=sum;
        }
}
