#define COBJMACROS
#include <windows.h>
#include <wincodec.h>
#include <stdint.h>
#include <stdio.h>
#include <io.h>
#include <fcntl.h>

// DirectWrite requires an absolute path, including when launched from a .bf file.
int32_t bf_font_path(int32_t slot,BYTE *out,size_t cap) {
    static const WCHAR *names[]={L"Regular",L"Medium",L"SemiBold"};
    WCHAR path[1024];
    if(slot<0 || slot>2 || !out || cap>INT_MAX) return 0;
    DWORD n=GetModuleFileNameW(NULL,path,1024);
    if(!n || n>=1024) return 0;
    WCHAR *base=wcsrchr(path,L'\\');
    if(!base || swprintf_s(base,1024-(base-path),L"\\docs\\fonts\\Inter-%ls.ttf",names[slot])<0) return 0;
    return WideCharToMultiByte(CP_UTF8,0,path,(int)wcslen(path),(char*)out,(int)cap,NULL,NULL);
}

typedef struct { HWND handles[128]; unsigned count; } Windows;
static Windows sources;
static BOOL CALLBACK collect(HWND w, LPARAM unused) {
    DWORD pid=0;
    GetWindowThreadProcessId(w,&pid);
    if(pid!=GetCurrentProcessId() && IsWindowVisible(w) && !IsIconic(w) &&
       !GetWindow(w,GW_OWNER) && GetWindowTextLengthW(w)>0 &&
       !(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))
        sources.handles[sources.count++]=w;
    return sources.count<128;
}

uint64_t bf_sources(void) {
    sources.count=0;
    EnumWindows(collect,0);
    return sources.count;
}
uint64_t bf_monitors(void) {return GetSystemMetrics(SM_CMONITORS);}
uint64_t bf_title(uint64_t i, char *out, size_t cap) {
    WCHAR title[256];
    if(i>=sources.count || !cap || cap>4096) return 0;
    HWND w=sources.handles[i];
    if(!GetWindowTextW(w,title,256) ||
       !WideCharToMultiByte(CP_UTF8,0,title,-1,out,(int)cap,NULL,NULL)) return 0;
    return (uintptr_t)w;
}

