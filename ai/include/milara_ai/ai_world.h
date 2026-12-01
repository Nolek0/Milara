// Milara — le monde de l'IA : tous les PNJ, leurs déplacements et (plus tard) leurs décisions.
// Le jeu crée un AiWorld, lui donne le graphe et son WorldView, puis appelle update(dt) à chaque image.
#pragma once
#include "milara_ai/obstacles.h"
#include "agents.h"
#include "driving.h"
#include "nav_graph.h"
#include "pathfinder.h"
#include "population.h"
#include "profiler.h"
#include "rng.h"
#include "settings.h"
#include "traffic.h"
#include "world_view.h"
#include <string>
#include <vector>

namespace mai {

struct AiConfig {
    int maxPeds = 256;
    int maxCars = 160;
    int pathBudget = 2500;     // nœuds explorés par image pour les chemins
    uint64_t seed = 0x4d696c617261ull;
    PerceptionSettings perception;
    DecisionSettings decisions;   // setDefaults() si non chargé
    PopulationSettings population; // enabled = true pour que l'IA gère seule les passants et le trafic
    CombatSettings combat;
    bool policeEnabled = true;     // la police réagit aux crimes de Luca
    bool gangsEnabled = false;     // des membres de clans traînent dans leurs quartiers
    DrivingSettings driving;
    bool decisionsLoaded = false;
};

// Appel à la police par un témoin (lu par le système de police, étape 8).
struct PoliceReport {
    EntityId witness;
    Vec2 where;          // où est le témoin
    WitnessReport info;  // ce qu'il a vu
    double time;
};

// Un événement du jeu gardé quelques secondes (les PNJ réfléchissent chacun à leur rythme).
struct TimedEvent {
    GameEvent e;
    double time;
};

// Un piéton en train de traverser (lu par les voitures).
struct ActiveCrossing {
    uint32_t node, edge;
    int ped;
    Vec2 a, b;                 // segment de traversée
};

// Rectangle que les voitures ne traversent pas.
struct CarBlock {
    Vec2 pos;
    float heading = 0, length = 4.4f, width = 1.9f, speed = 0;
};

class AiWorld {
public:
    bool init(const NavGraph* graph, WorldView* view, const AiConfig& cfg);
    // Carte des obstacles à pied (facultative) : personne ne traverse ses cases pleines.
    void setObstacles(const ObstacleMap* map) { obstacles_ = map; }
    // Voitures du joueur et joueur lui-même : le trafic s'arrête devant.
    void setBlocks(const std::vector<CarBlock>& blocks) { blocks_ = blocks; }
    void update(float dt);

    // ---- Création ----
    int spawnPed(Vec2 pos, float walkSpeed = 1.35f);
    int spawnCar(uint32_t edge, float along, bool forward, int lane = 0);
    void despawnPed(int i);
    void despawnCar(int i);
    // ---- Ordres de déplacement ----
    bool pedGoTo(int i, Vec2 dest, bool urgent = false);           // par le graphe
    void pedWalkStraight(int i, Vec2 dest, float speedFactor);       // en ligne droite
    void pedFlee(int i, Vec2 from, float speedFactor);
    void pedStop(int i);
    bool carGoTo(int i, uint32_t edge, float along, bool urgent = false);
    // ---- Lecture ----
    const std::vector<PedAgent>& peds() const { return peds_; }
    const std::vector<CarAgent>& cars() const { return cars_; }
    std::vector<PedAgent>& pedsMut() { return peds_; }
    std::vector<CarAgent>& carsMut() { return cars_; }
    const NavGraph& graph() const { return *g_; }
    Pathfinder& pathfinder() { return pf_; }
    Profiler& profiler() { return prof_; }
    Rng& rng() { return rng_; }
    double time() const { return time_; }
    WorldView* view() const { return view_; }
    const std::vector<ActiveCrossing>& crossings() const { return crossings_; }
    LightState lightFor(uint32_t node, int group) const;
    int findPed(EntityId id) const;
    int findCar(EntityId id) const;
    // Perception : facteur de visibilité 0..1 d'un point pour ce piéton (cône, distance, lumière, murs).
    float seeFactor(int ped, Vec3 target, float salience) const;
    const std::vector<TimedEvent>& recentEvents() const { return events_; }
    const AiConfig& config() const { return cfg_; }
    // Pousse un événement directement (tests, missions) en plus de ceux du WorldView.
    void pushEvent(const GameEvent& e);
    // Heure du jeu (pour les emplois du temps), à donner chaque image.
    void setTimeOfDay(double hour, int day) { gameHour_ = hour; gameDay_ = day; }
    double gameHour() const { return gameHour_; }
    // Événements produits par l'IA pour le jeu (coups donnés, bousculades, cris...).
    int drainOutgoing(GameEvent* out, int maxCount);
    const std::vector<PoliceReport>& policeReports() const { return reports_; }
    void clearPoliceReports() { reports_.clear(); }
    // Pourquoi ce PNJ fait-il ça ? (texte, pour le menu de debug ; alloue)
    std::string explainPed(int i) const;
    void computeInputs(int i, float* in) const;
    void forceAction(int i, Action a);

