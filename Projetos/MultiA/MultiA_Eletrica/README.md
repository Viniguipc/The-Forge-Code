# GridNegotiator MAS — Sistema Multiagente Clássico em C++ (Baixa e Média Tensão)

Implementação de um **Sistema Multiagente (SMA) clássico sem LLMs** em **C++20**, inspirado nos frameworks **JADE** (Java) e **SPADE** (Python), utilizando o protocolo **FIPA Contract Net Protocol (CNP)** para negociação de serviços elétricos de **Baixa Tensão (BT — 220V/380V)** e **Média Tensão (MT — 13.8kV/34.5kV)**.

## Arquitetura do Framework (`include/mas/`)

- **`ACLMessage.hpp`**: Mensagens FIPA-ACL com performativas `CFP`, `PROPOSE`, `ACCEPT_PROPOSAL` (`accept`), `REJECT_PROPOSAL` (`reject`), `INFORM_DONE` (`inform_done`), `FAILURE`, `REQUEST`, `AGREE`, além de `AID` e `MessageTemplate`.
- **`Behaviour.hpp`**: Comportamentos cooperativos `Behaviour`, `OneShotBehaviour` e `CyclicBehaviour` (análogos ao JADE/SPADE).
- **`Agent.hpp`**: Classe base `Agent` com `std::thread` própria, caixa de entrada assíncrona thread-safe (`receive` / `blockingReceive`) e escalonador de comportamentos.
- **`Platform.hpp`**: Núcleo da plataforma com **AMS** (registro de agentes), **DF / Yellow Pages** (`registerService` / `searchServices`) e **MTS** (roteamento e histórico de eventos ACL).

## Agentes e Domínio (`include/agents/` e `include/domain/`)

1. **`Coordenador_Concessionaria` (`ManagerAgent`)**: Requerente de serviço. Consulta o DF, dispara `cfp`, avalia as propostas pelo **menor custo operacional (R$)**, envia `accept` ao vencedor e `reject` ao concorrente, e trata `failure` acionando `request → agree → inform_done` (conforme Figura 1).
2. **`VoltTech_Eletrica` (`ContractorAgent`)**: Executora especializada em Baixa e Média Tensão com equipe ágil (mais competitiva em BT).
3. **`AltaTensao_Engenharia` (`ContractorAgent`)**: Executora industrial especializada em Média Tensão e Subestações SEP (mais competitiva em MT).

## Como Compilar e Executar

### Compilar (MinGW g++ / C++20)
```powershell
cd MultiA
g++ -std=c++20 -O2 -Wall -Wextra -Iinclude src/main.cpp -o multia_eletrica.exe -lws2_32
```

### Executar com Interface Web Criativa (SCADA + Diagrama de Sequência)
```powershell
.\multia_eletrica.exe
```
Abra no navegador: **http://localhost:8080**

### Executar Demonstração em Terminal (CLI)
```powershell
.\multia_eletrica.exe --cli
```
