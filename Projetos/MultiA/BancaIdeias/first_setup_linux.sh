#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"

echo "=================================================="
echo "  BancaIdeias - Primeira Inicializacao (Linux)"
echo "=================================================="

if [ ! -f ".env" ]; then
    if [ -f ".env.example" ]; then
        cp .env.example .env
    else
        echo "GEMINI_API_KEY=coloque_sua_chave_aqui" > .env
    fi
    echo "[1/2] Arquivo .env criado."
    read -r -p "Cole sua GEMINI_API_KEY (ou Enter para editar .env depois): " USER_KEY
    if [ -n "$USER_KEY" ]; then
        echo "GEMINI_API_KEY=$USER_KEY" > .env
        echo "[OK] Chave salva no .env!"
    else
        echo "[AVISO] Edite .env antes de iniciar."
    fi
else
    echo "[1/2] Arquivo .env ja existe."
fi

echo "[2/2] Executando build_linux.sh..."
chmod +x build_linux.sh
./build_linux.sh

echo ""
echo "=================================================="
echo "  TUDO PRONTO! Execute: ./banca_ideias"
echo "  Abra no navegador: http://127.0.0.1:3050"
echo "=================================================="
