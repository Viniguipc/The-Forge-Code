@echo off
setlocal EnableDelayedExpansion

call :find_gpp
if errorlevel 1 (
    echo [AVISO] g++ nao encontrado. Execute "first_setup.bat" para baixar o compilador portatil sem precisar de admin.
    exit /b 1
)

echo Compilando BancaIdeias (binario estatico standalone)...
g++ -std=c++20 -O2 -static -Wall -Wextra src\main.cpp src\gemini.cpp src\tools.cpp -o banca_ideias.exe -lwinhttp -lws2_32
if errorlevel 1 (
    echo [ERRO] Falha na compilacao!
    exit /b 1
)

echo [OK] Build concluido: banca_ideias.exe
exit /b 0

:find_gpp
where g++ >nul 2>nul && exit /b 0
for %%D in (
    "%~dp0.toolchain\mingw64\bin"
    "C:\MinGW\bin"
    "C:\msys64\ucrt64\bin"
    "C:\msys64\mingw64\bin"
    "%LOCALAPPDATA%\Programs\mingw64\bin"
) do (
    if exist "%%~D\g++.exe" (
        set "PATH=%%~D;%PATH%"
        exit /b 0
    )
)
exit /b 1
