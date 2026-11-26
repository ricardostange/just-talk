$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $target = & gcc -dumpmachine
    if ($target -notlike 'x86_64-w64-mingw32*') {
        throw 'Install the x64 MinGW-w64 toolchain and add its bin directory to PATH.'
    }
    New-Item -ItemType Directory -Force out | Out-Null
    $flags = @('-std=c11','-Os','-Wall','-D_WIN32_WINNT=0x0a00','-mwindows','-static-libgcc','-Wl,--nxcompat,--dynamicbase')
    & windres -I . -I assets assets/app.rc out/app-res.o
    if ($LASTEXITCODE) { throw 'Application resources failed to compile.' }
    & gcc @flags app.c entry.c out/app-res.o -o out/JustTalk.exe -lwinhttp -lwinmm -lcrypt32 -ladvapi32 -lgdi32 -luser32
    if ($LASTEXITCODE) { throw 'Application failed to build.' }
    & windres -I . -I assets assets/setup.rc out/setup-res.o
    if ($LASTEXITCODE) { throw 'Installer resources failed to compile.' }
    & gcc @flags setup.c entry.c out/setup-res.o -o out/JustTalkSetup.exe -lole32 -lshell32 -luuid -ladvapi32 -luser32
    if ($LASTEXITCODE) { throw 'Installer failed to build.' }
} finally {
    Pop-Location
}
