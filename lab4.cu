#include <cuda_runtime.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
using Byte = unsigned char;
using Clock = chrono::steady_clock;
constexpr int N = 2048, repeats = 10;

void check(cudaError_t status) {
    if (status != cudaSuccess) throw runtime_error(cudaGetErrorString(status));
}
// Буфер владеет памятью GPU. Запрет копирования исключает повторное освобождение одного адреса.
template<class T> struct Buffer {
    T* p;
    explicit Buffer(size_t n) { check(cudaMalloc(&p, n*sizeof(T))); }
    ~Buffer() { cudaFree(p); }
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
};
double elapsed(Clock::time_point t) {
    return chrono::duration<double,milli>(Clock::now()-t).count();
}

// Сравниваем суммы каналов без округления при делении на три.
__host__ __device__ int intensity(const Byte* rgb, int i) {
    return rgb[3*i]+rgb[3*i+1]+rgb[3*i+2];
}
// Эталон CPU сначала находит максимум по всему кадру, затем применяет единый порог.
void cpuFilter(const Byte* src, Byte* dst, int n) {
    int peak = 0;
    for (int i=0; i<n; ++i) peak = max(peak, intensity(src,i));
    for (int i=0; i<n; ++i)
        for (int c=0; c<3; ++c)
            dst[3*i+c] = 10*intensity(src,i)<peak ? 0 : src[3*i+c];
}

// Один блок объединяет 256 значений и один раз обновляет общий максимум.
__global__ void findPeak(const Byte* src, int n, int* peak) {
    __shared__ int values[256];
    int t = threadIdx.x, i = blockIdx.x*blockDim.x+t;
    // Лишние потоки последнего блока записывают ноль и тоже участвуют в барьерах.
    values[t] = i<n ? intensity(src,i) : 0;
    __syncthreads();
    // После каждого сравнения пар остаётся вдвое меньше кандидатов на максимум.
    for (int s=128; s>0; s/=2) {
        if (t<s && values[t+s]>values[t]) values[t]=values[t+s];
        __syncthreads();
    }
    // Первые потоки разных блоков меняют одну переменную, поэтому обновление атомарное.
    if (t==0) atomicMax(peak,values[0]);
}
__global__ void filterPixels(Byte* rgb, int n, const int* peak) {
    int i = blockIdx.x*blockDim.x+threadIdx.x;
    // Обнуляем все три канала, если яркость меньше десятой части максимума.
    if (i<n && 10*intensity(rgb,i)<*peak)
        rgb[3*i]=rgb[3*i+1]=rgb[3*i+2]=0;
}

// В обеих версиях столбцы B хранятся строками в BT.
void cpuMatrix(const int8_t* a, const int8_t* bt, int32_t* c) {
    for (int i=0; i<N; ++i)
        for (int j=0; j<N; ++j) {
            int sum=0;
            for (int k=0; k<N; ++k)
                sum += a[i*N+k]*bt[j*N+k];
            c[i*N+j]=sum;
        }
}
// Блок вычисляет квадрат 16 × 16 матрицы C. Каждый поток накапливает один элемент.
__global__ void gpuMatrix(const int8_t* a, const int8_t* bt, int32_t* c) {
    int x=threadIdx.x, y=threadIdx.y;
    int i=blockIdx.y*16+y, j=blockIdx.x*16+x;
    // Дополнительный столбец меняет шаг между строками tileB и уменьшает конфликты банков памяти.
    __shared__ int tileA[16][16], tileB[16][17];
    int sum=0;
    // Разбиваем скалярное произведение на участки длиной 16.
    for (int k=0; k<N; k+=16) {
        tileA[y][x]=a[i*N+k+x];
        tileB[y][x]=bt[(blockIdx.x*16+y)*N+k+x];
        // Ждём загрузки обоих фрагментов всеми потоками блока.
        __syncthreads();
        for (int t=0; t<16; ++t)
            sum += tileA[y][t]*tileB[x][t];
        // До следующей загрузки каждый поток должен закончить чтение текущих фрагментов.
        __syncthreads();
    }
    c[i*N+j]=sum;
}
static_assert(N%16==0);

