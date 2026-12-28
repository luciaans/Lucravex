#include <windows.h>
#include <stdint.h>
#include <stdio.h>

// Keep CLI descendants in one kill-on-close job. Never interpolate the prompt.
static HANDLE job,process,output,errors;
static int diagnostic;
static char tail[64];
static WCHAR cwd[MAX_PATH],config[MAX_PATH];
static DWORD used;
static const WCHAR *programs[]={L"claude.exe",L"opencode.exe",L"codex.exe",L"gemini.exe",L"ollama.exe"};

static BOOL valid_model(const WCHAR *model) {
    if(*model==L'-') return FALSE;
    for(const WCHAR *s=model; *s; ++s) {
        if((*s>=L'a' && *s<=L'z') || (*s>=L'A' && *s<=L'Z') ||
           (*s>=L'0' && *s<=L'9') || wcschr(L"._:/#-",*s)) continue;
        return FALSE;
    }
    return TRUE;
}

// Read only application-specific preferences. Authentication stays with the CLI.
static const WCHAR *names[]={L"claude",L"opencode",L"codex",L"gemini",L"ollama"};
static DWORD preference(const WCHAR *section,const WCHAR *key,WCHAR *value,DWORD size) {
    WCHAR dir[MAX_PATH],ini[MAX_PATH];
    *value=0;
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    if(!n || n>=MAX_PATH || swprintf_s(ini,MAX_PATH,L"%ls\\Lucravex\\providers.ini",dir)<0) return 0;
    return GetPrivateProfileStringW(section,key,L"",value,size,ini);
}
static BOOL preferences(unsigned id,WCHAR *extra,size_t capacity) {
    WCHAR model[160];
    *extra=0;
    if(id>=4) return TRUE;
    DWORD n=preference(L"models",names[id],model,160);
    if(n>=159 || !valid_model(model)) return FALSE;
    if(n && swprintf_s(extra,capacity,L" --model %ls",model)<0) return FALSE;
    return TRUE;
}

static BOOL locate(const WCHAR *file,WCHAR *path) {
    WCHAR paths[32768];
    DWORD n=GetEnvironmentVariableW(L"PATH",paths,32768);
    if(!n || n>=32768) return FALSE;
    n=SearchPathW(paths,file,NULL,MAX_PATH,path,NULL);
    return n && n<MAX_PATH;
}
static BOOL resolve(unsigned id,WCHAR *exe,WCHAR *script) {
    if(id>=5) return FALSE;
    *script=0;
    if(locate(programs[id],exe)) return TRUE;
    const WCHAR *relative[]={NULL,L"node_modules\\@opencode\\cli\\bin\\opencode.exe",
        L"node_modules\\@openai\\codex\\bin\\codex.js",L"node_modules\\@google\\gemini-cli\\bundle\\gemini.js"};
    if(id<1 || id>3) return FALSE;
    WCHAR dir[MAX_PATH];
    if(!locate(id==1?L"opencode.cmd":id==2?L"codex.cmd":L"gemini.cmd",dir)) return FALSE;
    WCHAR *leaf=wcsrchr(dir,L'\\');
    if(!leaf) return FALSE;
    leaf[1]=0;
    if(swprintf_s(script,MAX_PATH,L"%ls%ls",dir,relative[id])<0 || GetFileAttributesW(script)==INVALID_FILE_ATTRIBUTES) return FALSE;
    if(id==1) { wcscpy_s(exe,MAX_PATH,script); *script=0; return TRUE; }
    return locate(L"node.exe",exe);
}
int32_t bf_provider(uint64_t id) {
    WCHAR exe[MAX_PATH],script[MAX_PATH];
    if(id>=5 || !resolve((unsigned)id,exe,script)) return 0;
    WCHAR selected[32];
    preference(L"director",L"preferred",selected,32);
    return !_wcsicmp(selected,names[id])?2:1;
}

void bf_ai_close(void) {
    if(job) CloseHandle(job);
    if(process) { WaitForSingleObject(process,500); CloseHandle(process); }
    if(output) CloseHandle(output);
    if(errors) CloseHandle(errors);
    job=process=output=errors=NULL;
    diagnostic=0;
    SecureZeroMemory(tail,sizeof(tail));
    if(*config) DeleteFileW(config);
    if(*cwd) RemoveDirectoryW(cwd);
    *cwd=*config=0;
    used=0;
}

