// Milara — population : types de passants, emplois du temps, densité par zone, heure et météo,
// apparition et disparition autour de Luca (jamais dans le champ de la caméra), niveau de détail.
#pragma once
#include "agents.h"
#include "mind.h"
#include "nav_graph.h"
#include <string>
#include <vector>

namespace mai {

struct ActivityDef {
    std::string name;
    PoiType places[6];
    int placeCount = 0;
    float durMin = 0.5f, durMax = 1.5f;   // minutes réelles
    PedAnim anim = PedAnim::LookAround;
    bool enters = false;                  // entre dans le bâtiment (disparaît si personne ne regarde)
    bool outside = true;
    bool run = false;                     // y va en courant (jogging)
    bool alley = false;                   // préfère les ruelles (dealers)
    float sitProb = 0.f;
};

struct ScheduleBlock {
    float from = 0, to = 24;
    uint8_t acts[8] = {};
    float weights[8] = {};
    int count = 0;
};

struct ArchetypeDef {
    std::string name;
    float frequency = 1;
    float speedMin = 1.2f, speedMax = 1.5f;
    Personality base;
    float zoneWeight[int(Zone::Count)] = {1, 1, 1, 1};
    ScheduleBlock blocks[12];
    int blockCount = 0;
    uint8_t forbiddenWeather = 0; // bits de Weather
};

struct PopulationSettings {
    bool enabled = false;
    float spawnMin = 55, spawnMax = 140, despawn = 175;
    int detailPeds = 40, detailCars = 25;
    float detailRadius = 120;
    float carSpawnMin = 80, carSpawnMax = 200, carDespawn = 260;
    float maxSpawnsPerSecond = 6;
    float pedsPerHour[24] = {};
    float carsPerHour[24] = {};
    float zonePeds[int(Zone::Count)] = {1, 1, 1, 1};
    float zoneCars[int(Zone::Count)] = {1, 1, 1, 1};
    float weatherPeds[6] = {1, 1, 1, 1, 1, 1};
    float weatherCars[6] = {1, 1, 1, 1, 1, 1};
    float weatherUmbrella[6] = {};
    float alone = 0.7f, couple = 0.2f, group = 0.1f;
    int groupMax = 4;
    std::vector<ArchetypeDef> types;
    std::vector<ActivityDef> activities;
    int activityIndex(const std::string& name) const;
};

class Json;
bool loadPopulationSettings(const Json& j, PopulationSettings& out, std::string* warnings = nullptr);
bool pedAnimFromName(const std::string& s, PedAnim& out);

} // namespace mai