// Таймер CPU охватывает также обе передачи. События CUDA измеряют ядра.
template<class T, class CPU, class Upload, class Kernel>
void measure(string name, vector<T>& ref, vector<T>& out, T* device,
             CPU cpu, Upload upload, Kernel kernel) {
    cudaEvent_t start,stop;
    check(cudaEventCreate(&start));
    check(cudaEventCreate(&stop));
    // Нулевой запуск прогревает GPU и не попадает в CSV.
    for (int r=0; r<=repeats; ++r) {
        double cpuTime=0;
        if (r) {
            auto t=Clock::now();
            cpu();
            cpuTime=elapsed(t);
        }
        auto t=Clock::now();
        upload();
        check(cudaEventRecord(start));
        kernel();
        check(cudaGetLastError());
        check(cudaEventRecord(stop));
        // Копирование на CPU дожидается результата ядра и входит в полное время.
        check(cudaMemcpy(out.data(),device,out.size()*sizeof(T),cudaMemcpyDeviceToHost));
        double total=elapsed(t);
        check(cudaEventSynchronize(stop));
        float compute;
        check(cudaEventElapsedTime(&compute,start,stop));
        if (!r) continue; // прогрев GPU
        // Сравниваем весь массив. Контрольная сумма нужна для вывода в журнал.
        if (ref!=out) throw runtime_error(name+" mismatch");
        cout << name << "," << r << "," << cpuTime << "," << compute << ","
             << total << ",yes," << accumulate(out.begin(),out.end(),int64_t{0}) << endl;
    }
    check(cudaEventDestroy(start));
    check(cudaEventDestroy(stop));
}

void image(int w,int h) {
    int n=w*h;
    string name=to_string(w)+"x"+to_string(h);
    vector<Byte> src(3*n),ref(3*n),out(3*n);
    ifstream file(name+".rgb",ios::binary);
    if (!file.read((char*)src.data(),3*n)) throw runtime_error(name+" input");
    Buffer<Byte> rgb(3*n);
    Buffer<int> peak(1);
    measure(name,ref,out,rgb.p,
        [&]{cpuFilter(src.data(),ref.data(),n);},
        [&]{check(cudaMemcpy(rgb.p,src.data(),3*n,cudaMemcpyHostToDevice));
            // Перед каждым поиском сбрасываем максимум предыдущего кадра.
            check(cudaMemset(peak.p,0,sizeof(int)));},
        // Округляем число блоков вверх, чтобы обработать и неполный последний блок.
        [&]{findPeak<<<(n+255)/256,256>>>(rgb.p,n,peak.p);
            check(cudaGetLastError());
            filterPixels<<<(n+255)/256,256>>>(rgb.p,n,peak.p);});
    ofstream output(name+"_filtered.ppm",ios::binary);
    output << "P6\n" << w << " " << h << "\n255\n";
    if (!output.write((char*)out.data(),3*n)) throw runtime_error(name+" output");
}
void matrix() {
    vector<int8_t> a(N*N),bt(N*N);
    vector<int32_t> ref(N*N),out(N*N);
    mt19937 gen(42);
    uniform_int_distribution<int> value(-128,127);
    for (int i=0;i<N;++i) for (int j=0;j<N;++j) {
        a[i*N+j]=value(gen);
        // Сразу записываем столбец B как строку BT для последовательного чтения.
        bt[j*N+i]=value(gen);
    }
    Buffer<int8_t> da(N*N),db(N*N);
    Buffer<int32_t> dc(N*N);
    measure("matrix",ref,out,dc.p,
        [&]{cpuMatrix(a.data(),bt.data(),ref.data());},
        [&]{check(cudaMemcpy(da.p,a.data(),N*N,cudaMemcpyHostToDevice));
            check(cudaMemcpy(db.p,bt.data(),N*N,cudaMemcpyHostToDevice));},
        [&]{gpuMatrix<<<dim3(N/16,N/16),dim3(16,16)>>>(da.p,db.p,dc.p);});
}
int main() try {
    cout << fixed << setprecision(6)
         << "task,run,cpu_ms,kernel_ms,gpu_ms,equal,checksum" << endl;
    image(1024,768);
    image(1280,960);
    image(2048,1536);
    matrix();
} catch (const exception& e) {
    cerr << e.what() << endl;
    return 1;
}
