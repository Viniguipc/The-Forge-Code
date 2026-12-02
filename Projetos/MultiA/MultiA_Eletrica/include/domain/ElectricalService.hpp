#pragma once

#include <iomanip>
#include <sstream>
#include <string>

namespace domain {

enum class VoltageClass {
    BAIXA_TENSAO, // 127V / 220V / 380V
    MEDIA_TENSAO  // 13.8kV / 34.5kV
};

inline std::string voltageClassToString(VoltageClass vc) {
    return vc == VoltageClass::BAIXA_TENSAO ? "Baixa Tensão (BT)" : "Média Tensão (MT)";
}

inline std::string voltageClassCode(VoltageClass vc) {
    return vc == VoltageClass::BAIXA_TENSAO ? "BT" : "MT";
}

struct ServiceOrder {
    std::string orderId;
    std::string title;
    VoltageClass voltageClass = VoltageClass::BAIXA_TENSAO;
    std::string nominalVoltage = "380V";
    double powerKva = 75.0;
    std::string location = "Subestação Distrital Leste";
    bool urgent = false;
    bool simulateFailure = false;
};

struct ContractorProfile {
    std::string agentName;
    std::string displayName;
    std::string specialty;
    std::string certifications;
    double baseMobilization = 450.0;
    double ratePerKva = 12.0;
    double btMultiplier = 1.0;
    double mtMultiplier = 1.0;
    int crewSize = 3;
    double baseEtaHours = 2.5;
};

struct CostBreakdown {
    double laborCost = 0.0;
    double materialCost = 0.0;
    double mobilizationCost = 0.0;
    double riskFee = 0.0;
    double totalCost = 0.0;
    double etaHours = 0.0;
};

inline std::string formatBRL(double value) {
    std::ostringstream oss;
    oss << "R$ " << std::fixed << std::setprecision(2) << value;
    return oss.str();
}

inline CostBreakdown calculateServiceCost(const ContractorProfile& profile,
                                          const ServiceOrder& order,
                                          int activeJobsOffset = 0) {
    CostBreakdown cb;
    double classMult = (order.voltageClass == VoltageClass::BAIXA_TENSAO)
                           ? profile.btMultiplier
                           : profile.mtMultiplier;
    double urgencyMult = order.urgent ? 1.25 : 1.0;
    double workloadMult = 1.0 + (activeJobsOffset * 0.04);

    cb.mobilizationCost = profile.baseMobilization * urgencyMult;
    cb.laborCost = (order.powerKva * profile.ratePerKva * classMult) * urgencyMult * workloadMult;
    cb.materialCost = (order.voltageClass == VoltageClass::MEDIA_TENSAO ? 1450.0 : 520.0) +
                      (order.powerKva * 3.8);
    cb.riskFee = (order.voltageClass == VoltageClass::MEDIA_TENSAO ? 0.14 : 0.06) *
                 (cb.laborCost + cb.materialCost);

    cb.totalCost = cb.mobilizationCost + cb.laborCost + cb.materialCost + cb.riskFee;
    cb.etaHours = profile.baseEtaHours + (order.urgent ? -0.5 : 0.5) +
                  (order.voltageClass == VoltageClass::MEDIA_TENSAO ? 1.5 : 0.0);
    if (cb.etaHours < 0.8) cb.etaHours = 0.8;
    return cb;
}

} // namespace domain