int32_t bf_ai_start(uint64_t id,const char *json,size_t len) {
    WCHAR exe[MAX_PATH],script[MAX_PATH],line[2048],tmp[MAX_PATH],name[MAX_PATH];
    if(job || len>262144 || id>=5 || !resolve((unsigned)id,exe,script)) return 0;
    WCHAR extra[640];
    if(!preferences((unsigned)id,extra,640)) return 0;
    const WCHAR *args[]={
        L"-p --safe-mode --tools \"\" --strict-mcp-config --no-session-persistence --output-format text",
        L"run --standalone --format default",
        L"exec --ignore-user-config --ephemeral --sandbox read-only --skip-git-repo-check -c features.shell_tool=false",
        L"-p \"Return only the requested JSON\" --output-format text --skip-trust --admin-policy deny.toml",
        L"run llama3.2 --format json"
    };
    if(swprintf_s(line,2048,L"\"%ls\" %ls%ls%ls %ls%ls%ls",exe,*script?L"\"":L"",script,*script?L"\"":L"",args[id],extra,id==2?L" -":L"")<0) return 0;
    DWORD n=GetTempPathW(MAX_PATH,tmp);
    if(!n || n>MAX_PATH-48 || swprintf_s(name,MAX_PATH,L"%lsbf-%lu-%llu",tmp,GetCurrentProcessId(),GetTickCount64())<0 || !CreateDirectoryW(name,NULL)) return 0;
    wcscpy_s(cwd,MAX_PATH,name);
    HANDLE in=NULL,writer=NULL,err=NULL,out=NULL;
    BOOL ok=FALSE;
    SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE};
    if(id==1 || id==3) {
        const char *policy=id==1?"{\"permission\":\"deny\",\"share\":\"disabled\"}":"[[rule]]\ntoolName = \"*\"\ndecision = \"deny\"\npriority = 999\n";
        swprintf_s(config,MAX_PATH,L"%ls\\%ls",cwd,id==1?L"opencode.json":L"deny.toml");
        HANDLE f=CreateFileW(config,GENERIC_WRITE,0,NULL,CREATE_NEW,0,NULL);
        if(f==INVALID_HANDLE_VALUE) goto done;
        BOOL wrote=WriteFile(f,policy,(DWORD)strlen(policy),&n,NULL);
        CloseHandle(f);
        if(!wrote || n!=strlen(policy)) goto done;
    }
    job=CreateJobObjectW(NULL,NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info={0};
    info.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if(!job || !SetInformationJobObject(job,JobObjectExtendedLimitInformation,&info,sizeof(info))) goto done;
    if(!CreatePipe(&in,&writer,&sa,(DWORD)len+4096) || !CreatePipe(&output,&out,&sa,65536)) goto done;
    if(!SetHandleInformation(output,HANDLE_FLAG_INHERIT,0) || !WriteFile(writer,json,(DWORD)len,&n,NULL) || n!=len) goto done;
    CloseHandle(writer); writer=NULL;
    if(!CreatePipe(&errors,&err,&sa,16384) || !SetHandleInformation(errors,HANDLE_FLAG_INHERIT,0)) goto done;
    STARTUPINFOW si={sizeof(si)};
    si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=in; si.hStdOutput=out; si.hStdError=err;
    PROCESS_INFORMATION pi={0};
    if(!CreateProcessW(exe,line,NULL,NULL,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,NULL,cwd,&si,&pi)) goto done;
    process=pi.hProcess;
    ok=AssignProcessToJobObject(job,process) && ResumeThread(pi.hThread)!= (DWORD)-1;
    if(!ok) TerminateProcess(process,1);
    CloseHandle(pi.hThread);
done:
    if(in) CloseHandle(in);
    if(writer) CloseHandle(writer);
    if(err && err!=INVALID_HANDLE_VALUE) CloseHandle(err);
    if(out) CloseHandle(out);
    if(!ok) bf_ai_close();
    return ok;
}

// Drain stderr separately. Keep only a category and a short overlap for split messages.
static BOOL drain_errors(void) {
    char text[8192+sizeof(tail)];
    DWORD pending=0,n=0;
    if(!PeekNamedPipe(errors,NULL,0,NULL,&pending,NULL) || !pending) return FALSE;
    size_t prefix=strlen(tail);
    memcpy(text,tail,prefix);
    if(!ReadFile(errors,text+prefix,min(pending,8192),&n,NULL) || !n) return FALSE;
    for(size_t i=prefix;i<prefix+n;i++) {
        unsigned char c=text[i];
        if(c>='A' && c<='Z') text[i]=c+32;
        if(!c) text[i]=' ';
    }
    size_t size=prefix+n;
    text[size]=0;
    if(strstr(text,"econnrefused") || strstr(text,"connection error") || strstr(text,"enotfound")) diagnostic=-3;
    if(strstr(text,"status 503") || strstr(text,"service unavailable")) diagnostic=-4;
    if(strstr(text,"unauthorized") || strstr(text,"not logged in") || strstr(text,"please log in")) diagnostic=-5;
    if(strstr(text,"usage limit reached") || strstr(text,"rate limit exceeded") || strstr(text,"status 429")) diagnostic=-6;
    if(strstr(text,"unknown option") || strstr(text,"unknown argument")) diagnostic=-7;
    if(strstr(text,"model is not supported") || strstr(text,"model not found") || strstr(text,"modelnotfound") ||
       strstr(text,"model unavailable") || strstr(text,"model_deprecated") || strstr(text,"has been deprecated")) diagnostic=-9;
    size_t keep=min(sizeof(tail)-1,size);
    memcpy(tail,text+size-keep,keep+1);
    SecureZeroMemory(text,sizeof(text));
    return pending>n;
}

int32_t bf_ai_poll(BYTE *data,size_t cap,int32_t expired) {
    DWORD available=0,n=0,code=0;
    if(!process || used>cap) return -1;
    BOOL exited=WaitForSingleObject(process,0)==WAIT_OBJECT_0;
    BOOL more=drain_errors();
    if(expired) return diagnostic?diagnostic:-8;
    if(!PeekNamedPipe(output,NULL,0,NULL,&available,NULL) && GetLastError()!=ERROR_BROKEN_PIPE) return -1;
    if(available>cap-used) return -2;
    if(available) {
        if(!ReadFile(output,data+used,available,&n,NULL)) return -1;
        used+=n;
        return 0;
    }
    if(!exited || more) return 0;
    if(!GetExitCodeProcess(process,&code) || code || !used) return diagnostic?diagnostic:-1;
    return (int32_t)used;
}
