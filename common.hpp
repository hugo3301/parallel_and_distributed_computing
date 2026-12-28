#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
using Clock=chrono::steady_clock;
inline double seconds(Clock::time_point t){
    return chrono::duration<double>(Clock::now()-t).count();
}
struct Params {
    // n — сторона сетки, p — число исполнителей, k — интервал проверки сходимости.
    string method;
    int n=128,p=1,runs=10,limit=10000,k=1;
    double eps=.001,hot=100;
    Params(int argc,char** argv){
        if(argc<2) throw runtime_error("method N p runs eps limit hot K");
        method=argv[1];
        if(argc>2)n=stoi(argv[2]);
        if(argc>3)p=stoi(argv[3]);
        if(argc>4)runs=stoi(argv[4]);
        if(argc>5)eps=stod(argv[5]);
        if(argc>6)limit=stoi(argv[6]);
        if(argc>7)hot=stod(argv[7]);
        if(argc>8)k=stoi(argv[8]);
        if(n<128||n>4096||p<1||p>n-2||runs<1||runs>10||!(eps>=.0001&&eps<=.01)
            ||limit<1000||limit>100000||!(hot>=10&&hot<=100)||k<1||k>limit)
            throw runtime_error("Parameter out of range");
    }
};
// В MPI rows включает две дополнительные строки для обмена с соседями.
template<class T> vector<T> initial(const Params& a,int rows,bool bottom){
    vector<T> u(rows*a.n,0);
    // Горячая граница принадлежит только последней полосе. Остальные узлы вначале нулевые.
    if(bottom) fill(u.end()-a.n,u.end(),T(a.hot));
    return u;
}
struct Result{
    int it=0;
    double diff=0,time=0,exchange=0,reduction=0;
    vector<double> grid;
};
inline double average(vector<double> v){
    sort(v.begin(),v.end());
    // Для десяти запусков отбрасываем крайние времена и усредняем оставшиеся восемь.
    int skip=v.size()>2;
    double s=0;
    for(int i=skip;i<int(v.size())-skip;++i)s+=v[i];
    return s/(v.size()-2*skip);
}
// Для компактного вывода выбираем узлы по всей сетке, включая границы.
template<class T> void preview(const vector<T>& u,int n){
    for(int i=0;i<6;++i){
        for(int j=0;j<9;++j)cout<<setw(7)<<fixed<<setprecision(2)<<u[(i*(n-1)/5)*n+j*(n-1)/8];
        cout<<endl;
    }
}
// Каждая строка CSV соответствует одному запуску. Время обмена и редукции заполняет MPI.
inline void report(const Params& a,const vector<Result>& runs){
    string id=a.method+"_"+to_string(a.n)+"_"+to_string(a.p)+"_"+to_string(a.k);
    ofstream csv(id+".csv");
    csv.exceptions(ios::failbit|ios::badbit);
    csv<<"run,it,diff,seconds,exchange,reduction,center\n";
    vector<double> times;
    cout<<id<<endl;
    for(const auto& r:runs){
        times.push_back(r.time);
        for(ostream* o:vector<ostream*>{&csv,&cout})
            *o<<defaultfloat<<setprecision(10)<<times.size()<<","<<r.it<<","<<r.diff<<","
              <<r.time<<","<<r.exchange<<","<<r.reduction<<","<<r.grid[0]<<endl;
    }
    cout<<"mean="<<average(times)<<" s"<<endl;
}
// Полное поле последнего запуска сохраняем для проверки, в журнале оставляем температуру в центре.
inline void saveGrid(const Params& a,Result& r,bool last){
    int n=a.n;
    if(last){
        cout<<"Initial"<<endl;preview(initial<double>(a,n,true),n);
        cout<<"Final"<<endl;preview(r.grid,n);
        string name=a.method+"_"+to_string(n)+"_"+to_string(a.p)+"_"+to_string(a.k)+".bin";
        ofstream f(name,ios::binary);
        if(!f.write((char*)r.grid.data(),r.grid.size()*sizeof(double)))throw runtime_error("grid output");
    }
    double center=r.grid[(n/2)*n+n/2];
    r.grid=vector<double>{center};
}
