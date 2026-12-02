#pragma once

#include "ACLMessage.hpp"
#include "Behaviour.hpp"
#include "Platform.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace mas {

/**
 * @brief Base Agent class, analogous to jade.core.Agent / spade.agent.Agent.
 *        Each agent runs on its own concurrent thread with an asynchronous ACL inbox
 *        and a cooperative Behaviour scheduler.
 */
class Agent : public IAgentEndpoint {
public:
    Agent(std::string name, std::string role, Platform& platform)
        : aid_{std::move(name), std::move(role)}, platform_(platform) {
        platform_.registerAgent(this);
    }

    ~Agent() override {
        stop();
        platform_.unregisterAgent(aid_.name);
    }

    const AID& getAID() const override { return aid_; }
    Platform& getPlatform() { return platform_; }

    void start() {
        if (running_.exchange(true)) return;
        thread_ = std::thread(&Agent::runLoop, this);
    }

    void stop() {
        if (!running_.exchange(false)) return;
        inboxCv_.notify_all();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    bool isRunning() const { return running_.load(); }

    void addBehaviour(std::shared_ptr<Behaviour> behaviour) {
        behaviour->setAgent(this);
        behaviour->onStart();
        std::lock_guard<std::mutex> lock(behavioursMutex_);
        behaviours_.push_back(std::move(behaviour));
        inboxCv_.notify_all();
    }

    void send(ACLMessage msg) {
        msg.sender = aid_;
        if (msg.timestampMs == 0) {
            msg.timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::system_clock::now().time_since_epoch())
                                  .count();
        }
        platform_.dispatch(std::move(msg));
    }

    std::optional<ACLMessage> receive(const MessageTemplate& tpl = MessageTemplate::MatchAll()) {
        std::lock_guard<std::mutex> lock(inboxMutex_);
        for (auto it = inbox_.begin(); it != inbox_.end(); ++it) {
            if (tpl.match(*it)) {
                ACLMessage msg = std::move(*it);
                inbox_.erase(it);
                return msg;
            }
        }
        return std::nullopt;
    }

    std::optional<ACLMessage> blockingReceive(
        const MessageTemplate& tpl = MessageTemplate::MatchAll(),
        std::chrono::milliseconds timeout = std::chrono::milliseconds(100)) {
        std::unique_lock<std::mutex> lock(inboxMutex_);
        auto check = [&]() -> bool {
            if (!running_.load()) return true;
            for (const auto& m : inbox_) {
                if (tpl.match(m)) return true;
            }
            return false;
        };

        if (!inboxCv_.wait_for(lock, timeout, check)) {
            return std::nullopt;
        }
        if (!running_.load()) return std::nullopt;

        for (auto it = inbox_.begin(); it != inbox_.end(); ++it) {
            if (tpl.match(*it)) {
                ACLMessage msg = std::move(*it);
                inbox_.erase(it);
                return msg;
            }
        }
        return std::nullopt;
    }

    void deliverMessage(const ACLMessage& msg) override {
        {
            std::lock_guard<std::mutex> lock(inboxMutex_);
            inbox_.push_back(msg);
        }
        inboxCv_.notify_all();
    }

protected:
    virtual void setup() {}
    virtual void takeDown() {}

    AID aid_;
    Platform& platform_;

private:
    void runLoop() {
        setup();
        while (running_.load()) {
            std::vector<std::shared_ptr<Behaviour>> active;
            {
                std::lock_guard<std::mutex> lock(behavioursMutex_);
                active = behaviours_;
            }

            bool anyRan = false;
            for (auto& b : active) {
                if (!running_.load()) break;
                if (!b->done()) {
                    b->action();
                    anyRan = true;
                }
            }

            {
                std::lock_guard<std::mutex> lock(behavioursMutex_);
                for (auto it = behaviours_.begin(); it != behaviours_.end();) {
                    if ((*it)->done()) {
                        (*it)->onEnd();
                        it = behaviours_.erase(it);
                    } else {
                        ++it;
                    }
                }
            }

            if (!anyRan) {
                std::unique_lock<std::mutex> lock(inboxMutex_);
                inboxCv_.wait_for(lock, std::chrono::milliseconds(25));
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        takeDown();
    }

    std::atomic<bool> running_{false};
    std::thread thread_;

    std::mutex inboxMutex_;
    std::condition_variable inboxCv_;
    std::deque<ACLMessage> inbox_;

    std::mutex behavioursMutex_;
    std::vector<std::shared_ptr<Behaviour>> behaviours_;
};

} // namespace mas
