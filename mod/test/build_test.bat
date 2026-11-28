@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /std:c++20 /EHsc /O2 /I..\src abctest.cpp ..\src\game\abc.cpp /Fe:abctest.exe >nul || exit /b 1
