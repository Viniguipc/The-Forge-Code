#pragma once

#include "../domain/ElectricalService.hpp"
#include "../mas/Agent.hpp"

#include <atomic>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <thread>

namespace agents {

class ContractorAgent;

class ContractorBehaviour : public mas::CyclicBehaviour {
public:
    ContractorBehaviour(domain::ContractorProfile profile,
                        std::atomic<int>& completedJobs,
                        int stepDelayMs)
        : CyclicBehaviour("ContractNetParticipant"),
          profile_(std::move(profile)),
          completedJobs_(completedJobs),
          stepDelayMs_(stepDelayMs) {}

    void action() override {
        auto optMsg = agent_->blockingReceive(mas::MessageTemplate::MatchAll(),
                                              std::chrono::milliseconds(50));
        if (!optMsg.has_value()) return;

        const mas::ACLMessage& msg = *optMsg;

        if (msg.performative == mas::Performative::CFP) {
            handleCfp(msg);
        } else if (msg.performative == mas::Performative::ACCEPT_PROPOSAL) {
            handleAccept(msg);
        } else if (msg.performative == mas::Performative::REJECT_PROPOSAL) {
            handleReject(msg);
        } else if (msg.performative == mas::Performative::REQUEST) {
            handleRequest(msg);
        }
    }

private:
    void pauseStep() const {
        if (stepDelayMs_ > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(stepDelayMs_));
        }
    }

    domain::ServiceOrder parseOrder(const mas::ACLMessage& msg) const {
        domain::ServiceOrder order;
        order.orderId = msg.getParam("order_id", msg.conversationId);
        order.title = msg.getParam("title", "Serviço Elétrico");
        std::string vc = msg.getParam("voltage_class", "BT");
        order.voltageClass = (vc == "MT") ? domain::VoltageClass::MEDIA_TENSAO
                                          : domain::VoltageClass::BAIXA_TENSAO;
        order.nominalVoltage = msg.getParam("nominal_voltage", vc == "MT" ? "13.8kV" : "380V");
        try {
            order.powerKva = std::stod(msg.getParam("power_kva", "75"));
        } catch (...) {
            order.powerKva = 75.0;
        }
        order.location = msg.getParam("location", "Rede Elétrica");
        order.urgent = (msg.getParam("urgent", "false") == "true");
        order.simulateFailure = (msg.getParam("simulate_failure", "false") == "true");
        return order;
    }

