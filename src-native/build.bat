@echo off
setlocal
cd /d "%~dp0"

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [ERROR] Visual Studio 2022 Community vcvars64.bat not found!
    exit /b 1
)

if not exist obj mkdir obj
if not exist ..\dist mkdir ..\dist

echo [1/6] Compiling resources...
rc.exe /nologo /fo obj\notchly_app.res notchly_app.rc
if errorlevel 1 exit /b 1

set CXXFLAGS=/nologo /c /std:c++20 /EHsc /utf-8 /O2 /MT /W2 /DUNICODE /D_UNICODE

echo [2/6] Compiling notchly_utils.cpp...
cl.exe %CXXFLAGS% /Foobj\notchly_utils.obj notchly_utils.cpp
if errorlevel 1 exit /b 1

echo [3/6] Compiling notchly_dock.cpp...
cl.exe %CXXFLAGS% /Foobj\notchly_dock.obj notchly_dock.cpp
if errorlevel 1 exit /b 1

echo [4/6] Compiling notchly_settings.cpp...
cl.exe %CXXFLAGS% /Foobj\notchly_settings.obj notchly_settings.cpp
if errorlevel 1 exit /b 1

echo [5/6] Compiling notchly_main.cpp...
cl.exe %CXXFLAGS% /Foobj\notchly_main.obj notchly_main.cpp
if errorlevel 1 exit /b 1

echo [6/6] Compiling notchly_island.cpp...
cl.exe %CXXFLAGS% /Foobj\notchly_island.obj notchly_island.cpp
if errorlevel 1 exit /b 1

echo [LINK] Linking ..\dist\Notchly.exe...
link.exe /nologo /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF ^
    /OUT:..\dist\Notchly.exe ^
    obj\notchly_main.obj obj\notchly_island.obj obj\notchly_utils.obj ^
    obj\notchly_dock.obj obj\notchly_settings.obj obj\notchly_app.res ^
    ole32.lib oleaut32.lib shcore.lib d2d1.lib dwrite.lib dwmapi.lib ^
    gdi32.lib user32.lib shell32.lib runtimeobject.lib windowscodecs.lib ^
    setupapi.lib winhttp.lib pdh.lib winmm.lib psapi.lib advapi32.lib
if errorlevel 1 exit /b 1

echo [OK] Built ..\dist\Notchly.exe successfully!
dir ..\dist\Notchly.exe
