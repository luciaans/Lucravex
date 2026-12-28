// One WGC session per CLI process. No borrowed Blood buffer survives a call.
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <roapi.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <stdint.h>
#include <tmmintrin.h>
#include <intrin.h>

__attribute__((target("ssse3")))
static void convert_row(uint32_t *dst,const uint32_t *src,int count) {
    const __m128i order=_mm_setr_epi8(2,1,0,3,6,5,4,7,10,9,8,11,14,13,12,15);
    const __m128i alpha=_mm_set1_epi32(0xff000000);
    for(int i=0;i<count;i+=4){
        __m128i p=_mm_loadu_si128((const __m128i*)(src+i));
        _mm_storeu_si128((__m128i*)(dst+i),_mm_or_si128(_mm_shuffle_epi8(p,order),alpha));
    }
}

#define CAP(T) __x_ABI_CWindows_CGraphics_CCapture_C##T
#define RELEASE(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p)=NULL; } } while(0)
#define CHECK(call) do { hr=(call); if(FAILED(hr)) goto done; } while(0)

// The SDK interop interfaces expose C++ declarations only or omit IUnknown in C.
typedef struct Factory Factory;
struct Factory { struct {
    IUnknownVtbl base;
    HRESULT (STDMETHODCALLTYPE *window)(Factory*, HWND, REFIID, void**);
    HRESULT (STDMETHODCALLTYPE *monitor)(Factory*, HMONITOR, REFIID, void**);
} *lpVtbl; };
typedef struct Access Access;
struct Access { struct {
    IUnknownVtbl base;
    HRESULT (STDMETHODCALLTYPE *texture)(Access*, REFIID, void**);
} *lpVtbl; };

static const GUID factory_id={0x3628e81b,0x3cac,0x4c60,{0xb7,0xf4,0x23,0xce,0x0e,0x0c,0x33,0x56}};
static const GUID item_id={0x79c3f95b,0x31f7,0x4ec2,{0xa4,0x64,0x63,0x2e,0xf5,0xd3,0x07,0x60}};
static const GUID pool_id={0x589b103f,0x6bbc,0x5df5,{0xa9,0x91,0x02,0xe2,0x8b,0x3b,0x66,0xd5}};
static const GUID cursor_id={0x2c39ae40,0x7d2e,0x5044,{0x80,0x4e,0x8b,0x67,0x99,0xd4,0xcf,0x9e}};
static const GUID access_id={0xa9b3d012,0x3df2,0x4ee3,{0xb8,0xd1,0x86,0x95,0xf4,0x57,0xd3,0xc1}};
static const GUID close_id={0x30d5a829,0x7fa4,0x4026,{0x83,0xbb,0xd7,0x5b,0xae,0x4e,0xa9,0x9e}};

static CAP(IGraphicsCaptureSession) *session;
static CAP(IDirect3D11CaptureFramePool) *pool;
static CAP(IGraphicsCaptureItem) *item;
static ID3D11Device *device;
static ID3D11DeviceContext *context;
static ID3D11Texture2D *staging;
static struct __x_ABI_CWindows_CGraphics_CSizeInt32 size;
static HWND target;
static HMONITOR monitor;
static RECT bounds;
static DWORD previous;
static int bulk;
static BOOL initialized;

static HRESULT activate(PCWSTR name, REFIID id, void **out) {
    HSTRING str=NULL;
    HRESULT hr=WindowsCreateString(name,lstrlenW(name),&str);
    if (SUCCEEDED(hr)) hr=RoGetActivationFactory(str,id,out);
    WindowsDeleteString(str);
    return hr;
}

static void close_object(IUnknown *obj) {
    __x_ABI_CWindows_CFoundation_CIClosable *c=NULL;
    if (obj && SUCCEEDED(IUnknown_QueryInterface(obj,&close_id,(void**)&c))) {
        c->lpVtbl->Close(c);
        RELEASE(c);
    }
}

void bf_close(void) {
    close_object((IUnknown*)session);
    close_object((IUnknown*)pool);
    RELEASE(session); RELEASE(pool); RELEASE(item);
    RELEASE(staging); RELEASE(context); RELEASE(device);
    if (initialized) RoUninitialize();
    initialized=FALSE;
}

