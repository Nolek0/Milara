#include "milara_ai/settings.h"
#include "milara_ai/json.h"

namespace mai {

const char* eventTypeName(EventType t) {
    static const char* n[] = {"Gunshot", "Explosion", "Scream", "Horn", "EngineRev", "Bump", "Punch", "Shot", "VehicleHit",
                              "VehicleJacked", "Death", "WeaponAimed", "PropertyDamage", "PlayerEnteredVehicle",
                              "PlayerExitedVehicle", "Custom"};
    return int(t) <= int(EventType::Custom) ? n[int(t)] : "?";
}

bool loadPerceptionSettings(const Json& j, PerceptionSettings& s) {
    if (!j.isObject()) return false;
    const Json& v = j["vue"];
    s.viewRange = v.getF("portee", s.viewRange);
    s.centralHalfAngle = v.getF("demi_angle_centre", s.centralHalfAngle);
    s.peripheralHalfAngle = v.getF("demi_angle_peripherie", s.peripheralHalfAngle);
    s.peripheralFactor = v.getF("facteur_peripherie", s.peripheralFactor);
    s.darkRangeFactor = v.getF("portee_nuit_noire", s.darkRangeFactor);
    s.eyeHeight = v.getF("hauteur_yeux", s.eyeHeight);
    s.feelBehind = v.getF("sent_derriere_soi", s.feelBehind);
    s.spotSpeed = v.getF("vitesse_de_reperage", s.spotSpeed);
    const Json& o = j["ouie"];
    for (int t = 0; t <= int(EventType::Custom); ++t) s.hearing[t] = o.getF(eventTypeName(EventType(t)), s.hearing[t]);
    s.wallAttenuation = o.getF("attenuation_murs", s.wallAttenuation);
    const Json& m = j["memoire"];
    s.forgetNormal = m.getF("oubli_normal", s.forgetNormal);
    s.forgetDanger = m.getF("oubli_danger", s.forgetDanger);
    s.forgetWitness = m.getF("oubli_signalement", s.forgetWitness);
    const Json& r = j["reflexion"];
    s.thinkHzCalm = r.getF("frequence_calme", s.thinkHzCalm);
    s.thinkHzAlert = r.getF("frequence_alerte", s.thinkHzAlert);
    s.thinkHzFar = r.getF("frequence_loin", s.thinkHzFar);
    return true;
}

} // namespace mai
