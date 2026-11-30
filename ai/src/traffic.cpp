#include "milara_ai/traffic.h"
#include <cmath>

namespace mai {

// Cycle : vert0, orange0, rouge intégral, vert1, orange1, rouge intégral.
LightState signalState(const Signal& s, int group, double t) {
    double c = std::fmod(t + double(s.offset), double(s.cycle));
    if (c < 0) c += s.cycle;
    float g0 = s.green0, g1 = s.green1, a = s.amber, r = s.allRed;
    float t0 = g0, t1 = t0 + a, t2 = t1 + r, t3 = t2 + g1, t4 = t3 + a, t5 = t4 + r;
    float x = float(c);
    LightState st;
    if (group == 0) {
        if (x < t0) { st.light = Light::Green; st.remaining = t0 - x; }
        else if (x < t1) { st.light = Light::Amber; st.remaining = t1 - x; }
        else { st.light = Light::Red; st.remaining = t5 - x; }
    } else {
        if (x < t2) { st.light = Light::Red; st.remaining = t2 - x; }
        else if (x < t3) { st.light = Light::Green; st.remaining = t3 - x; }
        else if (x < t4) { st.light = Light::Amber; st.remaining = t4 - x; }
        else { st.light = Light::Red; st.remaining = t5 - x + t2; }
    }
    return st;
}

bool pedestriansMayCross(const Signal& s, int crossedGroup, double t, float timeNeeded) {
    LightState cars = signalState(s, crossedGroup, t);
    // On ne part pas pendant le rouge intégral de fin : il faut que l'autre groupe ait le vert.
    LightState other = signalState(s, 1 - crossedGroup, t);
    return cars.light == Light::Red && other.light == Light::Green && other.remaining > timeNeeded;
}

} // namespace mai
