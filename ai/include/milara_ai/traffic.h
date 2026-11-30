// Milara — feux tricolores (temps réel, pas l'heure du jeu).
#pragma once
#include "nav_graph.h"

namespace mai {

enum class Light : uint8_t { Green, Amber, Red };

struct LightState {
    Light light = Light::Green;
    float remaining = 1e9f; // secondes avant le prochain changement
};

// État du feu pour les voitures du groupe donné, à l'instant t (secondes réelles).
LightState signalState(const Signal& s, int group, double t);
// Les piétons qui traversent une branche du groupe donné ont-ils le « bonhomme vert » ?
// (les voitures de ce groupe sont au rouge, et il reste assez de temps pour traverser).
bool pedestriansMayCross(const Signal& s, int crossedGroup, double t, float timeNeeded);

} // namespace mai