static BOOL CALLBACK pick(HMONITOR m,HDC dc,LPRECT rect,LPARAM index) {
    (void)dc; (void)rect;
    if (--*(uint64_t*)index) return TRUE;
    monitor=m;
    return FALSE;
}

int32_t bf_open(uint64_t window,uint64_t display,int32_t native,int32_t *dims,size_t n) {
    if(n!=2 || initialized || session) return E_INVALIDARG;
    HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);
    if(FAILED(hr) && hr!=RPC_E_CHANGED_MODE) return hr;
    initialized=SUCCEEDED(hr);
    Factory *factory=NULL;
    IDXGIDevice *dxgi=NULL;
    IInspectable *wrapped=NULL;
    CAP(IDirect3D11CaptureFramePoolStatics2) *statics=NULL;
    CAP(IGraphicsCaptureSession2) *cursor=NULL;
    target=(HWND)(uintptr_t)window;
    monitor=NULL;
    previous=0;
    CHECK(activate(L"Windows.Graphics.Capture.GraphicsCaptureItem",&factory_id,(void**)&factory));
    if(target) {
        CHECK(factory->lpVtbl->window(factory,target,&item_id,(void**)&item));
    } else {
        if(display) EnumDisplayMonitors(NULL,NULL,pick,(LPARAM)&display);
        else monitor=MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO info={sizeof(info)};
        if(!monitor || !GetMonitorInfoW(monitor,&info)) {hr=E_INVALIDARG; goto done;}
        bounds=info.rcMonitor;
        CHECK(factory->lpVtbl->monitor(factory,monitor,&item_id,(void**)&item));
    }
    CHECK(item->lpVtbl->get_Size(item,&size));
    if(size.Width<=0 || size.Height<=0 || size.Width>16384 || size.Height>16384) {hr=E_INVALIDARG; goto done;}
    CHECK(D3D11CreateDevice(NULL,D3D_DRIVER_TYPE_HARDWARE,NULL,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        NULL,0,D3D11_SDK_VERSION,&device,NULL,&context));
    CHECK(ID3D11Device_QueryInterface(device,&IID_IDXGIDevice,(void**)&dxgi));
    CHECK(CreateDirect3D11DeviceFromDXGIDevice(dxgi,&wrapped));
    CHECK(activate(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool",&pool_id,(void**)&statics));
    CHECK(statics->lpVtbl->CreateFreeThreaded(statics,(void*)wrapped,DirectXPixelFormat_B8G8R8A8UIntNormalized,3,size,&pool));
    CHECK(pool->lpVtbl->CreateCaptureSession(pool,item,&session));
    CHECK(session->lpVtbl->QueryInterface(session,&cursor_id,(void**)&cursor));
    CHECK(cursor->lpVtbl->put_IsCursorCaptureEnabled(cursor,native!=0));
    D3D11_TEXTURE2D_DESC desc={size.Width,size.Height,1,1,DXGI_FORMAT_B8G8R8A8_UNORM,
        {1,0},D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ,0};
    CHECK(ID3D11Device_CreateTexture2D(device,&desc,NULL,&staging));
    CHECK(session->lpVtbl->StartCapture(session));
    int cpu[4];
    __cpuid(cpu,1);
    // SSSE3 shuffles four BGRA pixels at once. Keep the scalar tail for odd widths.
    bulk=(cpu[2]&(1<<9)) ? size.Width&~3 : 0;
    dims[0]=size.Width; dims[1]=size.Height;
done:
    RELEASE(cursor); RELEASE(statics); RELEASE(wrapped); RELEASE(dxgi); RELEASE(factory);
    if(FAILED(hr)) bf_close();
    return hr;
}

static BOOL down(int key) {return (GetAsyncKeyState(key)&0x8000)!=0;}

static void input(int32_t *event) {
    CURSORINFO ci={sizeof(ci)};
    BOOL visible=GetCursorInfo(&ci) && ci.flags==CURSOR_SHOWING && PtInRect(&bounds,ci.ptScreenPos);
    event[0]=visible?ci.ptScreenPos.x-bounds.left:-1;
    event[1]=visible?ci.ptScreenPos.y-bounds.top:-1;
    if (visible && target && GetAncestor(WindowFromPoint(ci.ptScreenPos),GA_ROOT)!=target) {
        event[0]=event[1]=-1;
        visible=FALSE;
    }
    DWORD keys=visible?(down(VK_LBUTTON) | (down(VK_RBUTTON)<<1)):0;
    HWND active=GetForegroundWindow();
    GUITHREADINFO focus={sizeof(focus)};
    WCHAR cls[64];
    // Fail closed outside known non-text Win32 controls. Never translate characters.
    if(active && (target?active==target:MonitorFromWindow(active,MONITOR_DEFAULTTONULL)==monitor)
        && GetGUIThreadInfo(GetWindowThreadProcessId(active,NULL),&focus)
        && GetClassNameW(focus.hwndFocus,cls,64)
        && (!lstrcmpiW(cls,L"Button") || !lstrcmpiW(cls,L"SysListView32") || !lstrcmpiW(cls,L"SysTreeView32"))) {
        if(down(VK_CONTROL) && !down(VK_MENU) && down('S')) keys|=4;
        if(down(VK_MENU) && !down(VK_CONTROL) && down(VK_LEFT)) keys|=8;
        if(down(VK_RETURN)) keys|=16;
        if(down(VK_ESCAPE)) keys|=32;
    }
    event[2]=keys & ~previous;
    previous=keys;
}

// 0 means no new desktop pixels. The caller retains the previous RGBA frame.
int32_t bf_frame(uint8_t *bytes,size_t count,int32_t *event,size_t n) {
    uint32_t *rgba=(uint32_t*)bytes;
    if(!pool || n!=3 || count!=(size_t)size.Width*size.Height*4) return E_INVALIDARG;
    if(target && (!IsWindow(target) || IsIconic(target) ||
        FAILED(DwmGetWindowAttribute(target,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds))))) return E_HANDLE;
    MONITORINFO mi={sizeof(mi)};
    if(!target && (!GetMonitorInfoW(monitor,&mi) || !EqualRect(&mi.rcMonitor,&bounds))) return E_HANDLE;
    input(event);
    CAP(IDirect3D11CaptureFrame) *frame=NULL;
    __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface *surface=NULL;
    Access *access=NULL;
    ID3D11Texture2D *tex=NULL;
    struct __x_ABI_CWindows_CGraphics_CSizeInt32 actual;
    HRESULT hr=pool->lpVtbl->TryGetNextFrame(pool,&frame);
    if(FAILED(hr) || !frame) return FAILED(hr)?hr:0;
    CHECK(frame->lpVtbl->get_ContentSize(frame,&actual));
    if(actual.Width!=size.Width || actual.Height!=size.Height) {hr=E_BOUNDS; goto done;}
    CHECK(frame->lpVtbl->get_Surface(frame,&surface));
    CHECK(surface->lpVtbl->QueryInterface(surface,&access_id,(void**)&access));
    CHECK(access->lpVtbl->texture(access,&IID_ID3D11Texture2D,(void**)&tex));
    ID3D11DeviceContext_CopyResource(context,(ID3D11Resource*)staging,(ID3D11Resource*)tex);
    D3D11_MAPPED_SUBRESOURCE map;
    CHECK(ID3D11DeviceContext_Map(context,(ID3D11Resource*)staging,0,D3D11_MAP_READ,0,&map));
    for(int y=0;y<size.Height;y++){
        const uint32_t *src=(const uint32_t*)((BYTE*)map.pData+y*map.RowPitch);
        if(bulk) convert_row(rgba+y*size.Width,src,bulk);
        for(int x=bulk;x<size.Width;x++){
            uint32_t p=src[x];
            rgba[y*size.Width+x]=0xff000000|(p&0xff00)|((p>>16)&255)|((p&255)<<16);
        }
    }
    ID3D11DeviceContext_Unmap(context,(ID3D11Resource*)staging,0);
    hr=1;
done:
    RELEASE(tex); RELEASE(access); RELEASE(surface); close_object((IUnknown*)frame); RELEASE(frame);
    return hr;
}

