#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "../agents/ContractorAgent.hpp"
#include "../agents/ManagerAgent.hpp"
#include "../mas/Platform.hpp"
#include "EmbeddedAssets.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace web {

inline std::string escapeJson(const std::string& s) {
    std::ostringstream o;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  o << "\\\""; break;
            case '\\': o << "\\\\"; break;
            case '\b': o << "\\b"; break;
            case '\f': o << "\\f"; break;
            case '\n': o << "\\n"; break;
            case '\r': o << "\\r"; break;
            case '\t': o << "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    o << buf;
                } else {
                    o << c;
                }
        }
    }
    return o.str();
}

inline std::string extractJsonString(const std::string& json, const std::string& key, const std::string& def = "") {
    std::string pattern = "\"" + key + "\"";
    auto pos = json.find(pattern);
    if (pos == std::string::npos) return def;
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return def;
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return def;
    size_t end = pos + 1;
    while (end < json.size()) {
        if (json[end] == '"' && json[end - 1] != '\\') break;
        ++end;
    }
    if (end >= json.size()) return def;
    return json.substr(pos + 1, end - pos - 1);
}

inline bool extractJsonBool(const std::string& json, const std::string& key, bool def = false) {
    std::string pattern = "\"" + key + "\"";
    auto pos = json.find(pattern);
    if (pos == std::string::npos) return def;
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return def;
    auto sub = json.substr(pos + 1, 16);
    if (sub.find("true") != std::string::npos) return true;
    if (sub.find("false") != std::string::npos) return false;
    return def;
}

inline double extractJsonDouble(const std::string& json, const std::string& key, double def = 0.0) {
    std::string pattern = "\"" + key + "\"";
    auto pos = json.find(pattern);
    if (pos == std::string::npos) return def;
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return def;
    size_t start = pos + 1;
    while (start < json.size() && (json[start] == ' ' || json[start] == '"' || json[start] == '\t')) {
        ++start;
    }
    try {
        return std::stod(json.substr(start));
    } catch (...) {
        return def;
    }
}

class HttpServer {
public:
    HttpServer(int port,
               mas::Platform& platform,
               agents::ManagerAgent& manager,
               std::vector<agents::ContractorAgent*> contractors,
               std::string webRoot = "web")
        : port_(port),
          platform_(platform),
          manager_(manager),
          contractors_(std::move(contractors)),
          webRoot_(std::move(webRoot)) {}

    ~HttpServer() { stop(); }

    bool start() {
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            std::cerr << "[HTTP] WSAStartup falhou.\n";
            return false;
        }

