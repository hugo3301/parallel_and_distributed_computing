#include "common.hpp"
#include <cuda_runtime.h>
#include <cooperative_groups.h>
namespace cg=cooperative_groups;
void check(cudaError_t e){
    if(e!=cudaSuccess)throw runtime_error(cudaGetErrorString(e));
}
constexpr int B=256;
template<class T>
__device__ double update(const T* u,T* v,int n,bool test){
    double d=0;
    // После первого узла поток сдвигается на общее число потоков запуска, пока не пройдёт всю сетку.
    for(int z=blockIdx.x*B+threadIdx.x;z<n*n;z+=gridDim.x*B){
        // Пропускаем четыре границы пластины, их температура задана заранее.
        if(z<n || z>=n*(n-1) || z%n==0 || z%n==n-1)continue;
        T x=T(.25)*(u[z-n]+u[z+n]+u[z-1]+u[z+1]);
        v[z]=x;
        // В промежуточных шагах при K > 1 обновляем температуру без поиска максимума.
        if(test)d=fmax(d,fabs(double(x-u[z])));
    }
    return d;
}
__device__ double blockMax(double d){
    __shared__ double a[B];
    int t=threadIdx.x;
    a[t]=d;
    __syncthreads();
    // На каждом шаге вдвое сокращаем число кандидатов. Барьер защищает чтение следующей пары.
    for(int s=B/2;s;s/=2){
        if(t<s)a[t]=fmax(a[t],a[t+s]);
        __syncthreads();
    }
    return a[0];
}
template<class T>
__global__ void step(const T* u,T* v,int n,double* partial,bool test){
    // При пошаговом запуске передаём на CPU по одному максимуму от каждого блока в момент проверки.
    double d=update(u,v,n,test);
    if(test){
        d=blockMax(d);
        if(!threadIdx.x)partial[blockIdx.x]=d;
    }
}
// The whole cooperative grid synchronizes after each Jacobi step.
template<class T>
__global__ void solve(T* u,T* v,int n,double* partial,int* count,
                      int limit,double eps,int k){
    auto grid=cg::this_grid();
    for(int it=1;it<=limit;++it){
        // На последнем шаге вычисляем изменение даже при неполном интервале K.
        bool test=it%k==0 || it==limit;
        double d=update(u,v,n,test);
        if(test){
            d=blockMax(d);
            if(!threadIdx.x)partial[blockIdx.x]=d;
        }
        // Ждём все блоки сетки, потому что соседний узел может вычисляться другим блоком.
        grid.sync();
        if(test){
            // Один поток на всю сетку сводит максимумы блоков в последнюю ячейку partial.
            if(grid.thread_rank()==0){
                double m=0;
                for(int j=0;j<gridDim.x;++j)m=fmax(m,partial[j]);
                partial[gridDim.x]=m;
                *count=it;
            }
            // До проверки условия выхода все блоки должны увидеть записанный максимум.
            grid.sync();
            if(partial[gridDim.x]<eps)break;
        }
        T* tmp=u;u=v;v=tmp;
    }
}
template<class T> Result run(const Params& a,bool single){
    Result r;
    auto t=Clock::now();
    int n=a.n,limit=a.limit,k=a.k;
    double eps=a.eps;
    auto host=initial<T>(a,n,true);
    int sm,active;
    check(cudaDeviceGetAttribute(&sm,cudaDevAttrMultiProcessorCount,0));
    // Для общего барьера все блоки должны одновременно помещаться на GPU. Учитываем ресурсы ядра solve.
    check(cudaOccupancyMaxActiveBlocksPerMultiprocessor(&active,solve<T>,B,0));
    int blocks=min(sm*active,(n*n+B-1)/B);
    size_t bytes=n*n*sizeof(T);
    T *u,*v;
    int* count;
    double* partial;
    check(cudaMalloc(&u,bytes));check(cudaMalloc(&v,bytes));
    check(cudaMalloc(&count,sizeof(int)));
    check(cudaMalloc(&partial,(blocks+1)*sizeof(double)));
    check(cudaMemcpy(u,host.data(),bytes,cudaMemcpyHostToDevice));
    check(cudaMemcpy(v,host.data(),bytes,cudaMemcpyHostToDevice));
    if(single){
        void* args[]={&u,&v,&n,&partial,&count,&limit,&eps,&k};
        // Кооперативный запуск разрешает синхронизацию между блоками внутри solve.
        check(cudaLaunchCooperativeKernel((void*)solve<T>,blocks,B,args));
        check(cudaMemcpy(&r.it,count,sizeof(int),cudaMemcpyDeviceToHost));
        check(cudaMemcpy(&r.diff,partial+blocks,sizeof(double),cudaMemcpyDeviceToHost));
        // При нечётном числе шагов итог лежит во втором буфере, так как первый шаг пишет в v.
        if(r.it%2)swap(u,v);
    }else{
        vector<double> maxima(blocks);
        for(int it=1;it<=limit;++it){
            bool test=it%k==0 || it==limit;
            step<<<blocks,B>>>(u,v,n,partial,test);
            check(cudaGetLastError());
            swap(u,v);r.it=it;
            if(test){
                // В пошаговом режиме CPU получает только максимумы блоков и сам решает, продолжать ли расчёт.
                check(cudaMemcpy(maxima.data(),partial,blocks*sizeof(double),cudaMemcpyDeviceToHost));
                r.diff=*max_element(maxima.begin(),maxima.end());
                if(r.diff<eps)break;
            }
        }
    }
    // Полную сетку копируем один раз после выхода из итерационного цикла.
    check(cudaMemcpy(host.data(),u,bytes,cudaMemcpyDeviceToHost));
    check(cudaFree(u));check(cudaFree(v));check(cudaFree(count));check(cudaFree(partial));
    r.grid.assign(host.begin(),host.end());
    r.time=seconds(t);
    return r;
}
int main(int argc,char** argv) try {
    Params a(argc,argv);
    bool once=a.method=="once32" || a.method=="once64";
    bool fp32=a.method=="once32" || a.method=="steps32";
    if(!once&&!fp32&&a.method!="steps64")throw runtime_error("Use steps32/64 or once32/64");
    check(cudaSetDevice(0));
    vector<Result> results;
    for(int i=0;i<a.runs;++i){
        auto r=fp32?run<float>(a,once):run<double>(a,once);
        saveGrid(a,r,i+1==a.runs);
        results.push_back(move(r));
    }
    report(a,results);
}catch(const exception& e){cerr<<e.what()<<endl;return 1;}
