@echo off
rem no argument: release build (build/winmm.dll)
rem "build.bat test": test build with JA2JP_TEST (build/test/winmm.dll, never shipped)
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
set O=..\build\obj
set OUT=..\build\winmm.dll
set DEF=
set EXTRA=
if "%1"=="test" (
  set O=..\build\test\obj
  set OUT=..\build\test\winmm.dll
  set DEF=/DJA2JP_TEST
  set EXTRA=testio.c fakedd.c
)
if not exist %O% mkdir %O%
rc /nologo /fo %O%\ja2jp.res ja2jp.rc || exit /b 1
cl /nologo /O2 /MT /W3 /LD /utf-8 /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ proxy.c main.c font.c text.c wrap.c names.c movie.c img.c %EXTRA% %O%\ja2jp.res /Fe%OUT% /link /MAP:%O%\winmm.map /DEF:winmm.def /IMPLIB:%O%\winmm.lib kernel32.lib user32.lib gdi32.lib || exit /b 1
