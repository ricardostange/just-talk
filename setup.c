#include "win.h"
#ifndef _WIN32
typedef struct {uint32_t a; U b,c; unsigned char d[8];} GUID;
extern int CoInitializeEx(H,D),CoCreateInstance(const GUID*,H,D,const GUID*,void**);extern void CoUninitialize(void);
extern int SHGetFolderPathW(H,int,H,D,W*);
#endif
#ifndef _WIN32
extern unsigned GetSystemDirectoryW(W*,unsigned);
extern H FindResourceW(H,S,S),LoadResource(H,H),LockResource(H);extern D SizeofResource(H,H);
#endif
#define UNKEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\JustTalk"
#ifdef _WIN32
static bool shortcut_link(S path, S exe) {
    IShellLinkW *link=NULL;
    IPersistFile *file=NULL;
    if(FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))return false;
    HRESULT hr=CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,&IID_IShellLinkW,(void**)&link);
    if(SUCCEEDED(hr))hr=IShellLinkW_SetPath(link,exe);
    if(SUCCEEDED(hr))hr=IShellLinkW_QueryInterface(link,&IID_IPersistFile,(void**)&file);
    if(SUCCEEDED(hr))hr=IPersistFile_Save(file,path,TRUE);
    if(file)IPersistFile_Release(file);
    if(link)IShellLinkW_Release(link);
    CoUninitialize();
    return SUCCEEDED(hr);
}
#else
static const GUID shell={0x21401,0,0,{0xc0,0,0,0,0,0,0,0x46}};
static const GUID link_iid={0x214f9,0,0,{0xc0,0,0,0,0,0,0,0x46}};
static const GUID persist_iid={0x10b,0,0,{0xc0,0,0,0,0,0,0,0x46}};
typedef struct {void **v;} Com;
typedef unsigned (*Release)(Com*);
typedef int (*SetText)(Com*,S);
static bool shortcut_link(S path,S exe){
    bool ok=false;Com *link=0,*persist=0;if(CoInitializeEx(0,2)<0)return false;
    if(CoCreateInstance(&shell,0,1,&link_iid,(void**)&link)>=0){
        if(((SetText)link->v[20])(link,exe)>=0 &&
           ((int(*)(Com*,const GUID*,Com**))link->v[0])(link,&persist_iid,&persist)>=0){
            ok=((int(*)(Com*,S,B))persist->v[6])(persist,path,1)>=0;
            ((Release)persist->v[2])(persist);}
        ((Release)link->v[2])(link);}
    CoUninitialize();return ok;
}
#endif
static bool dir(S path){return CreateDirectoryW(path,0)||GetLastError()==183;}
static bool writefile(S name,const unsigned char*data,D n){
    H f=CreateFileW(name,0x40000000,0,0,2,0x80,0);
    if(f==(H)(IP)-1)return false;D wrote=0;bool ok=WriteFile(f,data,n,&wrote,0)&&wrote==n&&FlushFileBuffers(f);
    CloseHandle(f);return ok;
}
static bool setstr(H reg,S name,S value){return !RegSetValueExW(reg,name,0,1,(const unsigned char*)value,(wcslen(value)+1)*2);}
static const W remove_cmd[]=L"\" -NoProfile -Command \""
    L"Add-Type -AssemblyName System.Windows.Forms; "
    L"if([Windows.Forms.MessageBox]::Show('Remove Just Talk from this account?','Just Talk','YesNo') -ne 'Yes'){exit}; "
    L"$dir=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs\\JustTalk'; "
    L"$app=Join-Path $dir 'JustTalk.exe'; "
    L"try{if([IO.File]::Exists($app)){[IO.File]::Delete($app)}}catch{[Windows.Forms.MessageBox]::Show('Close Just Talk, then uninstall again.');exit 1}; "
    L"[IO.File]::Delete((Join-Path ([Environment]::GetFolderPath('Programs')) 'Just Talk.lnk')); "
    L"if([IO.Directory]::Exists($dir) -and ![IO.Directory]::GetFileSystemEntries($dir).Length){[IO.Directory]::Delete($dir)}; "
    L"[Microsoft.Win32.Registry]::CurrentUser.DeleteSubKeyTree('Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\JustTalk',$false); "
    L"[Microsoft.Win32.Registry]::CurrentUser.DeleteSubKeyTree('Software\\JustTalk',$false)\"";