// WIC decodes local images without starting an encoder or using the network.
int32_t bf_bitmap(const char *name,size_t len,BYTE *out,size_t cap,int32_t side) {
    WCHAR path[32768];
    if(side<1 || side>1024 || cap!=side*side*4 || len>32767) return 0;
    if(len==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32740 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,20,L"docs\\logo.png");
    } else if(len==4 && memcmp(name,"home",4)==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32730 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,24,L"docs\\home-art.png");
    } else if(len==4 && memcmp(name,"hero",4)==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32730 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,24,L"docs\\home-hero.png");
    } else if(len==5 && memcmp(name,"card2",5)==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32730 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,28,L"docs\\home-card2.png");
    } else if(len==5 && memcmp(name,"card3",5)==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32730 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,28,L"docs\\home-card3.png");
    } else if(len==3 && memcmp(name,"rec",3)==0) {
        DWORD n=GetModuleFileNameW(NULL,path,32768);
        if(!n || n>32730 || !wcsrchr(path,L'\\')) return 0;
        wcscpy_s(wcsrchr(path,L'\\')+1,28,L"docs\\recorder-art.png");
    } else {
        int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,(int)len,path,32767);
        if(!n) return 0;
        path[n]=0;
    }
    HRESULT com=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    IWICImagingFactory *f=NULL;
    IWICBitmapDecoder *d=NULL;
    IWICBitmapFrameDecode *frame=NULL;
    IWICBitmapScaler *s=NULL;
    IWICFormatConverter *c=NULL;
    UINT w,h;
    int ok=0;
    if(SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void**)&f)) &&
       SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(f,path,NULL,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&d)) &&
       SUCCEEDED(IWICBitmapDecoder_GetFrame(d,0,&frame)) &&
       SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame,&w,&h)) && w && h && (uint64_t)w*h<=64000000 &&
       SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(f,&s)) &&
       SUCCEEDED(IWICImagingFactory_CreateFormatConverter(f,&c))) {
        UINT width=w>=h?side:max(1,side*w/h), height=h>=w?side:max(1,side*h/w);
        UINT offset=((side-height)/2*side+(side-width)/2)*4;
        ok=SUCCEEDED(IWICBitmapScaler_Initialize(s,(IWICBitmapSource*)frame,width,height,WICBitmapInterpolationModeFant)) &&
           SUCCEEDED(IWICFormatConverter_Initialize(c,(IWICBitmapSource*)s,&GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom)) &&
           SUCCEEDED(IWICFormatConverter_CopyPixels(c,NULL,side*4,(UINT)cap-offset,out+offset));
    }
    if(c) IWICFormatConverter_Release(c);
    if(s) IWICBitmapScaler_Release(s);
    if(frame) IWICBitmapFrameDecode_Release(frame);
    if(d) IWICBitmapDecoder_Release(d);
    if(f) IWICImagingFactory_Release(f);
    if(SUCCEEDED(com)) CoUninitialize();
    return ok;
}
#include <commdlg.h>
int32_t bf_dialog(int32_t kind,char *path,size_t cap) {
    WCHAR buf[32768]={0};
    const WCHAR *filters[]={L"Lucravex & Video (*.bf, *.mp4, *.mkv, *.mov, *.webm)\0*.bf;*.mp4;*.mkv;*.mov;*.webm\0Lucravex Projects (*.bf)\0*.bf\0Video Files (*.mp4, *.mkv, *.mov, *.webm)\0*.mp4;*.mkv;*.mov;*.webm\0",L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0",L"Lucravex\0*.bf\0",L"MP4\0*.mp4\0",L"GIF\0*.gif\0"};
    const WCHAR *ext[]={NULL,NULL,L"bf",L"mp4",L"gif"};
    if(kind<0 || kind>4 || cap>131072) return -1;
    OPENFILENAMEW ofn={sizeof(ofn)};
    ofn.hwndOwner=GetActiveWindow();
    ofn.lpstrFilter=filters[kind];
    ofn.lpstrDefExt=ext[kind];
    ofn.lpstrFile=buf;
    ofn.nMaxFile=32768;
    ofn.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_EXPLORER|(kind<2?OFN_FILEMUSTEXIST:0);
    if(!(kind<2?GetOpenFileNameW(&ofn):GetSaveFileNameW(&ofn))) return CommDlgExtendedError()?-1:0;
    return WideCharToMultiByte(CP_UTF8,0,buf,lstrlenW(buf),path,(int)cap,NULL,NULL);
}

void bf_hud(BYTE *rgba,size_t n,uint64_t w,uint64_t h,int flags,uint64_t age,const char *label,size_t len) {
    if(!w || !h || w>8192 || h>8192 || n!=w*h*4 || age>1200) return;
    const WCHAR *text=(flags&4)?L"Ctrl + S":(flags&8)?L"Alt + Left":(flags&16)?L"Enter":L"Esc";
    int width=(int)min(240,max(w,h)/6), height=width/3;
    WCHAR buf[65]={0};
    if(len) {
        if(len>64 || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,label,(int)len,buf,64)) return;
        text=buf;
        width=(int)w*3/4;
    }
    if(height<6 || width+12>w || height+12>h) return;
    HDC dc=CreateCompatibleDC(NULL);
    if(!dc) return;
    HFONT font=CreateFontW(-height/2,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
    if(!font){DeleteDC(dc);return;}
    HGDIOBJ oldFont=SelectObject(dc,font);
    SIZE extent;
    if(len && GetTextExtentPoint32W(dc,text,lstrlenW(text),&extent))
        width=min(width,extent.cx+height);
    BITMAPINFO info={0};
    info.bmiHeader=(BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
    BYTE *bits=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    if(!bitmap){SelectObject(dc,oldFont);DeleteObject(font);DeleteDC(dc);return;}
    HGDIOBJ old=SelectObject(dc,bitmap);
    int padding=len?min(width/5,height/3):0;
    RECT rect={padding,0,width-padding,height};
    PatBlt(dc,0,0,width,height,BLACKNESS);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(230,230,230));
    DrawTextW(dc,text,-1,&rect,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    GdiFlush();
    int alpha=(int)min(150,min(age,1200-age))*240/150;
    for(int y=0;y<height;y++) for(int x=0;x<width;x++) {
        int dx=max(0,abs(x-width/2)-(width-height)/2), dy=y-height/2;
        if(dx*dx+dy*dy>height*height/4) continue;
        BYTE *p=rgba+4*(((len?12:h-height-12)+y)*w+(len?(w-width)/2:12)+x);
        for(int i=0;i<3;i++) p[i]=(p[i]*(255-alpha)+(18+bits[4*(y*width+x)])*alpha)/255;
    }
    SelectObject(dc,oldFont); SelectObject(dc,old);
    DeleteObject(font); DeleteObject(bitmap); DeleteDC(dc);
}

static int bf_stdio_bin = 0;
int32_t bf_stdin_line(char *out, size_t cap) {
    if(!out || cap < 2 || cap > 1048576) return -1;
    if(!bf_stdio_bin) {
        _setmode(_fileno(stdin), _O_BINARY);
        _setmode(_fileno(stdout), _O_BINARY);
        bf_stdio_bin = 1;
    }
    if(!fgets(out, (int)cap, stdin)) return -1;
    size_t n = strlen(out);
    while(n > 0 && (out[n-1] == '\n' || out[n-1] == '\r')) n--;
    out[n] = 0;
    if(n >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF) {
        memmove(out, out + 3, n - 2);
        n -= 3;
    }
    return (int32_t)n;
}

int32_t bf_stdout_line(const char *data, size_t len) {
    if(!bf_stdio_bin) {
        _setmode(_fileno(stdin), _O_BINARY);
        _setmode(_fileno(stdout), _O_BINARY);
        bf_stdio_bin = 1;
    }
    if(len > 0 && fwrite(data, 1, len, stdout) != len) return 0;
    if(fputc('\n', stdout) == EOF) return 0;
    fflush(stdout);
    return 1;
}

static HANDLE mcp_mutex = NULL;
void bf_mcp_online(void) {
    if (!mcp_mutex) mcp_mutex = CreateMutexW(NULL, FALSE, L"Local\\LucravexMcpOnline");
}
int32_t bf_mcp_status(void) {
    HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\LucravexMcpOnline");
    if (h) { CloseHandle(h); return 1; }
    return 0;
}

