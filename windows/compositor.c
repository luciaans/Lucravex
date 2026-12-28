#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdint.h>

// Independent of WGC. The UI presents through Blood's D3D12 renderer.
// A packed pixel is copied as one integer so the CPU and GPU agree on every channel.
static const char kernel[] =
    "Texture2D<uint> frame:register(t0); Texture2D<uint> axes:register(t1);"
    "RWTexture2D<uint> outputPixels:register(u0);"
    "[numthreads(16,16,1)] void main(uint3 id:SV_DispatchThreadID){"
    "uint w,h; frame.GetDimensions(w,h); if(id.x>=w || id.y>=h)return;"
    "uint x=axes[uint2(id.x,0)], y=axes[uint2(w+id.y,0)];"
    "outputPixels[id.xy]=frame[uint2(x,y)];}";

static ID3D11Device *gpu;
static ID3D11DeviceContext *ctx;
static ID3D11ComputeShader *shader;
static ID3D11Texture2D *input,*axes,*result,*readback;
static ID3D11ShaderResourceView *views[2];
static ID3D11UnorderedAccessView *target;
static UINT width,height;
static BOOL disabled;

#define DROP(p) do { if(p) { IUnknown_Release((IUnknown*)(p)); (p)=NULL; } } while(0)
#define CHECK(call) do { if(FAILED(call)) goto failed; } while(0)
#define RESOURCE(p) ((ID3D11Resource*)(p))

static void release_images(void) {
    if(ctx) ID3D11DeviceContext_ClearState(ctx);
    DROP(views[0]); DROP(views[1]); DROP(target);
    DROP(input); DROP(axes); DROP(result); DROP(readback);
    width=height=0;
}

void bf_gpu_close(void) {
    release_images();
    DROP(shader); DROP(ctx); DROP(gpu);
}

static BOOL initialize(void) {
    D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
    ID3DBlob *code=NULL;
    WCHAR mode[8];
    if(GetEnvironmentVariableW(L"LUCRAVEX_COMPOSITOR",mode,8)!=3 || _wcsicmp(mode,L"gpu")) return FALSE;
    CHECK(D3D11CreateDevice(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,0,&level,1,
                            D3D11_SDK_VERSION,&gpu,NULL,&ctx));
    CHECK(D3DCompile(kernel,sizeof(kernel)-1,NULL,NULL,NULL,"main","cs_5_0",
                     D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,NULL));
    CHECK(ID3D11Device_CreateComputeShader(gpu,ID3D10Blob_GetBufferPointer(code),
          ID3D10Blob_GetBufferSize(code),NULL,&shader));
    DROP(code);
    return TRUE;
failed:
    DROP(code);
    return FALSE;
}

static BOOL images(UINT w,UINT h) {
    release_images();
    D3D11_TEXTURE2D_DESC desc={w,h,1,1,DXGI_FORMAT_R32_UINT,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};
    CHECK(ID3D11Device_CreateTexture2D(gpu,&desc,NULL,&input));
    CHECK(ID3D11Device_CreateShaderResourceView(gpu,RESOURCE(input),NULL,&views[0]));
    desc.Width=w+h; desc.Height=1;
    CHECK(ID3D11Device_CreateTexture2D(gpu,&desc,NULL,&axes));
    CHECK(ID3D11Device_CreateShaderResourceView(gpu,RESOURCE(axes),NULL,&views[1]));
    desc.Width=w; desc.Height=h; desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    CHECK(ID3D11Device_CreateTexture2D(gpu,&desc,NULL,&result));
    CHECK(ID3D11Device_CreateUnorderedAccessView(gpu,RESOURCE(result),NULL,&target));
    desc.BindFlags=0; desc.Usage=D3D11_USAGE_STAGING; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(ID3D11Device_CreateTexture2D(gpu,&desc,NULL,&readback));
    ID3D11DeviceContext_CSSetShader(ctx,shader,NULL,0);
    ID3D11DeviceContext_CSSetShaderResources(ctx,0,2,views);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(ctx,0,1,&target,NULL);
    width=w; height=h;
    return TRUE;
failed:
    return FALSE;
}

int32_t bf_gpu_zoom(uint64_t w,uint64_t h,const BYTE *src,size_t len,
                    const int32_t *map,size_t count,BYTE *dst,size_t cap) {
    if(disabled || !w || !h || w>8192 || h>8192 || !src || !dst || !map ||
       len<w*h*4 || cap!=w*h*4 || count!=w+h) return 0;
    if(!gpu && !initialize()) goto failed;
    if((w!=width || h!=height) && !images((UINT)w,(UINT)h)) goto failed;
    ID3D11DeviceContext_UpdateSubresource(ctx,RESOURCE(input),0,NULL,src,width*4,0);
    ID3D11DeviceContext_UpdateSubresource(ctx,RESOURCE(axes),0,NULL,map,(width+height)*4,0);
    ID3D11DeviceContext_Dispatch(ctx,(width+15)/16,(height+15)/16,1);
    ID3D11DeviceContext_CopyResource(ctx,RESOURCE(readback),RESOURCE(result));
    D3D11_MAPPED_SUBRESOURCE pixels;
    CHECK(ID3D11DeviceContext_Map(ctx,RESOURCE(readback),0,D3D11_MAP_READ,0,&pixels));
    for(UINT y=0;y<height;y++)
        memcpy(dst+y*width*4,(const BYTE*)pixels.pData+y*pixels.RowPitch,width*4);
    ID3D11DeviceContext_Unmap(ctx,RESOURCE(readback),0);
    return 1;
failed:
    bf_gpu_close();
    disabled=TRUE;
    return 0;
}
