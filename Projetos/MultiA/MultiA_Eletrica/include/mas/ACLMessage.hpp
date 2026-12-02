#pragma once

#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace mas {

/**
 * @brief FIPA-ACL Performatives used in the Contract Net Protocol (Figure 1).
 */
enum class Performative {
    CFP,
    PROPOSE,
    ACCEPT_PROPOSAL,
    REJECT_PROPOSAL,
    INFORM_DONE,
    FAILURE,
    REQUEST,
    AGREE,
    REFUSE,
    NOT_UNDERSTOOD
};

inline std::string performativeToString(Performative p) {
    switch (p) {
        case Performative::CFP:             return "cfp";
        case Performative::PROPOSE:         return "propose";
        case Performative::ACCEPT_PROPOSAL: return "accept";
        case Performative::REJECT_PROPOSAL: return "reject";
        case Performative::INFORM_DONE:     return "inform_done";
        case Performative::FAILURE:         return "failure";
        case Performative::REQUEST:         return "request";
        case Performative::AGREE:           return "agree";
        case Performative::REFUSE:          return "refuse";
        case Performative::NOT_UNDERSTOOD:  return "not_understood";
    }
    return "unknown";
}

inline std::string performativeFipaName(Performative p) {
    switch (p) {
        case Performative::CFP:             return "CFP";
        case Performative::PROPOSE:         return "PROPOSE";
        case Performative::ACCEPT_PROPOSAL: return "ACCEPT-PROPOSAL";
        case Performative::REJECT_PROPOSAL: return "REJECT-PROPOSAL";
        case Performative::INFORM_DONE:     return "INFORM-DONE";
        case Performative::FAILURE:         return "FAILURE";
        case Performative::REQUEST:         return "REQUEST";
        case Performative::AGREE:           return "AGREE";
        case Performative::REFUSE:          return "REFUSE";
        case Performative::NOT_UNDERSTOOD:  return "NOT-UNDERSTOOD";
    }
    return "UNKNOWN";
}

/**
 * @brief Agent Identifier (AID), analogous to jade.core.AID.
 */
struct AID {
    std::string name;
    std::string role; // e.g., "manager" or "contractor"

    bool operator==(const AID& other) const {
        return name == other.name;
    }
};

/**
 * @brief FIPA-ACL Message, analogous to jade.lang.acl.ACLMessage / spade.message.Message.
 */
struct ACLMessage {
    uint64_t id = 0;
    Performative performative = Performative::INFORM_DONE;
    AID sender;
    std::vector<AID> receivers;
    std::string conversationId;
    std::string protocol = "fipa-contract-net";
    std::string ontology = "electrical-service-bt-mt";
    std::string content;
    std::unordered_map<std::string, std::string> metadata;
    int64_t timestampMs = 0;

    ACLMessage() = default;
    explicit ACLMessage(Performative perf) : performative(perf) {
        timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
    }

    void addReceiver(const AID& aid) {
        receivers.push_back(aid);
    }

    ACLMessage createReply(Performative replyPerf) const {
        ACLMessage reply(replyPerf);
        reply.addReceiver(sender);
        reply.conversationId = conversationId;
        reply.protocol = protocol;
        reply.ontology = ontology;
        return reply;
    }

    void setParam(const std::string& key, const std::string& value) {
        metadata[key] = value;
    }

    std::string getParam(const std::string& key, const std::string& fallback = "") const {
        auto it = metadata.find(key);
        return (it != metadata.end()) ? it->second : fallback;
    }
};

/**
 * @brief MessageTemplate for selective inbox matching, analogous to jade.lang.acl.MessageTemplate.
 */
class MessageTemplate {
public:
    using Predicate = std::function<bool(const ACLMessage&)>;

    explicit MessageTemplate(Predicate pred) : pred_(std::move(pred)) {}

    bool match(const ACLMessage& msg) const {
        return pred_ ? pred_(msg) : true;
    }

    static MessageTemplate MatchAll() {
        return MessageTemplate([](const ACLMessage&) { return true; });
    }

    static MessageTemplate MatchPerformative(Performative p) {
        return MessageTemplate([p](const ACLMessage& m) { return m.performative == p; });
    }

    static MessageTemplate MatchConversationId(const std::string& convId) {
        return MessageTemplate([convId](const ACLMessage& m) { return m.conversationId == convId; });
    }

    static MessageTemplate MatchSender(const std::string& senderName) {
        return MessageTemplate([senderName](const ACLMessage& m) { return m.sender.name == senderName; });
    }

    MessageTemplate operator&&(const MessageTemplate& other) const {
        auto a = pred_;
        auto b = other.pred_;
        return MessageTemplate([a, b](const ACLMessage& m) { return a(m) && b(m); });
    }

    MessageTemplate operator||(const MessageTemplate& other) const {
        auto a = pred_;
        auto b = other.pred_;
        return MessageTemplate([a, b](const ACLMessage& m) { return a(m) || b(m); });
    }

private:
    Predicate pred_;
};

} // namespace mas
