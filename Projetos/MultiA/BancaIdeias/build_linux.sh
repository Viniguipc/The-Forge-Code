#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"

CXX=""
if command -v g++ >/dev/null 2>&1; then
    CXX="g++"
elif command -v clang++ >/dev/null 2>&1; then
    CXX="clang++"
else
    echo "[ERRO] Nenhum compilador C++ (g++ ou clang++) encontrado no PATH."
    echo "       Instale g++ (ex: sudo apt install g++ / sudo dnf install gcc-c++) ou rode em um ambiente com compilador."
    exit 1
fi

CURL_FLAGS=""
if printf '#include <curl/curl.h>\nint main(){return 0;}\n' | "$CXX" -x c++ - -lcurl -o /tmp/.banca_curl_test 2>/dev/null; then
    rm -f /tmp/.banca_curl_test
    CURL_FLAGS="-lcurl"
    echo "[INFO] Usando libcurl nativa (-lcurl)."
else
    if ! command -v curl >/dev/null 2>&1; then
        echo "[ERRO] Nem libcurl-dev nem o binario 'curl' foram encontrados."
        exit 1
    fi
    CURL_FLAGS="-DUSE_CURL_CLI"
    echo "[INFO] libcurl-dev nao encontrado; usando fallback universal via 'curl' CLI (sem precisar de sudo)."
fi

echo "Compilando BancaIdeias para Linux com $CXX..."
"$CXX" -std=c++20 -O2 -Wall -Wextra -pthread src/main.cpp src/gemini.cpp src/tools.cpp -o banca_ideias $CURL_FLAGS
echo "[OK] Build concluido: ./banca_ideias"