    // ---- Combat, clans, police ----
    int spawnCombatant(Vec2 pos, Faction f, CombatRole role, WeaponClass w, int squad = -1);
    int createSquad(Faction f);
    void addToSquad(int squad, int ped);
    void setRelation(Faction a, Faction b, float v);
    float relation(Faction a, Faction b) const;
    const WantedState& wanted() const { return wanted_; }
    void addCrime(EventType type, Vec2 where, bool seenByPolice);
    void setWantedLevel(int level);
    void clearWanted();
    const std::vector<Roadblock>& roadblocks() const { return roadblocks_; }
    bool hostileToPlayer(const PedAgent& p) const;
    const std::vector<Squad>& squads() const { return squads_; }

    // ---- Outils ----
    // Empreinte de l'état complet (positions, vitesses, actions, mémoire) : deux simulations
    // identiques donnent la même empreinte (rejeu, déterminisme).
    uint64_t stateHash() const;
    // Mémoire réservée par l'IA (hors graphe), en octets.
    size_t memoryBytes() const;
    std::string describeCar(int i) const;

    // ---- Conduite avancée ----
    bool setDriveStyle(int car, const std::string& name);
    void carChase(int car, EntityId target, bool ram = true);
    void carFlee(int car, EntityId from);
    void carNormal(int car);
    // Groupe de feu des voitures qui arrivent au nœud par ce tronçon (0xff si pas de feu).
    int signalGroupFor(uint32_t node, uint32_t edge) const;

    // Explication : pourquoi cette voiture attend-elle ? (rempli au prochain update)
    void explainCar(int i) { explainCar_ = i; why_[0] = 0; }
    const char* why() const { return why_; }

    // Statistiques (tests et rapport).
    struct Stats {
        uint64_t pedArrivals = 0, carArrivals = 0, pathFailures = 0, crossings = 0, deadlocks = 0;
        uint64_t thinks = 0, rays = 0, eventsHeard = 0, eventsSeen = 0;
        uint64_t decisions = 0, actionChanges = 0, policeCalls = 0, punchesThrown = 0;
        uint64_t pedSpawns = 0, pedDespawns = 0, carSpawns = 0, carDespawns = 0;
        uint64_t spawnsInView = 0, despawnsInView = 0, groupsSpawned = 0;
        uint64_t horns = 0, overtakes = 0, roadRages = 0, carsAbandoned = 0, dives = 0, recognitions = 0, carsJacked = 0;
        uint64_t shots = 0, hits = 0, hitsOnPlayer = 0, shotsAtPlayer = 0, offscreenHits = 0, flanks = 0, coversTaken = 0;
        uint64_t policeCars = 0, arrests = 0, evaded = 0, maxSimultaneousShooters = 0, deaths = 0;
        uint64_t pullOvers = 0, rams = 0, unstuck = 0, freeDriveFrames = 0;
    } stats;

    // Rayon autour des carrefours (m) : où les piétons se rangent et où les voitures s'arrêtent.
    float crosswalkDistance(uint32_t node, uint32_t edge) const;
    float junctionRadius(uint32_t node, uint32_t edge) const;

private:
    friend struct AiWorldAccess;
    const NavGraph* g_ = nullptr;
    WorldView* view_ = nullptr;
    AiConfig cfg_;
    Pathfinder pf_;
    Profiler prof_;
    Rng rng_;
    double time_ = 0;
    EntityId nextId_ = 1;
    std::vector<PedAgent> peds_;
    std::vector<CarAgent> cars_;
    // Listes de voitures par tronçon et par sens.
    std::vector<int> laneHead_;
    std::vector<uint32_t> touchedLanes_;
    // Grille des piétons (hachage, taille fixe).
    static constexpr int kGridBuckets = 4096;
    static constexpr float kGridCell = 3.f;
    std::vector<int> gridHead_, gridNext_;
    // Grille des voitures (cases de 6 m).
    static constexpr float kCarCell = 6.f;
    std::vector<int> carGridHead_, carGridNext_;
    int carGridKey(int cx, int cz) const { return int((uint32_t(cx) * 73856093u ^ uint32_t(cz) * 19349663u) & uint32_t(kGridBuckets - 1)); }
    std::vector<ActiveCrossing> crossings_;
    std::vector<float> nodeMaxWidth_;
    std::vector<float> linkClear_; // armClearance par lien
    int explainCar_ = -1;
    char why_[256] = {0};
    void noteWhy(int car, const char* fmt, ...) const;

