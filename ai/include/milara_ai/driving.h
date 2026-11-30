// Milara — conduite avancée : styles de conduite, sirènes, poursuite, fuite, dégagement.
#pragma once
#include "agents.h"
#include <string>

namespace mai {

struct DrivingSettings {
    static constexpr int kStyles = 8;
    std::string styleNames[kStyles];
    DriveStyle styles[kStyles];
    int styleCount = 0;
    float trafficMix[kStyles] = {};
    float freeBelow = 40, anticipation = 1.0f, ramBelow = 8, replanEvery = 1.2f;
    float sirenRange = 50, pullOverSpeed = 3.0f, pullOverShift = 1.4f;
    float stuckAfter = 10, reverseTime = 2.5f, turnTime = 4.f;
    int styleIndex(const std::string& name) const;
};

class Json;
bool loadDrivingSettings(const Json& j, DrivingSettings& out);

} // namespace mai
