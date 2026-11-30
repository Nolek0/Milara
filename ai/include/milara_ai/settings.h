// Milara — réglages de l'IA, lus dans assets/ai/*.json au chargement.
// Chaque valeur a un défaut raisonnable : un fichier absent ou incomplet ne casse rien.
#pragma once
#include "world_view.h"
#include <string>

namespace mai {

struct PerceptionSettings {
    float viewRange = 45.f;
    float centralHalfAngle = 60.f;     // degrés
    float peripheralHalfAngle = 100.f; // degrés
    float peripheralFactor = 0.4f;
    float darkRangeFactor = 0.35f;     // portée la nuit dans le noir complet
    float eyeHeight = 1.6f;
    float feelBehind = 1.5f;           // on sent quelqu'un collé derrière soi
    float spotSpeed = 2.5f;            // vitesse à laquelle on remarque quelqu'un
    float hearing[int(EventType::Custom) + 1] = {130, 220, 35, 45, 25, 6, 12, 20, 40, 18, 12, 0, 30, 0, 0, 0};
    float wallAttenuation = 0.5f;
    float forgetNormal = 60.f, forgetDanger = 180.f, forgetWitness = 600.f;
    float thinkHzCalm = 4.f, thinkHzAlert = 10.f, thinkHzFar = 1.f;
};

const char* eventTypeName(EventType t);

class Json;
bool loadPerceptionSettings(const Json& j, PerceptionSettings& out);

} // namespace mai