        listenSock_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock_ == INVALID_SOCKET) {
            std::cerr << "[HTTP] Falha ao criar socket.\n";
            WSACleanup();
            return false;
        }

        int opt = 1;
        setsockopt(listenSock_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(static_cast<u_short>(port_));

        if (bind(listenSock_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
            std::cerr << "[HTTP] Falha no bind da porta " << port_ << ".\n";
            closesocket(listenSock_);
            WSACleanup();
            return false;
        }

        if (listen(listenSock_, SOMAXCONN) == SOCKET_ERROR) {
            std::cerr << "[HTTP] Falha no listen.\n";
            closesocket(listenSock_);
            WSACleanup();
            return false;
        }

        running_ = true;
        acceptThread_ = std::thread(&HttpServer::acceptLoop, this);
        return true;
    }

    void stop() {
        if (!running_.exchange(false)) return;
        if (listenSock_ != INVALID_SOCKET) {
            closesocket(listenSock_);
            listenSock_ = INVALID_SOCKET;
        }
        if (acceptThread_.joinable()) {
            acceptThread_.join();
        }
        WSACleanup();
    }

private:
    void acceptLoop() {
        while (running_.load()) {
            sockaddr_in clientAddr{};
            int clientLen = sizeof(clientAddr);
            SOCKET client = accept(listenSock_, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
            if (client == INVALID_SOCKET) {
                if (!running_.load()) break;
                continue;
            }
            std::thread(&HttpServer::handleClient, this, client).detach();
        }
    }

    void handleClient(SOCKET client) {
        char buf[8192];
        int received = recv(client, buf, sizeof(buf) - 1, 0);
        if (received <= 0) {
            closesocket(client);
            return;
        }
        buf[received] = '\0';
        std::string req(buf, received);

        // Parse request line
        auto lineEnd = req.find("\r\n");
        std::string firstLine = (lineEnd != std::string::npos) ? req.substr(0, lineEnd) : req;
        std::istringstream iss(firstLine);
        std::string method, target;
        iss >> method >> target;

        // Read Content-Length if POST
        std::string body;
        auto headerEnd = req.find("\r\n\r\n");
        if (headerEnd != std::string::npos) {
            body = req.substr(headerEnd + 4);
        }

        // Split path and query
        std::string path = target;
        std::string query;
        auto qPos = target.find('?');
        if (qPos != std::string::npos) {
            path = target.substr(0, qPos);
            query = target.substr(qPos + 1);
        }

        if (method == "OPTIONS") {
            sendResponse(client, 204, "text/plain", "");
        } else if (method == "GET" && (path == "/" || path == "/index.html")) {
            serveFile(client, "index.html", "text/html; charset=utf-8");
        } else if (method == "GET" && path == "/styles.css") {
            serveFile(client, "styles.css", "text/css; charset=utf-8");
        } else if (method == "GET" && path == "/app.js") {
            serveFile(client, "app.js", "application/javascript; charset=utf-8");
        } else if (method == "GET" && path == "/api/state") {
            uint64_t after = 0;
            auto aPos = query.find("after=");
            if (aPos != std::string::npos) {
                try {
                    after = std::stoull(query.substr(aPos + 6));
                } catch (...) {}
            }
            sendResponse(client, 200, "application/json; charset=utf-8", buildStateJson(after));
        } else if (method == "POST" && path == "/api/negotiate") {
            domain::ServiceOrder order;
            order.title = extractJsonString(body, "title", "Manutenção Elétrica");
            std::string vc = extractJsonString(body, "voltage_class", "BT");
            order.voltageClass = (vc == "MT") ? domain::VoltageClass::MEDIA_TENSAO
                                              : domain::VoltageClass::BAIXA_TENSAO;
            order.nominalVoltage = extractJsonString(body, "nominal_voltage", vc == "MT" ? "13.8kV" : "380V");
            order.powerKva = extractJsonDouble(body, "power_kva", 75.0);
            order.location = extractJsonString(body, "location", "Subestação Distrital");
            order.urgent = extractJsonBool(body, "urgent", false);
            order.simulateFailure = extractJsonBool(body, "simulate_failure", false);

            std::string convId = manager_.startNegotiation(std::move(order));
            sendResponse(client, 200, "application/json; charset=utf-8",
                         "{\"ok\":true,\"conversationId\":\"" + escapeJson(convId) + "\"}");
        } else if (method == "POST" && path == "/api/reset") {
            platform_.clearHistory();
            manager_.clearResults();
            sendResponse(client, 200, "application/json; charset=utf-8", "{\"ok\":true}");
        } else {
            sendResponse(client, 404, "text/plain; charset=utf-8", "Not Found");
        }

        closesocket(client);
    }

    void serveFile(SOCKET client, const std::string& filename, const std::string& contentType) {
        std::vector<std::filesystem::path> candidates = {
            std::filesystem::path(webRoot_) / filename,
            std::filesystem::path("..") / webRoot_ / filename,
            std::filesystem::path("MultiA") / webRoot_ / filename
        };

        for (const auto& p : candidates) {
            std::ifstream ifs(p, std::ios::binary);
            if (ifs.is_open()) {
                std::ostringstream ss;
                ss << ifs.rdbuf();
                sendResponse(client, 200, contentType, ss.str());
                return;
            }
        }
        std::string embedded = web::embedded::getAsset(filename);
        if (!embedded.empty()) {
            sendResponse(client, 200, contentType, embedded);
            return;
        }
        sendResponse(client, 404, "text/plain; charset=utf-8", "Arquivo UI nao encontrado: " + filename);
    }

    void sendResponse(SOCKET client, int status, const std::string& contentType, const std::string& body) {
        std::ostringstream oss;
        oss << "HTTP/1.1 " << status << (status == 200 ? " OK" : status == 204 ? " No Content" : " Not Found") << "\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << body.size() << "\r\n"
            << "Access-Control-Allow-Origin: *\r\n"
            << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            << "Access-Control-Allow-Headers: Content-Type\r\n"
            << "Connection: close\r\n\r\n"
            << body;
        std::string resp = oss.str();
        send(client, resp.data(), static_cast<int>(resp.size()), 0);
    }

    std::string buildStateJson(uint64_t afterSeq) {
        std::ostringstream o;
        o << "{";
        o << "\"busy\":" << (manager_.isBusy() ? "true" : "false") << ",";

        // Agents
        o << "\"manager\":{\"name\":\"" << escapeJson(manager_.getAID().name) << "\",\"role\":\"manager\"},";
        o << "\"contractors\":[";
        for (size_t i = 0; i < contractors_.size(); ++i) {
            if (i > 0) o << ",";
            const auto& p = contractors_[i]->profile();
            o << "{"
              << "\"name\":\"" << escapeJson(p.agentName) << "\","
              << "\"displayName\":\"" << escapeJson(p.displayName) << "\","
              << "\"specialty\":\"" << escapeJson(p.specialty) << "\","
              << "\"certifications\":\"" << escapeJson(p.certifications) << "\","
              << "\"crewSize\":" << p.crewSize << ","
              << "\"completedJobs\":" << contractors_[i]->completedJobs()
              << "}";
        }
        o << "],";

        // Events
        auto events = platform_.getHistory(afterSeq);
        o << "\"events\":[";
        for (size_t i = 0; i < events.size(); ++i) {
            if (i > 0) o << ",";
            const auto& ev = events[i];
            const auto& m = ev.message;
            o << "{"
              << "\"seq\":" << ev.seq << ","
              << "\"performative\":\"" << mas::performativeToString(m.performative) << "\","
              << "\"fipaName\":\"" << mas::performativeFipaName(m.performative) << "\","
              << "\"sender\":\"" << escapeJson(m.sender.name) << "\","
              << "\"senderRole\":\"" << escapeJson(m.sender.role) << "\","
              << "\"target\":\"" << escapeJson(ev.targetName) << "\","
              << "\"targetRole\":\"" << escapeJson(ev.targetRole) << "\","
              << "\"conversationId\":\"" << escapeJson(m.conversationId) << "\","
              << "\"protocol\":\"" << escapeJson(m.protocol) << "\","
              << "\"ontology\":\"" << escapeJson(m.ontology) << "\","
              << "\"content\":\"" << escapeJson(m.content) << "\","
              << "\"timestampMs\":" << m.timestampMs << ","
              << "\"metadata\":{";
            size_t k = 0;
            for (const auto& [key, val] : m.metadata) {
                if (k++ > 0) o << ",";
                o << "\"" << escapeJson(key) << "\":\"" << escapeJson(val) << "\"";
            }
            o << "}}";
        }
        o << "],";

        // Results
        auto results = manager_.getResults();
        o << "\"results\":[";
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) o << ",";
            const auto& r = results[i];
            o << "{"
              << "\"conversationId\":\"" << escapeJson(r.conversationId) << "\","
              << "\"orderId\":\"" << escapeJson(r.order.orderId) << "\","
              << "\"title\":\"" << escapeJson(r.order.title) << "\","
              << "\"voltageClass\":\"" << domain::voltageClassCode(r.order.voltageClass) << "\","
              << "\"nominalVoltage\":\"" << escapeJson(r.order.nominalVoltage) << "\","
              << "\"powerKva\":" << r.order.powerKva << ","
              << "\"winnerName\":\"" << escapeJson(r.winnerName) << "\","
              << "\"winningCost\":" << r.winningCost << ","
              << "\"runnerUpCost\":" << r.runnerUpCost << ","
              << "\"hadFailure\":" << (r.hadFailure ? "true" : "false") << ","
              << "\"completed\":" << (r.completed ? "true" : "false") << ","
              << "\"finalStatus\":\"" << escapeJson(r.finalStatus) << "\""
              << "}";
        }
        o << "]";
        o << "}";
        return o.str();
    }

    int port_;
    mas::Platform& platform_;
    agents::ManagerAgent& manager_;
    std::vector<agents::ContractorAgent*> contractors_;
    std::string webRoot_;
    SOCKET listenSock_ = INVALID_SOCKET;
    std::atomic<bool> running_{false};
    std::thread acceptThread_;
};

} // namespace web
