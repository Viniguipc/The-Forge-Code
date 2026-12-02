#pragma once

#include <chrono>
#include <string>

namespace mas {

class Agent;

/**
 * @brief Base Behaviour class, analogous to jade.core.behaviours.Behaviour / spade.behaviour.
 */
class Behaviour {
public:
    explicit Behaviour(std::string name = "Behaviour") : name_(std::move(name)) {}
    virtual ~Behaviour() = default;

    void setAgent(Agent* agent) { agent_ = agent; }
    Agent* getAgent() const { return agent_; }
    const std::string& name() const { return name_; }

    virtual void onStart() {}
    virtual void action() = 0;
    virtual bool done() const = 0;
    virtual void onEnd() {}

protected:
    Agent* agent_ = nullptr;
    std::string name_;
};

/**
 * @brief Executes once and finishes, analogous to jade.core.behaviours.OneShotBehaviour.
 */
class OneShotBehaviour : public Behaviour {
public:
    explicit OneShotBehaviour(std::string name = "OneShotBehaviour")
        : Behaviour(std::move(name)) {}

    bool done() const override { return executed_; }

protected:
    void markExecuted() { executed_ = true; }
    bool executed_ = false;
};

/**
 * @brief Runs continuously until the agent is stopped, analogous to jade.core.behaviours.CyclicBehaviour.
 */
class CyclicBehaviour : public Behaviour {
public:
    explicit CyclicBehaviour(std::string name = "CyclicBehaviour")
        : Behaviour(std::move(name)) {}

    bool done() const override { return false; }
};

} // namespace mas
