#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include "cpu.hpp"
void check(cl_int err) {
    if(err) throw runtime_error("OpenCL error "+to_string(err));
}
cl_context ctx;
cl_command_queue q;
cl_program program;
cl_kernel kernel(const char* name) {
    cl_int e;
    auto k=clCreateKernel(program,name,&e);
    check(e);
    return k;
}
// Размер буфера задаётся в байтах. При выходе из области видимости освобождаем объект OpenCL.
struct Buffer {
    cl_mem mem;
    size_t bytes;
    explicit Buffer(size_t n):bytes(n){
        cl_int e;
        mem=clCreateBuffer(ctx,CL_MEM_READ_WRITE,n,nullptr,&e);
        check(e);
    }
    ~Buffer(){clReleaseMemObject(mem);}
    void write(const void* ptr){
        // CL_TRUE гарантирует завершение копирования до возврата из функции.
        check(clEnqueueWriteBuffer(q,mem,CL_TRUE,0,bytes,ptr,0,nullptr,nullptr));
    }
    void bind(cl_kernel k,int slot){
        // Номер аргумента соответствует его позиции в сигнатуре ядра, начиная с нуля.
        check(clSetKernelArg(k,slot,sizeof(mem),&mem));
    }
};
void init() {
    cl_platform_id platform;
    cl_device_id dev;
    check(clGetPlatformIDs(1,&platform,nullptr));
    // Запрашиваем графический процессор первой доступной платформы.
    check(clGetDeviceIDs(platform,CL_DEVICE_TYPE_GPU,1,&dev,nullptr));
    char name[256];
    check(clGetDeviceInfo(dev,CL_DEVICE_NAME,sizeof(name),name,nullptr));
    cout<<"GPU: "<<name<<endl;
    cl_int e;
    ctx=clCreateContext(nullptr,1,&dev,nullptr,nullptr,&e);check(e);
    // Включаем профилирование очереди для получения времени начала и конца команд.
    q=clCreateCommandQueue(ctx,dev,CL_QUEUE_PROFILING_ENABLE,&e);check(e);
    ifstream in("kernels.cl");
    if(!in) throw runtime_error("Missing kernels.cl");
    string src((istreambuf_iterator<char>(in)),{});
    const char* text=src.c_str();
    program=clCreateProgramWithSource(ctx,1,&text,nullptr,&e);check(e);
    // Драйвер компилирует исходный текст для выбранного GPU. При ошибке выводим журнал сборки.
    if(clBuildProgram(program,1,&dev,"-cl-std=CL1.2",nullptr,nullptr)){
        char log[16384]={};
        clGetProgramBuildInfo(program,dev,CL_PROGRAM_BUILD_LOG,sizeof(log),log,nullptr);
        throw runtime_error(log);
    }
}
ofstream csv;
template<class T,class CPU,class Upload,class GPU>
void measure(string name, vector<T>& ref,vector<T>& out,Buffer& buf,
             CPU cpu,Upload upload,GPU gpu){
    // Нулевой запуск прогревает GPU. Эталон на CPU вычисляем только в измеряемых запусках.
    for(int r=0;r<=repeats;++r){
        auto t=Clock::now();
        if(r) cpu();
        double host=elapsed(t);
        cl_event first=nullptr,last=nullptr;
        // Полное время включает загрузку, выполнение ядер и чтение результата.
        t=Clock::now();
        upload();
        gpu(first,last);
        check(clEnqueueReadBuffer(q,buf.mem,CL_TRUE,0,buf.bytes,out.data(),0,nullptr,nullptr));
        double total=elapsed(t);
        cl_ulong start,end;
        // Метки событий заданы в наносекундах. Для CSV переводим разность в миллисекунды.
        check(clGetEventProfilingInfo(first,CL_PROFILING_COMMAND_START,sizeof(start),&start,nullptr));
        check(clGetEventProfilingInfo(last,CL_PROFILING_COMMAND_END,sizeof(end),&end,nullptr));
        clReleaseEvent(first);
        // При умножении матриц оба указателя обозначают одно событие. Освобождаем его один раз.
        if(first!=last) clReleaseEvent(last);
        if(!r) continue;
        if(out!=ref) throw runtime_error("Mismatch "+name);
        for(ostream* stream:vector<ostream*>{&csv,&cout})
            *stream<<fixed<<setprecision(6)<<name<<","<<r<<","<<host<<","
                   <<(end-start)*1e-6<<","<<total<<",yes,"
                   <<accumulate(out.begin(),out.end(),int64_t{0})<<endl;
    }
}
void image(string name){
    Image input=load_bmp("images/input_"+name+".bmp");
    size_t n=input.rgb.size()/3, group=256;
    // Ядро не проверяет выход за границы, поэтому нужны полные группы по 256 пикселей.
    if(n%group) throw runtime_error("Image size must be divisible by 256");
    Image out=input,ref=input;
    Buffer pixels(n*3),peak(sizeof(int));
    auto a=kernel("findPeak"),b=kernel("filterPixels");
    for(auto k:{a,b}) {pixels.bind(k,0);peak.bind(k,1);}
    measure(name,ref.rgb,out.rgb,pixels,
        [&]{cpuFilter(input.rgb.data(),ref.rgb.data(),n);},
        [&]{int zero=0;pixels.write(input.rgb.data());peak.write(&zero);},
        [&](cl_event& first,cl_event& last){
            // Очередь выполняет команды по порядку. Фильтр получит максимум после завершения всех групп.
            check(clEnqueueNDRangeKernel(q,a,1,nullptr,&n,&group,0,nullptr,&first));
            check(clEnqueueNDRangeKernel(q,b,1,nullptr,&n,&group,0,nullptr,&last));
        });
    save_bmp(out,"results/"+name+"_filtered.bmp");
    clReleaseKernel(a);clReleaseKernel(b);
}
void matrix(){
    vector<int8_t> a(N*N),bt(N*N);
    vector<int32_t> ref(N*N),out(N*N);
    mt19937 gen(42);
    uniform_int_distribution<int> value(-128,127);
    for(int i=0;i<N;++i) for(int j=0;j<N;++j){
        // При заполнении меняем индексы местами, чтобы получить транспонированную B.
        a[i*N+j]=value(gen);bt[j*N+i]=value(gen);
    }
    // Элементы результата занимают четыре байта, входные элементы — по одному.
    Buffer da(N*N),db(N*N),dc(N*N*sizeof(int32_t));
    auto k=kernel("product");
    da.bind(k,0);db.bind(k,1);dc.bind(k,2);
    check(clSetKernelArg(k,3,sizeof(N),&N));
    // Каждая группа из 16 × 16 рабочих элементов вычисляет такой же участок C.
    size_t grid[]={N,N},group[]={16,16};
    measure("matrix",ref,out,dc,
        [&]{cpuMatrix(a.data(),bt.data(),ref.data());},
        [&]{da.write(a.data());db.write(bt.data());},
        [&](cl_event& first,cl_event& last){
            check(clEnqueueNDRangeKernel(q,k,2,nullptr,grid,group,0,nullptr,&first));
            last=first;
        });
    clReleaseKernel(k);
}
int main() try {
    init();
    filesystem::create_directories("results");
    csv.exceptions(ios::failbit|ios::badbit);
    csv.open("results/results.csv");
    csv<<"task,run,cpu_ms,kernel_ms,gpu_ms,equal,checksum"<<endl;
    for(auto name:{"1024x768","1280x960","2048x1536"}) image(name);
    matrix();
    clReleaseProgram(program);clReleaseCommandQueue(q);clReleaseContext(ctx);
} catch(const exception& e){cerr<<e.what()<<endl;return 1;}
