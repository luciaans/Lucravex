#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// One synchronous frame per write. Blood 0.0.23 splits stdin into small IOCP writes.
static HANDLE sink, encoder;
static DWORD frame_bytes;

static BOOL path_arg(const char *s,size_t n,WCHAR *dst){
    if(!n || n>=32768 || memchr(s,0,n) || memchr(s,'"',n)) return FALSE;
    int len=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,(int)n,dst,32767);
    dst[len]=0;
    return len && dst[len-1]!=L'\\';
}

int32_t bf_rec_open(const char *exe,size_t ne,const char *file,size_t nf,uint64_t w,uint64_t h,uint64_t fps){
    static WCHAR name[32768], output[32768], line[32768];
    if(encoder || !w || !h || w>16384 || h>16384 || (fps!=30 && fps!=60) ||
       !path_arg(exe,ne,name) || !path_arg(file,nf,output)) return 0;
    if(_snwprintf_s(line,32768,_TRUNCATE,
        L"\"%ls\" -nostdin -v error -n -f rawvideo -pix_fmt rgba -video_size %llux%llu -framerate %llu "
        L"-i pipe:0 -an -c:v libx264rgb -preset ultrafast -crf 0 \"file:%ls\"",name,w,h,fps,output)<0) return 0;

    SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE};
    HANDLE input=NULL, writer=NULL;
    HANDLE log=NULL;
    HANDLE self=GetCurrentProcess();
    if(!DuplicateHandle(self,GetStdHandle(STD_ERROR_HANDLE),self,&log,0,TRUE,DUPLICATE_SAME_ACCESS))
        log=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,NULL);
    if(log==INVALID_HANDLE_VALUE) return 0;
    STARTUPINFOEXW si={0};
    PROCESS_INFORMATION pi={0};
    SIZE_T len=0;
    InitializeProcThreadAttributeList(NULL,1,0,&len);
    si.lpAttributeList=HeapAlloc(GetProcessHeap(),0,len);
    if(!si.lpAttributeList || !InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&len)) goto done;
    if(!CreatePipe(&input,&writer,&sa,1024*1024) || !SetHandleInformation(writer,HANDLE_FLAG_INHERIT,0)) goto release;
    HANDLE inherit[]={input,log};
    if(!UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherit,sizeof(inherit),NULL,NULL)) goto release;
    si.StartupInfo.cb=sizeof(si);
    si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=input;
    si.StartupInfo.hStdOutput=si.StartupInfo.hStdError=log;
    if(CreateProcessW(NULL,line,NULL,NULL,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,NULL,NULL,&si.StartupInfo,&pi)){
        CloseHandle(pi.hThread);
        encoder=pi.hProcess;
        sink=writer;
        writer=NULL;
        frame_bytes=(DWORD)(w*h*4);
    }
release:
    DeleteProcThreadAttributeList(si.lpAttributeList);
done:
    if(si.lpAttributeList) HeapFree(GetProcessHeap(),0,si.lpAttributeList);
    if(input) CloseHandle(input);
    if(writer) CloseHandle(writer);
    CloseHandle(log);
    return encoder!=NULL;
}

int32_t bf_rec_write(const BYTE *pixels,size_t n){
    DWORD written;
    return sink && n==frame_bytes && WriteFile(sink,pixels,frame_bytes,&written,NULL) && written==frame_bytes;
}

int32_t bf_rec_close(int32_t aborting){
    if(!encoder) return 0;
    CloseHandle(sink);
    DWORD code=1;
    if(aborting || WaitForSingleObject(encoder,30000)!=WAIT_OBJECT_0){
        TerminateProcess(encoder,1);
        WaitForSingleObject(encoder,5000);
    } else GetExitCodeProcess(encoder,&code);
    CloseHandle(encoder);
    encoder=sink=NULL;
    return code==0;
}
