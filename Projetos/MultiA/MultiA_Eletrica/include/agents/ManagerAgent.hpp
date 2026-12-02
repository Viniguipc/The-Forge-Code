#pragma once

#include "../domain/ElectricalService.hpp"
#include "../mas/Agent.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace agents {

struct ProposalSummary {
    std::string contractorName;
    std::string displayName;
    double cost = 0.0;
    double etaHours = 0.0;
    bool accepted = false;
};

struct NegotiationResult {
    std::string conversationId;
    domain::ServiceOrder order;
    std::vector<ProposalSummary> proposals;
    std::string winnerName;
    double winningCost = 0.0;
    double runnerUpCost = 0.0;
    bool hadFailure = false;
    bool completed = false;
    std::string finalStatus;
};

class ContractNetInitiatorBehaviour : public mas::OneShotBehaviour {
public:
    ContractNetInitiatorBehaviour(domain::ServiceOrder order,
                                  std::string conversationId,
                                  int stepDelayMs,
                                  std::function<void(const NegotiationResult&)> onComplete)
        : OneShotBehaviour("ContractNetInitiator"),
          order_(std::move(order)),
          convId_(std::move(conversationId)),
          stepDelayMs_(stepDelayMs),
          onComplete_(std::move(onComplete)) {}

    void action() override {
        NegotiationResult result;
        result.conversationId = convId_;
        result.order = order_;

        // 1. Discover contractors via Directory Facilitator (DF / Yellow Pages)
        auto contractors = agent_->getPlatform().searchServices("electrical-service");
        if (contractors.empty()) {
            result.completed = false;
            result.finalStatus = "Nenhum executor encontrado no Directory Facilitator (DF).";
            if (onComplete_) onComplete_(result);
            markExecuted();
            return;
        }

        // 2. Send CFP to all contractors
        mas::ACLMessage cfp(mas::Performative::CFP);
        cfp.conversationId = convId_;
        for (const auto& c : contractors) {
            cfp.addReceiver(c);
        }
        cfp.setParam("order_id", order_.orderId);
        cfp.setParam("title", order_.title);
        cfp.setParam("voltage_class", domain::voltageClassCode(order_.voltageClass));
        cfp.setParam("nominal_voltage", order_.nominalVoltage);
        cfp.setParam("power_kva", std::to_string(static_cast<int>(order_.powerKva)));
        cfp.setParam("location", order_.location);
        cfp.setParam("urgent", order_.urgent ? "true" : "false");
        cfp.setParam("simulate_failure", order_.simulateFailure ? "true" : "false");

        std::ostringstream cfpContent;
        cfpContent << "CFP [" << order_.orderId << "]: " << order_.title
                   << " | Classe: " << domain::voltageClassToString(order_.voltageClass)
                   << " (" << order_.nominalVoltage << ", " << static_cast<int>(order_.powerKva) << " kVA)"
                   << " | Local: " << order_.location
                   << (order_.urgent ? " | URGENTE" : " | Programado");
        cfp.content = cfpContent.str();
        agent_->send(std::move(cfp));

        // 3. Collect PROPOSE messages
        auto tplPropose = mas::MessageTemplate::MatchConversationId(convId_) &&
                          mas::MessageTemplate::MatchPerformative(mas::Performative::PROPOSE);

        std::vector<mas::ACLMessage> proposals;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (proposals.size() < contractors.size() && std::chrono::steady_clock::now() < deadline) {
            auto msg = agent_->blockingReceive(tplPropose, std::chrono::milliseconds(100));
            if (msg.has_value()) {
                proposals.push_back(*msg);
            }
        }

        if (proposals.empty()) {
            result.completed = false;
            result.finalStatus = "Timeout aguardando propostas (PROPOSE).";
            if (onComplete_) onComplete_(result);
            markExecuted();
            return;
        }

        pauseStep();

        // 4. Evaluate proposals: select lowest cost
        size_t bestIdx = 0;
        double bestCost = std::numeric_limits<double>::max();
        double runnerUpCost = 0.0;

        std::vector<double> costs(proposals.size(), std::numeric_limits<double>::max());
        for (size_t i = 0; i < proposals.size(); ++i) {
            try {
                costs[i] = std::stod(proposals[i].getParam("cost", "999999"));
            } catch (...) {
                costs[i] = 999999.0;
            }
            if (costs[i] < bestCost) {
                bestCost = costs[i];
                bestIdx = i;
            }
        }

        for (size_t i = 0; i < proposals.size(); ++i) {
            ProposalSummary ps;
            ps.contractorName = proposals[i].sender.name;
            ps.displayName = proposals[i].getParam("display_name", proposals[i].sender.name);
            ps.cost = costs[i];
            try {
                ps.etaHours = std::stod(proposals[i].getParam("eta_hours", "2.0"));
            } catch (...) {
                ps.etaHours = 2.0;
            }
            ps.accepted = (i == bestIdx);
            result.proposals.push_back(ps);

            if (i != bestIdx && (runnerUpCost == 0.0 || costs[i] < runnerUpCost)) {
                runnerUpCost = costs[i];
            }
        }

        result.winnerName = proposals[bestIdx].sender.name;
        result.winningCost = bestCost;
        result.runnerUpCost = runnerUpCost;

        // 5. Send ACCEPT_PROPOSAL to winner and REJECT_PROPOSAL to others
        for (size_t i = 0; i < proposals.size(); ++i) {
            if (i == bestIdx) {
                mas::ACLMessage accept = proposals[i].createReply(mas::Performative::ACCEPT_PROPOSAL);
                accept.setParam("order_id", order_.orderId);
                accept.setParam("title", order_.title);
                accept.setParam("nominal_voltage", order_.nominalVoltage);
                accept.setParam("simulate_failure", order_.simulateFailure ? "true" : "false");
                accept.content = "Proposta ACEITA! Menor custo operacional (" +
                                 domain::formatBRL(costs[i]) + "). Autorizado início do serviço " +
                                 order_.orderId + " (" + order_.nominalVoltage + ").";
                agent_->send(std::move(accept));
            } else {
                mas::ACLMessage reject = proposals[i].createReply(mas::Performative::REJECT_PROPOSAL);
                reject.setParam("order_id", order_.orderId);
                reject.content = "Proposta REJEITADA (" + domain::formatBRL(costs[i]) +
                                 "). Outro executor apresentou menor custo (" +
                                 domain::formatBRL(bestCost) + ").";
                agent_->send(std::move(reject));
            }
        }

        // 6. Wait for INFORM_DONE or FAILURE from winner
        auto tplExec = mas::MessageTemplate::MatchConversationId(convId_) &&
                       (mas::MessageTemplate::MatchPerformative(mas::Performative::INFORM_DONE) ||
                        mas::MessageTemplate::MatchPerformative(mas::Performative::FAILURE));

        auto execReply = agent_->blockingReceive(tplExec, std::chrono::seconds(10));
        if (!execReply.has_value()) {
            result.completed = false;
            result.finalStatus = "Timeout aguardando execução do serviço.";
            if (onComplete_) onComplete_(result);
            markExecuted();
            return;
        }

        if (execReply->performative == mas::Performative::INFORM_DONE) {
            result.completed = true;
            result.hadFailure = false;
            result.finalStatus = execReply->getParam("status", "Concluído");
        } else if (execReply->performative == mas::Performative::FAILURE) {
            // 7. Contingency path (Figure 1): FAILURE -> REQUEST -> AGREE -> INFORM_DONE
            result.hadFailure = true;
            pauseStep();

            mas::ACLMessage req = execReply->createReply(mas::Performative::REQUEST);
            req.setParam("order_id", order_.orderId);
            req.setParam("title", order_.title);
            req.setParam("nominal_voltage", order_.nominalVoltage);
            req.content = "SOLICITAÇÃO DE CONTINGÊNCIA: Acionar protocolo de recuperação com equipamento reserva para concluir '" +
                          order_.title + "' (" + order_.nominalVoltage + ").";
            agent_->send(std::move(req));

            auto tplAgree = mas::MessageTemplate::MatchConversationId(convId_) &&
                            mas::MessageTemplate::MatchPerformative(mas::Performative::AGREE);
            auto agreeReply = agent_->blockingReceive(tplAgree, std::chrono::seconds(10));

            if (agreeReply.has_value()) {
                auto tplDone = mas::MessageTemplate::MatchConversationId(convId_) &&
                               mas::MessageTemplate::MatchPerformative(mas::Performative::INFORM_DONE);
                auto doneReply = agent_->blockingReceive(tplDone, std::chrono::seconds(10));
                if (doneReply.has_value()) {
                    result.completed = true;
                    result.finalStatus = doneReply->getParam("status", "Restabelecido via Contingência");
                } else {
                    result.completed = false;
                    result.finalStatus = "Falha após AGREE na contingência.";
                }
            } else {
                result.completed = false;
                result.finalStatus = "Executor não respondeu AGREE à solicitação de contingência.";
            }
        }

        if (onComplete_) onComplete_(result);
        markExecuted();
    }

private:
    void pauseStep() const {
        if (stepDelayMs_ > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(stepDelayMs_));
        }
    }

    domain::ServiceOrder order_;
    std::string convId_;
    int stepDelayMs_;
    std::function<void(const NegotiationResult&)> onComplete_;
};

