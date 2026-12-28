#include "common.hpp"
#include <mpi.h>
#include <omp.h>

// One row of the five-point stencil. The two arrays never overlap.
inline double row(const double* u,double* v,int n){
    double d=0;
    // Векторные операции обновляют несколько узлов сразу. Редукция выбирает наибольшее изменение в строке.
    #pragma omp simd reduction(max:d)
    for(int j=1;j<n-1;++j){
        // Смещение на n ведёт в соседнюю строку, на единицу — в соседний столбец.
        double x=.25*(u[j-n]+u[j+n]+u[j-1]+u[j+1]);
        v[j]=x;
        d=max(d,abs(x-u[j]));
    }
    return d;
}
Result local(const Params& a){
    Result r;
    auto t=Clock::now();
    int n=a.n;
    // В обоих буферах границы одинаковы и при обновлении внутренних узлов не меняются.
    auto u=initial<double>(a,n,true),v=u;
    if(a.method=="seq"){
        for(int it=1;it<=a.limit;++it){
            double diff=0;
            for(int i=1;i<n-1;++i)
                diff=max(diff,row(u.data()+i*n,v.data()+i*n,n));
            // Меняем роли двух сеток без копирования всех значений температуры.
            u.swap(v);
            r.it=it;r.diff=diff;
            if(it%a.k==0 && diff<a.eps)break;
        }
    }else{
        double diff=0;
        // Фиксируем число потоков для сравнения разных значений p.
        omp_set_dynamic(0);
        omp_set_schedule(a.method=="dynamic"?omp_sched_dynamic:omp_sched_static,
                         a.method=="dynamic"?1:0);
        #pragma omp parallel num_threads(a.p)
        {
            for(int it=1;it<=a.limit;++it){
                if(a.method=="collapse"){
                    // collapse объединяет два цикла, поэтому граница участка потока может проходить внутри строки.
                    #pragma omp for collapse(2) schedule(static) reduction(max:diff)
                    for(int i=1;i<n-1;++i)
                        for(int j=1;j<n-1;++j){
                            int z=i*n+j;
                            v[z]=.25*(u[z-n]+u[z+n]+u[z-1]+u[z+1]);
                            diff=max(diff,abs(v[z]-u[z]));
                        }
                }else{
                    // Здесь единица работы — целая строка. Расписание задаёт вызов omp_set_schedule выше.
                    #pragma omp for schedule(runtime) reduction(max:diff)
                    for(int i=1;i<n-1;++i)
                        diff=max(diff,row(u.data()+i*n,v.data()+i*n,n));
                }
                // После редукции один поток меняет буферы. Барьер в конце single делает смену видимой для остальных.
                #pragma omp single
                {
                    u.swap(v);
                    r.it=it;r.diff=diff;
                    diff=0;
                }
                if(it%a.k==0 && r.diff<a.eps)break;
            }
        }
    }
    r.grid=move(u);
    r.time=seconds(t);
    return r;
}
Result distributed(const Params& a,int rank){
    Result r;
    MPI_Barrier(MPI_COMM_WORLD);
    auto start=Clock::now();
    int p=a.p,n=a.n;
    vector<int> counts(p),disp(p);
    // Делим только n − 2 внутренние строки. Первую граничную строку в общей сетке пропускаем.
    for(int i=0,offset=n;i<p;++i){
        counts[i]=((n-2)/p+(i<(n-2)%p))*n;
        disp[i]=offset;offset+=counts[i];
    }
    int rows=counts[rank]/n;
    // Сверху и снизу оставляем место для копий крайних строк соседних процессов.
    auto u=initial<double>(a,rows+2,rank==p-1),v=u;
    int up=rank?rank-1:MPI_PROC_NULL;
    int down=rank+1<p?rank+1:MPI_PROC_NULL;
    for(int it=1;it<=a.limit;++it){
        auto t=Clock::now();
        MPI_Request req[4];
        // Метка 1 обозначает передачу вниз, метка 2 — вверх. На краю MPI_PROC_NULL сохраняет границу.
        MPI_Irecv(u.data(),n,MPI_DOUBLE,up,1,MPI_COMM_WORLD,&req[0]);
        MPI_Irecv(u.data()+(rows+1)*n,n,MPI_DOUBLE,down,2,MPI_COMM_WORLD,&req[1]);
        MPI_Isend(u.data()+rows*n,n,MPI_DOUBLE,down,1,MPI_COMM_WORLD,&req[2]);
        MPI_Isend(u.data()+n,n,MPI_DOUBLE,up,2,MPI_COMM_WORLD,&req[3]);
        // Дожидаемся двух приёмов и двух отправок до чтения соседних значений.
        MPI_Waitall(4,req,MPI_STATUSES_IGNORE);
        r.exchange+=seconds(t);
        double diff=0;
        for(int i=1;i<=rows;++i)
            diff=max(diff,row(u.data()+i*n,v.data()+i*n,n));
        u.swap(v);r.it=it;
        if(it%a.k==0 || it==a.limit){
            t=Clock::now();
            // Всем процессам нужен один максимум, иначе часть из них может выйти из цикла до следующего обмена.
            MPI_Allreduce(&diff,&r.diff,1,MPI_DOUBLE,MPI_MAX,MPI_COMM_WORLD);
            r.reduction+=seconds(t);
            if(r.diff<a.eps)break;
        }
    }
    if(!rank)r.grid=initial<double>(a,n,true);
    // Пропускаем верхнюю вспомогательную строку и собираем только собственные строки каждого процесса.
    MPI_Gatherv(u.data()+n,counts[rank],MPI_DOUBLE,r.grid.data(),
                counts.data(),disp.data(),MPI_DOUBLE,0,MPI_COMM_WORLD);
    double total=seconds(start);
    // Время решения определяет самый медленный процесс, включая сборку сетки.
    MPI_Reduce(&total,&r.time,1,MPI_DOUBLE,MPI_MAX,0,MPI_COMM_WORLD);
    return r;
}
int main(int argc,char** argv) try {
    Params a(argc,argv);
    bool mpi=a.method=="mpi";
    int rank=0;
    if(mpi){
        MPI_Init(&argc,&argv);
        MPI_Comm_rank(MPI_COMM_WORLD,&rank);
        MPI_Comm_size(MPI_COMM_WORLD,&a.p);
    }else if(a.method!="seq" && a.method!="omp" && a.method!="dynamic" && a.method!="collapse")
        throw runtime_error("Use seq, omp, dynamic, collapse or mpi");
    vector<Result> results;
    for(int i=0;i<a.runs;++i){
        Result r=mpi?distributed(a,rank):local(a);
        if(!rank){
            saveGrid(a,r,i+1==a.runs);
            results.push_back(move(r));
        }
    }
    if(!rank)report(a,results);
    if(mpi)MPI_Finalize();
} catch(const exception& e){cerr<<e.what()<<endl;return 1;}
