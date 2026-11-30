// Milara — banc d'essai : un quartier peuplé de piétons et de voitures qui se promènent,
// avec mesure des collisions et des blocages. Sert aux tests et aux images.
#pragma once
#include "city_map.h"
#include "demo_world.h"
#include "milara_ai/ai_world.h"
#include "milara_ai/clock.h"

namespace mai {

struct SimMetrics {
    int carCarHits = 0, pedPedHits = 0, carPedHits = 0, ghostHits = 0;
    int stuckCars = 0, stuckPeds = 0;
    double maxCarWait = 0;
    uint64_t frames = 0;
    double worstFrameMs = 0;
};

bool carsOverlap(const CarAgent& a, const CarAgent& b, float shrink);
bool pedInCar(const PedAgent& p, const CarAgent& c, float shrink);

class SimHarness {
public:
    // Charge la carte et le graphe (une fois par processus, partagés).
    static const CityMap* sharedMap(const std::string& root);
    static const NavGraph* sharedGraph(const std::string& root);

    bool init(const std::string& root, Vec2 center, float radius, uint64_t seed, int maxPeds = 256, int maxCars = 160);
    void populate(int peds, int cars);
    // Une image de simulation (dt en secondes réelles) ; « wander » redonne une destination aux arrivés.
    void step(float dt, bool wander = true);
    void measure(SimMetrics& m);

    DemoWorld* world = nullptr;
    AiWorld ai;
    WorldClock clock;
    Vec2 center;
    float radius = 300;
    Rng rng;
    std::vector<uint32_t> carEdges, pedPois;
    const NavGraph* graph = nullptr;

    ~SimHarness();

    void giveCarDestination(int i);
    void givePedDestination(int i);

private:
    std::vector<uint8_t> prevCarCar_, prevPedPed_;
    std::vector<uint8_t> carHitState_;
};

} // namespace mai
