@echo off
setlocal
rem Compila o katana com o clang-cl (AVX2; threads proprias, sem OpenMP). Precisa do Visual Studio ou das Build Tools com o componente
rem "C++ Clang Compiler for Windows" (ou o LLVM no PATH) e do Git for Windows (o sh gera os arquivos embutidos).
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
if exist "%VSW%" for /f "usebackq delims=" %%I in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%I"
if not defined VSDIR (
    echo build.bat: Visual Studio ou Build Tools com as ferramentas de C++ nao encontrado.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
rem O codigo usa extensoes GNU (expressao em bloco, __thread, __attribute__): o cl nao compila, o clang-cl sim.
set "CLANGCL=%VCINSTALLDIR%Tools\Llvm\x64\bin\clang-cl.exe"
if not exist "%CLANGCL%" set "CLANGCL=%ProgramFiles%\LLVM\bin\clang-cl.exe"
if not exist "%CLANGCL%" for %%I in (clang-cl.exe) do set "CLANGCL=%%~$PATH:I"
if not exist "%CLANGCL%" (
    echo build.bat: clang-cl nao encontrado; instale "C++ Clang Compiler for Windows" nas Build Tools.
    exit /b 1
)
rem a biblioteca de apoio do clang (inteiros de 128 bits, deteccao da CPU): o clang-cl nao a liga sozinho
set "RTLIB="
for %%I in ("%CLANGCL%") do for /d %%D in ("%%~dpI..\lib\clang\*") do if exist "%%D\lib\windows\clang_rt.builtins-x86_64.lib" set "RTLIB=%%D\lib\windows\clang_rt.builtins-x86_64.lib"
if not defined RTLIB (
    echo build.bat: clang_rt.builtins-x86_64.lib nao encontrada ao lado do clang-cl.
    exit /b 1
)
rem KATANA_OPT=/Od compila em poucos minutos (para conferir, nao para usar)
if not defined KATANA_OPT set "KATANA_OPT=/O2"
rem o sh do Git: a instalacao comum so poe Git\cmd no PATH. O bash da pasta do Windows e o do WSL, nao serve
set "GSH=%ProgramFiles%\Git\bin\sh.exe"
if not exist "%GSH%" set "GSH=%LOCALAPPDATA%\Programs\Git\bin\sh.exe"
if not exist "%GSH%" for %%I in (sh.exe) do set "GSH=%%~$PATH:I"
if not exist "%GSH%" (
    echo build.bat: sh.exe nao encontrado; instale o Git for Windows.
    exit /b 1
)
rem os arquivos embutidos, a lista dos modulos e a versao (os mesmos do build.sh)
"%GSH%" tools/genwin.sh || exit /b 1
rem infinito e NaN valem mesmo com /fp:fast: o codigo os usa como resultado, e o clang descartaria os testes
rem sem a repeticao de "devirtualizacao": numa unidade so, ela reve o maior grupo de funcoes recursivas a cada passo e nao termina
rem pilha de 16 MB como folga (no Linux sao 8 MB); o manifesto liga UTF-8 nos nomes de arquivo e caminhos longos
"%CLANGCL%" /nologo %KATANA_OPT% /arch:AVX2 -mfma -mf16c /fp:fast /clang:-fhonor-infinities /clang:-fhonor-nans -mllvm -max-devirt-iterations=0 /W3 -Wno-unused-function /D_CRT_NONSTDC_NO_WARNINGS /D_CRT_SECURE_NO_WARNINGS @src\app\build_win.rsp /I . /I src /I vk/include /I src/engine/win src\katana.c /Fe:katana.exe shell32.lib synchronization.lib ws2_32.lib advapi32.lib user32.lib "%RTLIB%" /link /STACK:16777216 /MANIFEST:EMBED /MANIFESTINPUT:tools\katana.manifest || exit /b 1
if exist katana.obj del katana.obj
