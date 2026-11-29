// CPU whisper.cpp subprocess for Windows. Static command arguments and Unicode Win32 paths.
static bool whisper_paths(WhisperPaths *paths){
    W *folder=paths->folder;
    D n=GetModuleFileNameW(0,folder,LOCAL_PATH);
    if(!n||n>=LOCAL_PATH)return false;
    while(n&&folder[n-1]!=L'\\')n--;
    if(!n||n+wcslen(L"whisper\\ggml-small-q8_0.bin")>=LOCAL_PATH)return false;
    wcscpy(folder+n,L"whisper");
    wcscpy(paths->cli,folder);wcscat(paths->cli,L"\\whisper-cli.exe");
    W model[LOCAL_PATH];wcscpy(model,folder);wcscat(model,L"\\ggml-small-q8_0.bin");
    D exe=GetFileAttributesW(paths->cli),weights=GetFileAttributesW(model);
    return exe!=INVALID_FILE_ATTRIBUTES&&weights!=INVALID_FILE_ATTRIBUTES&&
           !(exe&FILE_ATTRIBUTE_DIRECTORY)&&!(weights&FILE_ATTRIBUTE_DIRECTORY);
}

static H whisper_temp(SECURITY_ATTRIBUTES *inherit){
    W folder[LOCAL_PATH], file[LOCAL_PATH];
    D n=GetTempPathW(LOCAL_PATH,folder);
    if(!n||n>=LOCAL_PATH-14||!GetTempFileNameW(folder,L"jtw",0,file))return INVALID_HANDLE_VALUE;
    H h=CreateFileW(file,GENERIC_READ|GENERIC_WRITE,0,inherit,OPEN_EXISTING,
                    FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,0);
    if(h==INVALID_HANDLE_VALUE)DeleteFileW(file);
    return h;
}

static bool whisper_decode(Session *s,const Phrase *phrase,Buf *text){
    SECURITY_ATTRIBUTES inherit={.nLength=sizeof inherit,.bInheritHandle=TRUE};
    H input=whisper_temp(&inherit), output=whisper_temp(&inherit), errors=whisper_temp(&inherit);
    D size=(D)phrase->len,wrote=0;
    // Cue and dictation both use 44-byte, little-endian PCM WAV headers.
    Cue header={"RIFF",36+size,"WAVEfmt ",16,1,1,RATE,2*RATE,2,16,"data",size,{0}};
    bool ok=input!=INVALID_HANDLE_VALUE&&output!=INVALID_HANDLE_VALUE&&errors!=INVALID_HANDLE_VALUE&&
        WriteFile(input,&header,44,&wrote,0)&&wrote==44&&WriteFile(input,phrase->data,size,&wrote,0)&&wrote==size&&
        SetFilePointer(input,0,0,FILE_BEGIN)==0;
    STARTUPINFOW si={.cb=sizeof si,.dwFlags=STARTF_USESTDHANDLES,.hStdInput=input,.hStdOutput=output,.hStdError=errors};
    PROCESS_INFORMATION child;
    // Pass the detected language once known so whisper.cpp skips its extra encoder pass.
    W args[LOCAL_PATH];wcscpy(args,L"whisper-cli.exe -ng -nt -l ");
    wcscat(args,s->local->language);
    wcscat(args,L" -m ggml-small-q8_0.bin -of unused -f -");
    if(ok)ok=CreateProcessW(s->local->paths.cli,args,0,0,TRUE,CREATE_NO_WINDOW,0,s->local->paths.folder,&si,&child);
    if(ok){
        CloseHandle(child.hThread);
        uint64_t started=GetTickCount64();D waited,exit_code=1;
        while((waited=WaitForSingleObject(child.hProcess,50))==WAIT_TIMEOUT){
            if(local_canceled(s)||GetTickCount64()-started>=90000)break;
        }
        if(waited!=WAIT_OBJECT_0){TerminateProcess(child.hProcess,1);WaitForSingleObject(child.hProcess,INFINITE);}
        else GetExitCodeProcess(child.hProcess,&exit_code);
        CloseHandle(child.hProcess);
        ok=exit_code==0&&SetFilePointer(output,0,0,FILE_BEGIN)==0;
        char chunk[4096];
        while(ok){
            D n=0;
            if(!ReadFile(output,chunk,sizeof chunk,&n,0)){ok=false;break;}
            if(!n)break;
            ok=text->n+n<=65536&&add(text,chunk,n);
        }
        if(exit_code==0&&!wcscmp(s->local->language,L"auto")&&phrase->len>=2*RATE*2&&
           SetFilePointer(errors,0,0,FILE_BEGIN)==0){
            char log[4096],code[8];D n=0;double probability=0;
            if(ReadFile(errors,log,sizeof log-1,&n,0)&&n){
                log[n]=0;
                // A short or uncertain first phrase keeps detecting until confident.
                if(parse_language(log,code,sizeof code,&probability)&&probability>=0.5){
                    W *out=s->local->language;
                    for(int i=0;code[i];i++)*out++=(W)(unsigned char)code[i];
                    *out=0;
                }
            }
        }
    }
    if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
    if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);
    if(errors!=INVALID_HANDLE_VALUE)CloseHandle(errors);
    return ok;
}
