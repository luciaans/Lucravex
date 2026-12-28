#include <assert.h>
#include <stdio.h>
#include "../audio.c"
#include "../director.c"
#include "../recorder.c"

// Feed the capture bridge timestamped packets without touching an audio device.
static int packet;
static HRESULT STDMETHODCALLTYPE get_packet(IAudioCaptureClient *self, BYTE **bytes, UINT32 *count,
                                              DWORD *flags, UINT64 *device, UINT64 *stamp) {
    static int32_t data[480];
    static const int offsets[]={-5,15,20,30};
    if(packet==4) return AUDCLNT_S_BUFFER_EMPTY;
    for(int i=0;i<480;i++) data[i]=packet*480+i+1;
    *bytes=(BYTE*)data;
    *count=480;
    *stamp=origin+offsets[packet]*10000;
    *flags=packet==3?AUDCLNT_BUFFERFLAGS_SILENT:0;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE release_packet(IAudioCaptureClient *self, UINT32 count) {
    assert(count==480);
    packet++;
    return S_OK;
}
static void timing(void) {
    IAudioCaptureClientVtbl methods={.GetBuffer=get_packet,.ReleaseBuffer=release_packet};
    IAudioCaptureClient capture={&methods};
    WCHAR dir[MAX_PATH],path[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"bfa",0,path));
    HANDLE f=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_FLAG_DELETE_ON_CLOSE,NULL);
    assert(f!=INVALID_HANDLE_VALUE);
    tracks[0].capture=&capture;
    tracks[0].file=f;
    origin=now100ns();
    assert(bf_audio_tick(0));
    assert(tracks[0].frames==1920);
    int32_t data[1920];
    DWORD size;
    assert(SetFilePointer(f,0,NULL,FILE_BEGIN)==0);
    assert(ReadFile(f,data,sizeof(data),&size,NULL) && size==sizeof(data));
    assert(data[0]==241 && data[239]==480);
    assert(data[240]==0 && data[719]==0 && data[720]==481);
    assert(data[1199]==960 && data[1200]==1201 && data[1439]==1440);
    assert(data[1440]==0 && data[1919]==0);
    tracks[0].capture=NULL;
    bf_audio_close();
}

static void diagnostics(void) {
    HANDLE writer;
    assert(CreatePipe(&errors,&writer,NULL,16384));
    DWORD n;
    assert(WriteFile(writer,"ECONN",5,&n,NULL));
    drain_errors();
    assert(!diagnostic);
    assert(WriteFile(writer,"REFUSED",7,&n,NULL));
    drain_errors();
    assert(diagnostic==-3);
    assert(WriteFile(writer,"STATUS 503",10,&n,NULL));
    drain_errors();
    assert(diagnostic==-4);
    process=GetCurrentProcess();
    assert(bf_ai_poll(NULL,0,1)==-4);
    diagnostic=0;
    assert(bf_ai_poll(NULL,0,1)==-8);
    assert(WriteFile(writer,"model_deprecated",16,&n,NULL));
    assert(bf_ai_poll(NULL,0,1)==-9);
    process=NULL;
    CloseHandle(writer);
    bf_ai_close();
    assert(!diagnostic && !tail[0]);
}

// Opt-in hardware check sends silence to the default playback device.
static void playback(void) {
    BYTE silence[3200]={0};
    for(int pass=0;pass<2;pass++) {
        assert(bf_speaker_open());
        assert(!bf_speaker_write(silence,3));
        for(int i=0;i<4;i++) assert(bf_speaker_write(silence,sizeof(silence)));
        assert(bf_speaker_pending()==3200);
        assert(bf_speaker_start());
        for(int i=0;i<100 && bf_speaker_pending()>0;i++) Sleep(5);
        assert(bf_speaker_pending()==0);
        bf_speaker_close();
        assert(bf_speaker_pending()<0);
    }
    puts("WASAPI output drained twice");
}

int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--playback")) playback();
    WCHAR arg[32768];
    assert(!path_arg("a\0b",3,arg) && !path_arg("a\"b",3,arg));
    assert(!path_arg("x\\",2,arg) && path_arg("a b",3,arg));
    assert(!bf_rec_write(NULL,0) && !bf_rec_close(1));
    assert(valid_model(L"gemini-3.1-flash-lite"));
    assert(valid_model(L"provider/model:1.0"));
    assert(!valid_model(L"--help"));
    assert(!valid_model(L"m\" --tools shell"));
    timing();
    diagnostics();
    puts("WASAPI timing and CLI diagnostics passed");
}
