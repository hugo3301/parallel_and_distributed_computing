// Общий множитель 1/3 сокращается при сравнении яркостей, поэтому складываем каналы без деления.
int intensity(global const uchar* rgb, int i) {
    return rgb[3*i]+rgb[3*i+1]+rgb[3*i+2];
}
kernel void findPeak(global const uchar* src, global int* peak) {
    local int v[256];
    int t=get_local_id(0);
    // Глобальный номер выбирает пиксель, локальный — ячейку в памяти группы.
    v[t]=intensity(src,get_global_id(0));
    barrier(CLK_LOCAL_MEM_FENCE);
    // На каждом шаге сравниваем две половины массива и оставляем максимумы в первой.
    for (int s=128; s>0; s/=2) {
        if (t<s) v[t]=max(v[t],v[t+s]);
        // Все рабочие элементы должны закончить запись до следующего сравнения.
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    // Только один участник группы обновляет общий максимум. Другие группы могут делать это одновременно.
    if (t==0) atomic_max(peak,v[0]);
}
kernel void filterPixels(global uchar* rgb, global const int* peak) {
    int i=get_global_id(0);
    // Сохраняем исходный цвет при равенстве порогу.
    if (10*intensity(rgb,i)<*peak)
        rgb[3*i]=rgb[3*i+1]=rgb[3*i+2]=0;
}
kernel void product(global const char* a, global const char* bt,
                    global int* c, int n) {
    // Глобальные индексы задают элемент C, локальные — позицию в загружаемом фрагменте.
    int i=get_global_id(1), j=get_global_id(0);
    int x=get_local_id(0), y=get_local_id(1);
    // Шаг в 17 элементов сдвигает начало соседних строк B при обращении к банкам локальной памяти.
    local int A[16][16], B[16][17];
    int sum=0;
    for (int k=0;k<n;k+=16) {
        A[y][x]=a[i*n+k+x];
        // j - x даёт начало группы по столбцам. Строка y загружает соответствующую строку BT.
        B[y][x]=bt[(j-x+y)*n+k+x];
        barrier(CLK_LOCAL_MEM_FENCE);
        // Строка x локальной B соответствует столбцу j исходной матрицы.
        for (int t=0;t<16;++t) sum+=A[y][t]*B[x][t];
        // Не перезаписываем фрагменты, пока все участники группы не закончили их читать.
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    c[i*n+j]=sum;
}
