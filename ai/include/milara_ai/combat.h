// Milara — combat, clans et police : factions, relations, armes, couvertures, équipes,
// niveau de recherche (étoiles), barrages.
#pragma once
#include "math.h"
#include "world_view.h"
#include <cstdint>
#include <string>
#include <vector>

namespace mai {

enum class Faction : uint8_t { Civilian, Police, Ferrante, Varrone, Carvelli, Player, Count };
const char* factionName(Faction f);

enum class CombatRole : uint8_t { None, Cop, Gangster, Ally, Pursuer, Guard };

enum class CombatAction : uint8_t {
    None, Hangout, Warn, Hold, Patrol, Search, Chase, TakeCover, ShootFromCover, Shoot, Advance, Flank, Retreat, Reload,
    Arrest, Follow, Melee, Surrender, Count
};
const char* combatActionName(CombatAction a);

struct WeaponStats {
    float range = 30, damage = 0.18f, interval = 0.5f, reload = 1.6f, accuracy = 0.45f;
    int clip = 12;
};

// Ce que porte un PNJ combattant (dans PedAgent::combat).
struct Combatant {
    Faction faction = Faction::Civilian;
    CombatRole role = CombatRole::None;
    WeaponClass weapon = WeaponClass::None;
    int squad = -1;
    CombatAction act = CombatAction::None;
    double actStart = 0;
    EntityId target = kNoEntity;
    Vec2 targetPos;            // dernière position connue de la cible
    double targetSeen = -1e9;  // quand on l'a vue pour la dernière fois
    bool targetVisible = false;
    int cover = -1;            // indice de couverture (graphe), -1 : aucune, -2 : derrière une voiture
    Vec2 coverPos;             // où il s'abrite
    bool inCover = false;
    Vec2 peekPos;              // d'où il se penche pour tirer
    bool hasPeek = false;
    float peek = 0;            // cycle se montrer / se cacher
    float aim = 0;             // temps de visée sur la cible
    float fireTimer = 0;
    int ammo = 0;
    float reloadTimer = 0;
    float morale = 1.f;
    float skill = 0.5f;
    bool token = false;        // a le droit de tirer sur Luca en ce moment
    float tokenTime = 0;
    Vec2 post;                 // poste à garder (gardes, barrages, bande dans son quartier)
    float leash = 25.f;
    float warnTime = 0;
    float arrestTime = 0;
    EntityId vehicle = kNoEntity; // voiture de police / de poursuite
    uint32_t shotsFired = 0, hits = 0;
};

struct Squad {
    bool active = false;
    Faction faction = Faction::Civilian;
    EntityId members[8];
    int count = 0;
    EntityId target = kNoEntity;
    Vec2 targetPos;            // position partagée (radio)
    double targetSeen = -1e9;
};

struct Roadblock {
    bool active = false;
    Vec2 pos;
    float heading = 0;
    uint32_t edge = 0xffffffffu;
    EntityId cars[2] = {kNoEntity, kNoEntity};
    EntityId cops[2] = {kNoEntity, kNoEntity};
};

struct WantedState {
    int level = 0;             // 0 à 5 étoiles
    float heat = 0;
    Vec2 lkp;                  // dernière position connue de Luca
    double lastSeen = -1e9;
    bool seenNow = false;
    float searchRadius = 0;    // zone de recherche autour de lkp (pour la minicarte)
    bool knowOutfit = false, knowVehicle = false;
    uint16_t outfit = 0, vehicle = 0;
    double lastDispatch = -1e9;
    bool arrested = false;
    int roadblockCount = 0;
    float searchTime = 0;      // temps passé à chercher sans voir (policiers sur place)
};

struct PoliceLevel {
    int cars = 1, roadblocks = 0;
    float evade = 25, accuracy = 0.6f;
    int maxShooters = 1;
    bool arrest = true;
};

struct CombatSettings {
    float relation[int(Faction::Count)][int(Faction::Count)] = {};
    Faction territory[4] = {Faction::Civilian, Faction::Civilian, Faction::Civilian, Faction::Civilian};
    int gangDay = 4, gangNight = 9;
    WeaponStats weapons[6];
    float aimTime = 1.4f, playerRunning = 0.55f, playerCrouched = 0.6f, offscreen = 0.25f;
    int gangMaxShooters = 2;
    float tokenHold = 3.f;
    float coverSearch = 22, idealMin = 8, idealMax = 28, flankAngle = 50, retreatHealth = 0.35f;
    // Police
    float crimeHeat[int(EventType::Custom) + 1] = {};
    float assaultCop = 4, copKilled = 8;
    float levelThreshold[5] = {1, 3, 6, 10, 15};
    PoliceLevel levels[5];
    float searchStart = 15, searchGrow = 2.5f, searchMax = 220, darkFactor = 0.75f;
    float reinforceEvery = 12, spawnMin = 130, spawnMax = 230, roadblockRadius = 160, deployDistance = 35;
    float arrestDistance = 2.2f, arrestTime = 1.5f;
};

class Json;
bool loadCombatSettings(const Json& combat, const Json& police, CombatSettings& out, std::string* warnings = nullptr);

} // namespace mai
