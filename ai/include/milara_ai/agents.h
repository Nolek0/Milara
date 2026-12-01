// Milara — état des PNJ (piétons et voitures) tel que l'IA le tient.
// Le jeu lit ces structures pour placer les modèles et choisir les animations.
#pragma once
#include "combat.h"
#include "decision.h"
#include "math.h"
#include "mind.h"
#include "pathfinder.h"
#include "world_view.h"
#include <cstdint>

namespace mai {

// Animation que le jeu doit jouer pour un piéton.
enum class PedAnim : uint8_t {
    Idle, Walk, Run, Sprint, Wait,      // déplacement
    Sit, Phone, Talk, Smoke, Drink, Eat, Read, Shop, Work, Film, Wave, Umbrella, Carry, Jog, Sweep, Sell,
    LookAround, Point, Argue, Insult, Shove, Punch, Block, Stumble, Fall, GetUp, Cower, HandsUp,
    Hide, CallPhone, Aim, Shoot, Reload, TakeCover, Injured, Dead, Help, Cheer, Dive, ExitCar, Count
};
const char* pedAnimName(PedAnim a);

// Ce que le PNJ dit (le jeu joue une réplique de voix correspondante).
enum class Bark : uint8_t {
    None, Scream, Insult, Threat, Help, CallPolice, Pain, Surprise, Apology, Plead, Complain, Cheer, Warn, Count
};
const char* barkName(Bark b);

// Un point de passage piéton dans un carrefour.
struct PedWaypoint {
    enum Kind : uint8_t { Walk, CrossStart, CrossEnd };
    Vec2 p;
    uint32_t crossEdge = 0xffffffffu; // route traversée (pour CrossStart)
    uint32_t node = 0xffffffffu;      // carrefour (0xffffffff : traversée en pleine rue)
    uint8_t kind = Walk;
    uint8_t linkIndex = 0;            // branche du carrefour (pour le groupe de feux)
};

struct PedRoute {
    Path path;
    int step = 0;
    float s = 0;          // distance parcourue sur le tronçon, dans le sens de la marche
    int8_t side = 1;      // +1 : trottoir de droite (dans le sens de la marche), -1 : gauche
    float lateral = 0;    // petit écart personnel sur le trottoir
    bool inJunction = false;
    PedWaypoint wps[16];
    int wpCount = 0, wpIndex = 0;
    bool waitingToCross = false;
    float waitTime = 0;
    bool arrived = true;
    Vec2 finalPoint;      // porte ou point d'arrivée
    Pathfinder::Ticket ticket = 0;
    float replanTimer = 0;
};

enum class PedMove : uint8_t {
    None,       // immobile (le comportement décide)
    Route,      // suit un chemin du graphe
    GoTo,       // va droit vers un point (court)
    FleeFrom,   // s'éloigne d'un point
};

struct PedAgent {
    bool active = false;
    EntityId id = kNoEntity;
    Vec2 pos;
    Vec2 vel;
    float heading = 0;
    float height = 0;
    float radius = 0.3f;
    float walkSpeed = 1.35f;    // allure normale de cette personne
    float speedFactor = 1.f;    // 1 marche, ~2.2 course, ~3.2 sprint
    PedMove move = PedMove::None;
    PedRoute route;
    Vec2 target;                // pour GoTo / FleeFrom
    // Contournement d'un obstacle (murs, voitures garées, mobilier).
    static constexpr int kDetour = 10;
    Vec2 detour[kDetour];
    int8_t detourCount = 0, detourIndex = 0;
    Vec2 detourGoal;
    float detourWait = 0;       // temps avant de pouvoir chercher à nouveau
    float pushTime = 0;         // temps passé contre un obstacle
    PedAnim anim = PedAnim::Idle;
    float stuckTime = 0;
    bool onRoad = false;        // sur la chaussée (traversée)
    uint32_t crossingEdge = 0xffffffffu, crossingNode = 0xffffffffu;
    bool detailed = true;       // simulé en détail (près de Luca)
    int16_t carSeat = -1;       // >= 0 : dans une voiture
    PedMind mind;               // perception, mémoire, émotions
    // Décision et comportement.
    Action action = Action::Routine;
    double actionStart = 0;
    double lastUsed[int(Action::Count)] = {};
    float scores[int(Action::Count)] = {};  // dernières notes (pour l'explication)
    EntityId focus = kNoEntity;  // de qui il s'occupe (agresseur, victime...)
    Vec2 focusPos;               // où se passe ce qui l'occupe
    uint8_t phase = 0;           // étape interne du comportement
    float timer = 0;             // minuterie du comportement
    float attackTimer = 0;
    Bark bark = Bark::None;      // réplique à jouer cette image (remise à None ensuite par le jeu)
    float barkCooldown = 0;
    bool hasLookAt = false;
    Vec3 lookAt;                 // où il regarde (tête)
    bool thoughtThisFrame = false;
    bool urgent = false;          // vient d'être touché : peut changer d'action tout de suite
    // Vie en ville (population).
    int8_t archetype = -1;        // type de passant (-1 : placé à la main)
    int8_t activity = -1;         // activité de l'emploi du temps en cours
    bool atActivity = false;      // arrivé, en train de la faire
    float activityTimer = 0;
    PedAnim activityAnim = PedAnim::Idle;
    bool wantsDespawn = false;    // est entré dans un bâtiment
    bool umbrella = false;
    int16_t leader = -1;          // groupe : indice du meneur
    int8_t groupSlot = 0;
    bool detailedThink = true;
    Combatant combat;             // police, membres de clan, alliés (role != None)
    bool managedByPolice = false; // créé par la police : elle le retire
};

// Style de conduite (étape 9 : prudent, pressé, taxi, police...).
struct DriveStyle {
    float speedFactor = 1.0f;   // par rapport à la limite
    float accel = 1.8f;         // m/s2
    float brake = 2.6f;         // freinage confortable
    float headway = 1.3f;       // temps de sécurité (s)
    float minGap = 2.2f;        // distance mini à l'arrêt (m)
    float laneChangeEagerness = 0.5f;
    float hornPatience = 4.f;   // secondes bloqué avant de klaxonner
    bool runsRedLights = false;
    bool ignoresYield = false;
};

enum class CarStop : uint8_t { None, Light, Yield, Pedestrian, Junction, Queue, Parked, Blocked };

struct CarAgent {
    bool active = false;
    EntityId id = kNoEntity;
    Path path;
    int step = 0;
    float s = 0;                // distance sur le tronçon courant, dans le sens de marche
    float speed = 0;
    float accel = 0;
    int lane = 0;
    float lateral = 0;          // décalage latéral actuel (m, + = à droite)
    float targetLateral = 0;
    // Traversée d'un carrefour (courbe de Bézier).
    bool inJunction = false;
    bool committed = false;     // a réservé le carrefour (le nez est déjà dedans)
    uint32_t junctionNode = 0xffffffffu;
    Vec2 jp0, jp1, jp2;
    float ju = 0, jlen = 1, jStartBack = 0;
    int nextLane = 0;
    // Sortie.
    Vec2 pos;
    float heading = 0;
    float height = 0;
    float length = 4.5f, width = 1.85f;
    bool brakeLights = false;
    int8_t indicator = 0;       // -1 gauche, +1 droite
    bool horn = false;
    // Interne.
    DriveStyle style;
    CarStop stopReason = CarStop::None;
    float waitTime = 0;         // temps à l'arrêt
    float yieldTime = 0;
    float laneChangeTimer = 0;
    bool overtaking = false;
    bool arrived = true;
    bool parked = false;
    Pathfinder::Ticket ticket = 0;
    int listNext = -1;          // liste chaînée par tronçon (interne)
    bool detailed = true;
    float hornTimer = 0;
    EntityId blocker = kNoEntity; // voiture (ou piéton) qui nous arrête
    float ghostTimer = 0;
    float pedWait = 0;
    uint8_t pathFails = 0;        // échecs de chemin d'affilée (la population la retire)            // temps passé arrêté devant des piétons         // > 0 : sort d'un interblocage (ignore les autres voitures)
    EntityId driver = kNoEntity;
    bool populated = false;       // créée par la population (elle la gère et la retire)
    // Réactions du conducteur.
    Personality driverPers;
    float driverFear = 0, driverAnger = 0;
    bool panicking = false;       // fuit en voiture (coups de feu...)
    Vec2 panicFrom;
    float reactTimer = 0;
    bool overtakeActive = false;  // en train de doubler une voiture arrêtée
    bool police = false;          // voiture de police
    bool siren = false;
    EntityId crew[2] = {kNoEntity, kNoEntity};
    float policeTimer = 0;
    bool roadblock = false;
    bool managedByPolice = false; // envoyée par la police (elle la retire en fin d'alerte)
    // Conduite avancée (étape 9).
    enum class Mode : uint8_t { Normal, Chase, Flee } mode = Mode::Normal;
    EntityId chaseTarget = kNoEntity; // poursuivi (kPlayerId : Luca)
    EntityId fleeFrom = kNoEntity;
    bool freeDrive = false;       // conduite libre, hors des voies (fin de poursuite, demi-tour)
    Vec2 freeTarget;
    float freeTimer = 0, modeTimer = 0;
    bool ram = false;             // vise l'arrière de la cible pour la percuter
    float pullOver = 0;           // se range pour laisser passer une sirène
    uint8_t unstuckPhase = 0;     // 0 rien, 1 marche arrière, 2 marche avant (demi-tour en plusieurs fois)
    float turnFrom = 0;           // cap au début du demi-tour
    float unstuckTotal = 0;
    uint32_t goalEdge = 0xffffffffu;
    uint32_t blockedEdge = 0xffffffffu; // tronçon bloqué à éviter
    bool blockedForward = true;
    float goalAlong = 0;
    int8_t styleIndex = 1;
    EntityId overtaking_ = kNoEntity;
};

} // namespace mai
