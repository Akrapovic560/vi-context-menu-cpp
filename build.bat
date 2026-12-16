@echo off
rem Builds with Visual Studio 2022 (MSVC) and CMake. Output: build\vi_context_menu.dll and build\VIContextMenuLauncher.exe
rem Optional argument: a target name (vi_context_menu, VIContextMenuLauncher, ui_shot).
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release || exit /b 1
if "%1"=="" (cmake --build build) else (cmake --build build --target %1)
