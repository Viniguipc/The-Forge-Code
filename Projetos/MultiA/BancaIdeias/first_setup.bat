@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

echo ==================================================
echo   BancaIdeias - Primeira Inicializacao (Sem Admin)
echo ==================================================
echo.

:: 1. Configurar .env se ainda nao existir
if not exist ".env" (
    if exist ".env.example" (
        copy /y ".env.example" ".env" >nul
    ) else (
        echo GEMINI_API_KEY=coloque_sua_chave_aqui> ".env"
    )
    echo [1/3] Arquivo .env criado.
    set /p USER_KEY="Cole sua GEMINI_API_KEY (ou pressione Enter para editar .env depois): "
    if not "!USER_KEY!"=="" (
        echo GEMINI_API_KEY=!USER_KEY!> ".env"
        echo [OK] Chave salva no .env!
    ) else (
        echo [AVISO] Lembre-se de colocar sua chave em .env antes de iniciar.
    )
) else (
    echo [1/3] Arquivo .env ja existe.
)
echo.

:: 2. Localizar g++ ou baixar MinGW portatil em .toolchain\ (zero admin)
call :find_gpp
if errorlevel 1 (
    echo [2/3] g++ nao encontrado no sistema.
    echo       Baixando WinLibs MinGW-w64 portatil para .toolchain\ (sem permissao admin)...
    if not exist ".toolchain" mkdir ".toolchain"
    powershell -NoProfile -ExecutionPolicy Bypass -Command ^
        "$ErrorActionPreference='Stop';" ^
        "$rel = Invoke-RestMethod 'https://api.github.com/repos/brechtsanders/winlibs_mingw/releases/latest' -UserAgent 'BancaIdeias-Setup';" ^
        "$asset = $rel.assets | Where-Object { $_.name -match 'x86_64-posix-seh-gcc.*ucrt.*\.zip$' -and $_.name -notmatch 'llvm' } | Select-Object -First 1;" ^
        "if (-not $asset) { throw 'Asset WinLibs nao encontrado.' };" ^
        "$zip = '.toolchain\mingw.zip';" ^
        "Write-Host ('Baixando ' + $asset.name + ' (' + [math]::Round($asset.size/1MB,1) + ' MB)...');" ^
        "Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip;" ^
        "Write-Host 'Extraindo compilador portatil...';" ^
        "Expand-Archive -Path $zip -DestinationPath '.toolchain' -Force;" ^
        "Remove-Item $zip -Force;"
    if errorlevel 1 (
        echo [ERRO] Falha ao baixar/extrair o compilador portatil. Verifique a internet.
        exit /b 1
    )
    call :find_gpp
    if errorlevel 1 (
        echo [ERRO] Compilador extraido, mas g++.exe nao foi localizado em .toolchain\mingw64\bin.
        exit /b 1
    )
) else (
    echo [2/3] Compilador g++ encontrado.
)
echo.

:: 3. Compilar com -static (executavel independente de DLLs)
echo [3/3] Compilando banca_ideias.exe...
g++ -std=c++20 -O2 -static -Wall -Wextra src\main.cpp src\gemini.cpp src\tools.cpp -o banca_ideias.exe -lwinhttp -lws2_32
if errorlevel 1 (
    echo [ERRO] Falha na compilacao!
    exit /b 1
)

echo.
echo ==================================================
echo   TUDO PRONTO!
echo   Execute: banca_ideias.exe
echo   Abra no navegador: http://127.0.0.1:3050
echo ==================================================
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