class ManagerAgent : public mas::Agent {
public:
    ManagerAgent(std::string name, mas::Platform& platform, int stepDelayMs = 450)
        : mas::Agent(std::move(name), "manager", platform),
          stepDelayMs_(stepDelayMs) {}

    std::string startNegotiation(domain::ServiceOrder order) {
        int seq = ++convCounter_;
        std::ostringstream oss;
        oss << "CNP-" << (order.voltageClass == domain::VoltageClass::MEDIA_TENSAO ? "MT" : "BT")
            << "-" << seq;
        std::string convId = oss.str();
        if (order.orderId.empty()) {
            order.orderId = "OS-" + std::to_string(1000 + seq);
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            activeNegotiations_++;
        }

        addBehaviour(std::make_shared<ContractNetInitiatorBehaviour>(
            std::move(order),
            convId,
            stepDelayMs_,
            [this](const NegotiationResult& res) {
                std::lock_guard<std::mutex> lock(mutex_);
                results_.push_back(res);
                if (activeNegotiations_ > 0) activeNegotiations_--;
            }));

        return convId;
    }

    bool isBusy() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return activeNegotiations_ > 0;
    }

    std::vector<NegotiationResult> getResults() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return results_;
    }

    void clearResults() {
        std::lock_guard<std::mutex> lock(mutex_);
        results_.clear();
    }

private:
    int stepDelayMs_;
    std::atomic<int> convCounter_{0};
    mutable std::mutex mutex_;
    int activeNegotiations_ = 0;
    std::vector<NegotiationResult> results_;
};

} // namespace agents
