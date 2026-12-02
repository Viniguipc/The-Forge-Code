#pragma once

#include "ACLMessage.hpp"

#include <atomic>
#include <functional>
#include <iostream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace mas {

/**
 * @brief Endpoint interface implemented by every Agent for message delivery.
 */
class IAgentEndpoint {
public:
    virtual ~IAgentEndpoint() = default;
    virtual const AID& getAID() const = 0;
    virtual void deliverMessage(const ACLMessage& msg) = 0;
};

/**
 * @brief Service descriptor registered in the Directory Facilitator (DF / Yellow Pages).
 */
struct DFServiceEntry {
    AID agent;
    std::string serviceType;
    std::string description;
};

/**
 * @brief Logged communication event for UI visualization & auditing.
 */
struct CommEvent {
    uint64_t seq = 0;
    ACLMessage message;
    std::string targetName;
    std::string targetRole;
};

/**
 * @brief Agent Management System (AMS) + Directory Facilitator (DF) + Message Transport Service (MTS).
 *        Analogous to JADE's Main Container (AMS + DF) / SPADE's XMPP Server.
 */
class Platform {
public:
    using EventCallback = std::function<void(const CommEvent&)>;

    Platform() = default;

    void registerAgent(IAgentEndpoint* agent) {
        std::lock_guard<std::mutex> lock(mutex_);
        agents_[agent->getAID().name] = agent;
    }

    void unregisterAgent(const std::string& name) {
        std::lock_guard<std::mutex> lock(mutex_);
        agents_.erase(name);
    }

    /**
     * @brief Register a service in the Yellow Pages (DF), analogous to DFService.register().
     */
    void registerService(const AID& agent, const std::string& serviceType, const std::string& description = "") {
        std::lock_guard<std::mutex> lock(mutex_);
        dfRegistry_.push_back({agent, serviceType, description});
    }

    /**
     * @brief Search the Yellow Pages (DF) for agents providing a service, analogous to DFService.search().
     */
    std::vector<AID> searchServices(const std::string& serviceType) const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<AID> result;
        for (const auto& entry : dfRegistry_) {
            if (entry.serviceType == serviceType) {
                result.push_back(entry.agent);
            }
        }
        return result;
    }

    /**
     * @brief Dispatch an ACLMessage to all receivers via the Message Transport Service.
     */
    void dispatch(ACLMessage msg) {
        std::vector<IAgentEndpoint*> targets;
        std::vector<CommEvent> emitted;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& rcv : msg.receivers) {
                auto it = agents_.find(rcv.name);
                if (it != agents_.end()) {
                    ACLMessage copy = msg;
                    copy.id = ++nextMsgId_;
                    targets.push_back(it->second);

                    CommEvent ev;
                    ev.seq = copy.id;
                    ev.message = copy;
                    ev.targetName = rcv.name;
                    ev.targetRole = rcv.role.empty() ? it->second->getAID().role : rcv.role;
                    history_.push_back(ev);
                    emitted.push_back(ev);
                }
            }
        }

        for (size_t i = 0; i < targets.size(); ++i) {
            targets[i]->deliverMessage(emitted[i].message);
            if (onEvent_) {
                onEvent_(emitted[i]);
            }
        }
    }

    void setEventCallback(EventCallback cb) {
        std::lock_guard<std::mutex> lock(mutex_);
        onEvent_ = std::move(cb);
    }

    std::vector<CommEvent> getHistory(uint64_t afterSeq = 0) const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<CommEvent> out;
        for (const auto& ev : history_) {
            if (ev.seq > afterSeq) {
                out.push_back(ev);
            }
        }
        return out;
    }

    void clearHistory() {
        std::lock_guard<std::mutex> lock(mutex_);
        history_.clear();
    }

    std::vector<DFServiceEntry> getAllServices() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return dfRegistry_;
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, IAgentEndpoint*> agents_;
    std::vector<DFServiceEntry> dfRegistry_;
    std::vector<CommEvent> history_;
    uint64_t nextMsgId_ = 0;
    EventCallback onEvent_;
};

} // namespace mas