    // Perception
    std::vector<TimedEvent> events_;
    void ingestEvents();
    void updatePerception(float dt);
    void perceive(int i, float dt);
    void feelEvent(int i, const GameEvent& e); // événement qui touche directement ce piéton
    // Décision
    double gameHour_ = 12.0;
    int gameDay_ = 0;
    std::vector<GameEvent> outbox_;
    std::vector<PoliceReport> reports_;
    void decide(int i);
    void enterAction(int i, Action a);
    void runBehavior(int i, float dt);
    void emit(const GameEvent& e);
    bool pickFleeTarget(int i, Vec2 threat, Vec2& out);
    void sayBark(PedAgent& p, Bark b, float cooldown);
    void wander(int i);
    // Réactions (voitures, conducteurs, esquives, reconnaissance)
    void feelCarEvent(int ci, const GameEvent& e);
    void updateReactions(float dt);
    int ejectDriver(int ci, bool removeCar);
    void dodgeCars(float dt);
    // Combat et police
    WantedState wanted_;
    std::vector<Roadblock> roadblocks_;
    std::vector<Squad> squads_;
    size_t reportsDone_ = 0;
    double countedCrimes_[16] = {};  // crimes déjà comptés (moment du crime)
    int countedNext_ = 0;
    bool crimeAlreadyCounted(double crimeTime);
    float policeTimer_ = 0;
    int policeSquad_ = -1;
    void combatDecide(int i);
    void combatTick(int i, float dt);
    void enterCombatAction(int i, CombatAction a);
    bool findCover(int i, Vec2 threat, int mode, int& out);
    bool peekPoint(int cover, Vec2 target, Vec2& out) const;
    void fireAt(int i, float dt);
    void updateCombatTokens(float dt);
    void updatePolice(float dt);
    void updatePoliceCars(float dt);
    bool dispatchPoliceCar();
    void placeRoadblock();
    void spawnGangs();
    bool recognizes(const PedAgent& cop) const;
    void syncCrew();
    // Conduite avancée
    void updateDriving(float dt);
    void freeAdvance(int i, float dt);
    void snapToGraph(int i);
    bool targetState(EntityId id, Vec2& pos, Vec2& vel, float& heading) const;
    // Population
    float popTimer_ = 0, spawnBudget_ = 0;
    void updatePopulation(float dt);
    void routineTick(int i, float dt);
    bool chooseActivity(int i);
    int spawnCitizen(Vec2 at, int archetype, int leader, int slot);
    bool findPoiNear(Vec2 from, const PoiType* types, int nTypes, float radius, uint32_t& out, bool alley);
    int pickArchetype(Zone z);
    void carWander(int i);
    float targetPeds() const;
    float targetCars() const;
public:
    int activeCount() const;
    int activeCarCount() const;
private:
    // Piétons
    void updatePeds(float dt);
    Vec2 aroundObstacles(PedAgent& p, Vec2 target, float dt, int& searches);
    const ObstacleMap* obstacles_ = nullptr;
    std::vector<CarBlock> blocks_;
    std::vector<Vec2> pedBefore_;
    void pedRouteTarget(int i, float dt, Vec2& target, float& speed, bool& hold);
    void buildJunctionWaypoints(PedAgent& p, uint32_t node, int inLink, int outLink, int8_t sideOut);
    void buildMidblockCrossing(PedAgent& p);
    bool pedMayCross(const PedAgent& p, const PedWaypoint& w, float timeNeeded) const;
    Vec2 sidewalkPoint(uint32_t edge, bool forward, float s, int8_t side, float lateral) const;
    void enterPedStep(PedAgent& p, int step, float s);
    void startPedPath(PedAgent& p);
    int gridKey(Vec2 p) const;
    void rebuildPedGrid();
    // Voitures
    void updateCars(float dt);
    void rebuildCarLists();
    float carDesiredAccel(int i, float dt);
    void advanceCar(int i, float dt);
    void placeCar(CarAgent& c) const;
    Vec2 lanePoint(uint32_t edge, bool forward, float s, float lateral, Vec2* dir = nullptr) const;
    bool junctionClear(int i, uint32_t node, uint32_t edgeB, bool fwB, int laneB, EntityId* who = nullptr) const;
    void computeJunctionCurve(CarAgent& c, int laneB) const;
    int chooseLane(const CarAgent& c, int stepIndex) const;
    float turnAngle(const CarAgent& c, int stepIndex) const;
    void startCarPath(CarAgent& c);
    // Points de la trajectoire future (tous les « step » mètres, jusqu'à « look »).
    int futureTrack(const CarAgent& c, Vec2* out, int maxN, float step, float look) const;
    float edgeLen(uint32_t e) const { return g_->edges[e].length; }
    int listIndex(uint32_t edge, bool forward) const { return int(edge * 2 + (forward ? 1 : 0)); }
};

} // namespace mai
