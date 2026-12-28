#include <assert.h>
#include <stdio.h>
#include "../compositor.c"

static void compare(UINT w,UINT h) {
    size_t bytes=(size_t)w*h*4;
    uint32_t *src=malloc(bytes),*dst=malloc(bytes);
    int32_t *map=malloc((w+h)*sizeof(*map));
    assert(src && dst && map);
    for(UINT i=0;i<w*h;i++) src[i]=i*2654435761u;
    for(UINT i=0;i<w;i++) map[i]=i/2;
    for(UINT i=0;i<h;i++) map[w+i]=i/2;
    assert(!bf_gpu_zoom(w,h,(BYTE*)src,bytes,map,w+h,(BYTE*)dst,bytes-1));
    for(int pass=0;pass<2;pass++) {
        for(UINT x=0;x<w;x++) map[x]=pass?(int)(w-1-x/2):(int)(x/2);
        assert(bf_gpu_zoom(w,h,(BYTE*)src,bytes,map,w+h,(BYTE*)dst,bytes));
        for(UINT y=0;y<h;y++) for(UINT x=0;x<w;x++)
            assert(dst[y*w+x]==src[map[w+y]*w+map[x]]);
    }
    printf("%ux%u GPU matches CPU\n",w,h);
    free(src); free(dst); free(map);
}

int main(void) {
    assert(SetEnvironmentVariableW(L"LUCRAVEX_COMPOSITOR",L"gpu"));
    compare(127,79);
    compare(1920,1080);
    compare(3840,2160);
    bf_gpu_close();
}
