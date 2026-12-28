#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <stdint.h>

// SDK MIDL headers declare these IDs without defining them for C.
DEFINE_GUID(CLSID_MMDeviceEnumerator,0xbcde0395,0xe52f,0x467c,0x8e,0x3d,0xc4,0x57,0x92,0x91,0x69,0x2e);
DEFINE_GUID(IID_IMMDeviceEnumerator,0xa95664d2,0x9614,0x4f35,0xa7,0x46,0xde,0x8d,0xb6,0x36,0x17,0xe6);
DEFINE_GUID(IID_IAudioClient,0x1cb9ad4c,0xdbfa,0x4c32,0xb1,0x78,0xc2,0xf5,0x68,0xa7,0x03,0xb2);
DEFINE_GUID(IID_IAudioCaptureClient,0xc8adbd64,0xe71e,0x48a0,0xa4,0xde,0x18,0x5c,0x39,0x5c,0xd3,0x17);

DEFINE_GUID(IID_IAudioRenderClient,0xf294acfc,0x3146,0x4483,0xa7,0xbf,0xad,0xdc,0xa7,0xc2,0x60,0xe2);

typedef struct {
    IAudioClient *client;
    IAudioCaptureClient *capture;
    HANDLE file;
    UINT64 frames;
} Track;

static Track tracks[2];
static UINT64 origin;
static BOOL com;

static UINT64 now100ns(void) {
    LARGE_INTEGER ticks,freq;
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&freq);
    return ticks.QuadPart/freq.QuadPart*10000000ULL+
        ticks.QuadPart%freq.QuadPart*10000000ULL/freq.QuadPart;
}

void bf_audio_close(void) {
    for(int i=0;i<2;i++) {
        Track *t=&tracks[i];
        if(t->client) IAudioClient_Stop(t->client);
        if(t->capture) IAudioCaptureClient_Release(t->capture);
        if(t->client) IAudioClient_Release(t->client);
        if(t->file && t->file!=INVALID_HANDLE_VALUE) CloseHandle(t->file);
        *t=(Track){0};
    }
    if(com) CoUninitialize();
    com=FALSE;
    origin=0;
}

static BOOL endpoint(IAudioClient **client,EDataFlow flow,BOOL loopback,BOOL *initialized) {
    if(!*initialized) {
        HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
        if(FAILED(hr) && hr!=RPC_E_CHANGED_MODE) return 0;
        *initialized=SUCCEEDED(hr);
    }
    IMMDeviceEnumerator *devices=NULL;
    IMMDevice *dev=NULL;
    WAVEFORMATEX fmt={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    DWORD flags=AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if(loopback) flags|=AUDCLNT_STREAMFLAGS_LOOPBACK;
    HRESULT hr=CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&devices);
    if(SUCCEEDED(hr)) hr=IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices,flow,eConsole,&dev);
    if(SUCCEEDED(hr)) hr=IMMDevice_Activate(dev,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)client);
    if(dev) IMMDevice_Release(dev);
    if(devices) IMMDeviceEnumerator_Release(devices);
    return SUCCEEDED(hr) && SUCCEEDED(IAudioClient_Initialize(*client,AUDCLNT_SHAREMODE_SHARED,flags,
        flow==eRender && !loopback?1500000:10000000,0,&fmt,NULL));
}

static IAudioClient *speaker;
static IAudioRenderClient *render;
static BOOL speakerCom;
static UINT32 capacity;

void bf_speaker_close(void) {
    if(speaker) IAudioClient_Stop(speaker);
    if(render) IAudioRenderClient_Release(render);
    if(speaker) IAudioClient_Release(speaker);
    if(speakerCom) CoUninitialize();
    speaker=NULL; render=NULL; speakerCom=FALSE; capacity=0;
}

int32_t bf_speaker_open(void) {
    if(speaker) return 0;
    if(!endpoint(&speaker,eRender,FALSE,&speakerCom) ||
       FAILED(IAudioClient_GetService(speaker,&IID_IAudioRenderClient,(void**)&render)) ||
       FAILED(IAudioClient_GetBufferSize(speaker,&capacity)) || capacity<4800) {
        bf_speaker_close();
        return 0;
    }
    return 1;
}

int32_t bf_speaker_start(void) {
    return speaker && SUCCEEDED(IAudioClient_Start(speaker));
}

int32_t bf_speaker_pending(void) {
    UINT32 queued;
    if(!speaker || FAILED(IAudioClient_GetCurrentPadding(speaker,&queued)) || queued>capacity) return -1;
    return (int32_t)queued;
}

int32_t bf_speaker_write(const BYTE *pcm,size_t len) {
    BYTE *dst;
    if(!render || !pcm || !len || len%4 || len/4>capacity) return 0;
    UINT32 frames=(UINT32)(len/4);
    if(FAILED(IAudioRenderClient_GetBuffer(render,frames,&dst))) return 0;
    memcpy(dst,pcm,len);
    return SUCCEEDED(IAudioRenderClient_ReleaseBuffer(render,frames,0));
}

int32_t bf_audio_open(int32_t system,const char *path,size_t len) {
    WCHAR file[32768]={0};
    if(system<0 || system>1 || !len || len>32767 || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,(int)len,file,32767)) return 0;
    Track *t=&tracks[system];
    if(t->client || !endpoint(&t->client,system?eRender:eCapture,system,&com) ||
       FAILED(IAudioClient_GetService(t->client,&IID_IAudioCaptureClient,(void**)&t->capture))) return 0;
    t->file=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    return t->file!=INVALID_HANDLE_VALUE;
}

static BOOL append(Track *t,const BYTE *bytes,UINT64 frames) {
    static const BYTE silence[16384]={0};
    while(frames) {
        DWORD n=(DWORD)min(frames,4096),written;
        if(!WriteFile(t->file,bytes?bytes:silence,n*4,&written,NULL) || written!=n*4) return FALSE;
        frames-=n;
        t->frames+=n;
        if(bytes) bytes+=n*4;
    }
    return TRUE;
}

// WASAPI packet timestamps and the first video frame share the QPC clock.
int32_t bf_audio_tick(int32_t first) {
    if(first) origin=now100ns();
    for(int i=0;i<2;i++) {
        Track *t=&tracks[i];
        if(!t->capture) continue;
        if(first && FAILED(IAudioClient_Start(t->client))) return 0;
        for(;;) {
            UINT32 frames;
            BYTE *bytes;
            DWORD flags;
            UINT64 stamp;
            HRESULT hr=IAudioCaptureClient_GetBuffer(t->capture,&bytes,&frames,&flags,NULL,&stamp);
            if(hr==AUDCLNT_S_BUFFER_EMPTY) break;
            if(FAILED(hr)) return 0;
            UINT64 pos=t->frames;
            UINT32 lead=0;
            if(!(flags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) && stamp && stamp<=now100ns()+1000000) {
                if(stamp>=origin) pos=(stamp-origin)*48/10000;
                else {
                    lead=(UINT32)min((origin-stamp)*48/10000,frames);
                    pos=0;
                }
            }
            BOOL ok=TRUE;
            if(pos>t->frames+48) ok=append(t,NULL,pos-t->frames);
            UINT32 skip=lead;
            if(t->frames>pos+48) skip+=(UINT32)min(t->frames-pos,frames-lead);
            if(ok) ok=append(t,(flags&AUDCLNT_BUFFERFLAGS_SILENT)?NULL:bytes+skip*4,frames-skip);
            if(FAILED(IAudioCaptureClient_ReleaseBuffer(t->capture,frames)) || !ok) return 0;
        }
    }
    return 1;
}
