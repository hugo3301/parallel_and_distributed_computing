int intensity(global const uchar* rgb, int i) {
    return rgb[3*i]+rgb[3*i+1]+rgb[3*i+2];
}
kernel void findPeak(global const uchar* src, global int* peak) {
    local int v[256];
    int t=get_local_id(0);
    v[t]=intensity(src,get_global_id(0));
    barrier(CLK_LOCAL_MEM_FENCE);
    for (int s=128; s>0; s/=2) {
        if (t<s) v[t]=max(v[t],v[t+s]);
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    if (t==0) atomic_max(peak,v[0]);
}
kernel void filterPixels(global uchar* rgb, global const int* peak) {
    int i=get_global_id(0);
    if (10*intensity(rgb,i)<*peak)
        rgb[3*i]=rgb[3*i+1]=rgb[3*i+2]=0;
}
kernel void product(global const char* a, global const char* bt,
                    global int* c, int n) {
    int i=get_global_id(1), j=get_global_id(0);
    int x=get_local_id(0), y=get_local_id(1);
    local int A[16][16], B[16][17];
    int sum=0;
    for (int k=0;k<n;k+=16) {
        A[y][x]=a[i*n+k+x];
        B[y][x]=bt[(j-x+y)*n+k+x];
        barrier(CLK_LOCAL_MEM_FENCE);
        for (int t=0;t<16;++t) sum+=A[y][t]*B[x][t];
        barrier(CLK_LOCAL_MEM_FENCE);
    }
    c[i*n+j]=sum;
}