static bool registration(S exe){
    W cmd[2300]=L"\"";W system[300];
    unsigned n=GetSystemDirectoryW(system,300);if(!n||n>=300)return false;
    wcscat(cmd,system);wcscat(cmd,L"\\WindowsPowerShell\\v1.0\\powershell.exe");wcscat(cmd,remove_cmd);
    REGHANDLE k=0;if(RegCreateKeyExW(HKCU,UNKEY,0,0,0,2,0,&k,0))return false;
    D one=1;bool ok=setstr(k,L"DisplayName",APP)&&setstr(k,L"DisplayVersion",L"1.0.0")&&
       setstr(k,L"DisplayIcon",exe)&&setstr(k,L"UninstallString",cmd)&&
       !RegSetValueExW(k,L"NoModify",0,4,(const unsigned char*)&one,4)&&!RegSetValueExW(k,L"NoRepair",0,4,(const unsigned char*)&one,4);
    RegCloseKey(k);return ok;
}
static int install(bool quiet){
    if(!quiet && MessageBoxW(0,L"Install Just Talk for your Windows account?\n\nSetup adds the app to your Start menu and opens its settings.",L"Just Talk Setup",0x24)!=6)return 0;
    H lock=CreateMutexW(0,0,L"Local\\JustTalk.Setup.v1");if(!lock||GetLastError()==183)return 1;
    if(FindWindowW(CLASSNAME,0)){MessageBoxW(0,L"Close Just Talk before installing this version.",APP,0x30);return 1;}
    W base[600],link[600],exe[660],temp[660];
    if(SHGetFolderPathW(0,0x1c,0,0,base)<0||SHGetFolderPathW(0,2|0x8000,0,0,link)<0)return 1;
    wcscat(base,L"\\Programs");if(!dir(base))return 1;
    wcscat(base,L"\\JustTalk");if(!dir(base))return 1;
    wcscpy(exe,base);wcscat(exe,L"\\JustTalk.exe");wcscpy(temp,exe);wcscat(temp,L".installing");
    wcscat(link,L"\\Just Talk.lnk");bool existed=GetFileAttributesW(exe)!=0xffffffff;
    H self=GetModuleHandleW(0);
    H resource=FindResourceW(self,(S)101,(S)10);
    D size=resource?SizeofResource(self,resource):0;
    const unsigned char *payload=resource?LockResource(LoadResource(self,resource)):NULL;
    if(!payload||!size||!writefile(temp,payload,size)||!MoveFileExW(temp,exe,9)){
        DeleteFileW(temp);return 1;}
    if(!shortcut_link(link,exe)||!registration(exe)){
        if(!existed){DeleteFileW(link);DeleteFileW(exe);RemoveDirectoryW(base);RegDeleteTreeW(HKCU,UNKEY);}return 1;}
    if(!quiet && (IP)ShellExecuteW(0,L"open",exe,0,base,1)<=32)
        MessageBoxW(0,L"Installed. Open Just Talk from the Start menu.",APP,0x40);
    return 0;
}
static bool unattended(void){
    S cmd=(S)GetCommandLineW();bool quoted=false;
    while(*cmd){if(*cmd=='"')quoted=!quoted;else if(!quoted&&*cmd==' ')break;cmd++;}
    while(*cmd==' ')cmd++;
    return !_wcsicmp(cmd,L"/quiet");
}
void start(void){bool quiet=unattended();int result=install(quiet);if(result&&!quiet)MessageBoxW(0,L"Setup could not finish. Close any running copy and check that your account can write to its Programs folder.",L"Just Talk Setup",0x10);ExitProcess(result);}
