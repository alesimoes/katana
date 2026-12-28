@echo off
rem Compila o katana com o clang-cl das Build Tools (AVX2; threads proprias, sem OpenMP).
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
rem O codigo usa extensoes GNU (expressao em bloco, __thread, __attribute__): o cl nao compila, o clang-cl sim.
rem Componente do Visual Studio: "C++ Clang Compiler for Windows".
set "CLANGCL=%VCINSTALLDIR%Tools\Llvm\x64\bin\clang-cl.exe"
if not exist "%CLANGCL%" for %%I in (clang-cl.exe) do set "CLANGCL=%%~$PATH:I"
if not exist "%CLANGCL%" (
    echo build.bat: clang-cl nao encontrado; instale "C++ Clang Compiler for Windows" nas Build Tools.
    exit /b 1
)
rem a lista dos modulos (docs/modules.md); o sh vem com o Git for Windows
sh tools/genmodules.sh || exit /b 1
"%CLANGCL%" /nologo /O2 /arch:AVX2 /fp:fast /W3 /D_CRT_NONSTDC_NO_WARNINGS /I . /I src /I vk/include src\katana.c /Fe:katana.exe shell32.lib synchronization.lib ws2_32.lib
