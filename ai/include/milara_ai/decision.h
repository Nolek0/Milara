// Milara — décision par utilité : chaque action reçoit une note (0..1) à partir de
// « considérations » (une entrée passée dans une courbe), réglées dans assets/ai/decisions.json.
// Hystérésis : l'action en cours a un bonus et une durée minimale, pour éviter les hésitations.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

enum class Action : uint8_t {
    Routine,      // vie normale (emploi du temps)
    Idle,         // reste là
    Flee,         // s'enfuit en courant
    Hide,         // se met à l'abri (porte, coin de rue) et s'accroupit
    Cower,        // se recroqueville sur place, mains sur la tête
    HandsUp,      // lève les mains (on le braque)
    CallPolice,   // s'éloigne et appelle la police
    Film,         // filme avec son téléphone
    Investigate,  // va voir ce qui se passe
    Watch,        // regarde de loin
    Insult,       // insulte, gestes
    Shove,        // pousse en retour
    Fight,        // se bat au corps à corps
    HelpVictim,   // aide un blessé, appelle les secours
    Count
};
const char* actionName(Action a);
bool actionFromName(const std::string& s, Action& out);

// Entrées disponibles pour les considérations.
enum class Input : uint8_t {
    Always, Fear, Anger, Curiosity, Stress, Bravery, Aggression, CuriousTrait, Civic, Nervousness, Sociability,
    Health, ThreatNear, ThreatArmed, AimedAtMe, AttackedMe, Bumped, Provocation, PlayerNear, PlayerArmed, Witness,
    HurtNearby, Event, Night, PoliceNear, CrowdPanic, AttackerStrong, Count
};
const char* inputName(Input i);

enum class Curve : uint8_t { Linear, Inverse, Quadratic, Logistic, Step };

struct Consideration {
    Input input = Input::Always;
    Curve curve = Curve::Linear;
    float a = 1, b = 0, c = 0.5f; // Linéaire : a*x+b ; Quadratique : x^a ; Logistique : pente a, centre c ; Seuil : x>=c
    float evaluate(float x) const;
};

struct ActionDef {
    float weight = 0;          // 0 : action désactivée
    float minDuration = 1.f;   // s avant de pouvoir changer (sauf urgence)
    float cooldown = 0.f;      // s avant de pouvoir la refaire
    std::vector<Consideration> considerations;
};

struct DecisionSettings {
    ActionDef actions[int(Action::Count)];
    float inertia = 0.15f;      // bonus de l'action en cours
    float urgentRatio = 1.6f;   // une action bien meilleure interrompt la durée minimale
    void setDefaults();
};

class Json;
bool loadDecisionSettings(const Json& j, DecisionSettings& out, std::string* warnings = nullptr);

// Note d'une action pour des entrées données (avec la compensation du nombre de considérations).
float scoreAction(const ActionDef& def, const float* inputs, float* detail = nullptr);

} // namespace mai
