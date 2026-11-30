// Milara — l'esprit d'un PNJ : personnalité, émotions, mémoire, ce qu'il sait de Luca.
// Un PNJ ne sait que ce qu'il a perçu (vu ou entendu) : tout passe par sa mémoire.
#pragma once
#include "math.h"
#include "world_view.h"
#include <cstdint>

namespace mai {

struct Personality {
    float bravery = 0.5f;     // courage : 0 peureux, 1 téméraire
    float aggression = 0.3f;  // tendance à répondre par la violence
    float curiosity = 0.5f;   // va voir ce qui se passe
    float civic = 0.5f;       // appelle la police, aide les blessés
    float nervousness = 0.4f; // s'affole vite
    float sociability = 0.5f; // aime être en groupe, parle
};

struct Emotions {
    float fear = 0;
    float anger = 0;
    float curiosity = 0;
    float stress = 0;   // fatigue de l'alerte, monte avec les chocs successifs
};

enum class MemKind : uint8_t { None, Player, Ped, Car, Gunfire, Explosion, Fight, Body, Scream, Crash, Horn, Police };
const char* memKindName(MemKind k);

enum MemFlags : uint16_t {
    MemSeen = 1 << 0,
    MemHeard = 1 << 1,
    MemArmed = 1 << 2,      // l'avait une arme à la main
    MemAttackedMe = 1 << 3, // m'a frappé, bousculé, tiré dessus
    MemCrime = 1 << 4,      // je l'ai vu commettre un crime
    MemAimedAtMe = 1 << 5,
    MemBumpedMe = 1 << 6,
    MemInsultedMe = 1 << 7,
    MemHurt = 1 << 8,       // blessé (un autre PNJ) : on peut l'aider
    MemDead = 1 << 9,
    MemInCar = 1 << 10,
};

struct MemoryRecord {
    MemKind kind = MemKind::None;
    uint16_t flags = 0;
    EntityId who = kNoEntity;
    Vec2 pos;              // dernière position connue (estimée si entendue)
    double time = 0;       // dernière mise à jour (s)
    float confidence = 0;  // 1 sûr, 0 oublié
    float threat = 0;      // danger perçu 0..1
    uint8_t count = 0;     // nombre de fois (bousculades répétées...)
};

// Le signalement de Luca qu'un témoin peut donner à la police.
struct WitnessReport {
    bool valid = false;
    uint16_t outfitId = 0;
    uint16_t vehicleLookId = 0;
    bool sawVehicle = false;
    bool masked = false;
    uint8_t crime = 0;      // CrimeType
    Vec2 where;
    double when = 0;        // dernière fois qu'il l'a vu
    double crimeTime = 0;   // moment du crime (sert à ne pas le compter deux fois)
    float confidence = 0;   // baisse avec le temps, la nuit, la distance
    bool reported = false;  // déjà dit à la police
};

struct PedMind {
    static constexpr int kMemories = 8;
    Personality pers;
    Emotions emo;
    MemoryRecord mem[kMemories];
    float thinkTimer = 0;      // prochaine réflexion dans (s)
    double lastThink = 0;
    float playerAwareness = 0; // 0..1 : a remarqué Luca à 1
    float health = 1.f;
    WitnessReport witness;

    MemoryRecord* find(MemKind k, EntityId who);
    const MemoryRecord* find(MemKind k, EntityId who) const;
    MemoryRecord* strongestThreat();
    const MemoryRecord* strongestThreat() const;
    // Ajoute ou met à jour un souvenir (remplace le plus faible si plein).
    MemoryRecord& remember(MemKind k, EntityId who, Vec2 pos, double t, float confidence, uint16_t flags, float threat);
};

} // namespace mai