    static std::string toFixed2(double val) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << val;
        return oss.str();
    }

    void handleCfp(const mas::ACLMessage& cfp) {
        pauseStep();
        auto order = parseOrder(cfp);
        auto cost = domain::calculateServiceCost(profile_, order, completedJobs_.load() % 3);

        mas::ACLMessage reply = cfp.createReply(mas::Performative::PROPOSE);
        reply.setParam("order_id", order.orderId);
        reply.setParam("cost", toFixed2(cost.totalCost));
        reply.setParam("cost_formatted", domain::formatBRL(cost.totalCost));
        reply.setParam("labor_cost", toFixed2(cost.laborCost));
        reply.setParam("material_cost", toFixed2(cost.materialCost));
        reply.setParam("mobilization_cost", toFixed2(cost.mobilizationCost));
        reply.setParam("risk_fee", toFixed2(cost.riskFee));
        reply.setParam("eta_hours", toFixed2(cost.etaHours));
        reply.setParam("crew_size", std::to_string(profile_.crewSize));
        reply.setParam("certifications", profile_.certifications);
        reply.setParam("display_name", profile_.displayName);
        reply.setParam("specialty", profile_.specialty);

        std::ostringstream content;
        content << "Proposta de " << profile_.displayName
                << " para " << order.title
                << " (" << order.nominalVoltage << ", " << static_cast<int>(order.powerKva) << " kVA): "
                << "Custo Total = " << domain::formatBRL(cost.totalCost)
                << " | Prazo = " << toFixed2(cost.etaHours) << "h"
                << " | Equipe = " << profile_.crewSize << " técnicos (" << profile_.certifications << ")";
        reply.content = content.str();

        agent_->send(std::move(reply));
    }

    void handleAccept(const mas::ACLMessage& accept) {
        pauseStep();
        bool simulateFailure = (accept.getParam("simulate_failure", "false") == "true");
        std::string orderTitle = accept.getParam("title", "Serviço Elétrico");
        std::string nominalVoltage = accept.getParam("nominal_voltage", "380V");

        if (simulateFailure) {
            mas::ACLMessage failMsg = accept.createReply(mas::Performative::FAILURE);
            failMsg.setParam("order_id", accept.getParam("order_id"));
            failMsg.setParam("reason", "Falha no teste de rigidez dielétrica / disjuntor com defeito");
            failMsg.content = "FALHA NA EXECUÇÃO (" + nominalVoltage + "): Durante comissionamento de '" +
                              orderTitle + "', detectada anomalia no teste de isolação (megômetro). " +
                              "Operação interrompida por segurança NR-10.";
            agent_->send(std::move(failMsg));
        } else {
            completedJobs_.fetch_add(1);
            mas::ACLMessage doneMsg = accept.createReply(mas::Performative::INFORM_DONE);
            doneMsg.setParam("order_id", accept.getParam("order_id"));
            doneMsg.setParam("status", "Energizado e Comissionado");
            doneMsg.content = "Serviço '" + orderTitle + "' (" + nominalVoltage +
                              ") executado com sucesso por " + profile_.displayName +
                              ". Laudo termográfico e testes de isolação aprovados.";
            agent_->send(std::move(doneMsg));
        }
    }

    void handleReject(const mas::ACLMessage& reject) {
        (void)reject;
        // Contractor registers proposal rejection and remains available in DF.
    }

    void handleRequest(const mas::ACLMessage& req) {
        pauseStep();
        std::string orderTitle = req.getParam("title", "Serviço Elétrico");
        std::string nominalVoltage = req.getParam("nominal_voltage", "380V");

        // Step 1 of contingency: AGREE
        mas::ACLMessage agreeMsg = req.createReply(mas::Performative::AGREE);
        agreeMsg.setParam("order_id", req.getParam("order_id"));
        agreeMsg.content = "Contingência ACEITA por " + profile_.displayName +
                           ": mobilizando unidade móvel com equipamento reserva para '" +
                           orderTitle + "' (" + nominalVoltage + ").";
        agent_->send(std::move(agreeMsg));

        pauseStep();

        // Step 2 of contingency: INFORM_DONE
        completedJobs_.fetch_add(1);
        mas::ACLMessage doneMsg = req.createReply(mas::Performative::INFORM_DONE);
        doneMsg.setParam("order_id", req.getParam("order_id"));
        doneMsg.setParam("status", "Restabelecido via Contingência");
        doneMsg.content = "Contingência concluída! '" + orderTitle + "' (" + nominalVoltage +
                          ") comissionado e energizado dentro dos padrões ANEEL/PRODIST.";
        agent_->send(std::move(doneMsg));
    }

    domain::ContractorProfile profile_;
    std::atomic<int>& completedJobs_;
    int stepDelayMs_;
};

class ContractorAgent : public mas::Agent {
public:
    ContractorAgent(domain::ContractorProfile profile, mas::Platform& platform, int stepDelayMs = 450)
        : mas::Agent(profile.agentName, "contractor", platform),
          profile_(std::move(profile)),
          stepDelayMs_(stepDelayMs) {}

    const domain::ContractorProfile& profile() const { return profile_; }
    int completedJobs() const { return completedJobs_.load(); }

protected:
    void setup() override {
        platform_.registerService(aid_, "electrical-service", profile_.specialty);
        addBehaviour(std::make_shared<ContractorBehaviour>(profile_, completedJobs_, stepDelayMs_));
    }

private:
    domain::ContractorProfile profile_;
    std::atomic<int> completedJobs_{0};
    int stepDelayMs_;
};

} // namespace agents
