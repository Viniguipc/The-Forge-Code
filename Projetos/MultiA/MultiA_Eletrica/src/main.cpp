#include "agents/ContractorAgent.hpp"
#include "agents/ManagerAgent.hpp"
#include "domain/ElectricalService.hpp"
#include "mas/Platform.hpp"
#include "web/HttpServer.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

static void printEventToConsole(const mas::CommEvent& ev) {
    const auto& m = ev.message;
    std::cout << "[ACL #" << ev.seq << "] "
              << "[" << m.conversationId << "] "
              << m.sender.name << " --(" << mas::performativeToString(m.performative) << ")--> "
              << ev.targetName << "\n"
              << "    Content: " << m.content << "\n";
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    bool cliMode = false;
    int port = 8080;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--cli") {
            cliMode = true;
        } else if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        }
    }

    int delayMs = cliMode ? 120 : 520;

    mas::Platform platform;
    platform.setEventCallback(printEventToConsole);

    domain::ContractorProfile voltTechProfile{
        "VoltTech_Eletrica",
        "VoltTech Elétrica",
        "Baixa e Média Tensão - Equipe Ágil",
        "NR-10 / NR-35 / BT-MT",
        380.0,
        11.5,
        0.88, // Mais competitiva em Baixa Tensão
        1.18,
        3,
        1.8
    };

    domain::ContractorProfile altaTensaoProfile{
        "AltaTensao_Engenharia",
        "AltaTensão Engenharia",
        "Média Tensão Industrial & Subestações",
        "NR-10 SEP / NR-35 / Subestação 34.5kV",
        560.0,
        11.0,
        1.16,
        0.90, // Mais competitiva em Média Tensão
        4,
        2.4
    };

    agents::ManagerAgent manager("Coordenador_Concessionaria", platform, delayMs);
    agents::ContractorAgent contractor1(voltTechProfile, platform, delayMs);
    agents::ContractorAgent contractor2(altaTensaoProfile, platform, delayMs);

    contractor1.start();
    contractor2.start();
    manager.start();

    // Wait briefly for DF registration
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    if (cliMode) {
        std::cout << "=================================================================\n";
        std::cout << "  SISTEMA MULTIAGENTE (C++ FIPA-CNP) - SERVICO ELETRICO BT & MT\n";
        std::cout << "=================================================================\n\n";

        std::cout << ">>> CENARIO 1: Baixa Tensao (380V) - Fluxo Normal (inform_done)\n";
        domain::ServiceOrder btOrder;
        btOrder.title = "Substituicao de QGBT Trifasico 380V";
        btOrder.voltageClass = domain::VoltageClass::BAIXA_TENSAO;
        btOrder.nominalVoltage = "380V";
        btOrder.powerKva = 75.0;
        btOrder.location = "Centro Comercial Leste - Bloco B";
        btOrder.urgent = false;
        btOrder.simulateFailure = false;
        manager.startNegotiation(btOrder);

        while (manager.isBusy()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        std::cout << "\n>>> CENARIO 2: Media Tensao (13.8kV) - Fluxo com Falha e Contingencia (failure -> request -> agree -> inform_done)\n";
        domain::ServiceOrder mtOrder;
        mtOrder.title = "Troca de Transformador Trifasico e Religador 13.8kV";
        mtOrder.voltageClass = domain::VoltageClass::MEDIA_TENSAO;
        mtOrder.nominalVoltage = "13.8kV";
        mtOrder.powerKva = 300.0;
        mtOrder.location = "Distrito Industrial Norte - Alimentador AL-04";
        mtOrder.urgent = true;
        mtOrder.simulateFailure = true;
        manager.startNegotiation(mtOrder);

        while (manager.isBusy()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        std::cout << "\n[RESUMO] Negociacoes concluidas: " << manager.getResults().size() << "\n";
        manager.stop();
        contractor1.stop();
        contractor2.stop();
        return 0;
    }

    web::HttpServer server(port, platform, manager, {&contractor1, &contractor2}, "web");
    if (!server.start()) {
        std::cerr << "Erro ao iniciar servidor HTTP na porta " << port << "\n";
        return 1;
    }

    std::cout << "=================================================================\n";
    std::cout << "  GridNegotiator MAS (C++ FIPA-CNP) - Eletrica Baixa & Media Tensao\n";
    std::cout << "  Agentes ativos: Coordenador_Concessionaria (manager)\n";
    std::cout << "                  VoltTech_Eletrica (contractor 1)\n";
    std::cout << "                  AltaTensao_Engenharia (contractor 2)\n";
    std::cout << "  Interface Web:  http://localhost:" << port << "\n";
    std::cout << "  Pressione ENTER para encerrar...\n";
    std::cout << "=================================================================\n";

#ifdef _WIN32
    ShellExecuteA(nullptr, "open", ("http://localhost:" + std::to_string(port)).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif

    std::cin.get();

    server.stop();
    manager.stop();
    contractor1.stop();
    contractor2.stop();
    return 0;
}
