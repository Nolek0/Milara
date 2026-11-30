// Milara — recherche de chemin sur le graphe (A* hiérarchique, étalé sur plusieurs images).
// 1) A* sur les régions de 400 m -> couloir ; 2) A* fin limité au couloir ; 3) A* complet en secours.
// Mémoire réservée une fois au démarrage, aucune allocation ensuite.
#pragma once
#include "nav_graph.h"
#include "profiler.h"
#include <cstdint>
#include <vector>

namespace mai {

enum class PathMode : uint8_t { Car, Ped };

struct PathStep {
    uint32_t edge;
    uint8_t forward; // 1 : on parcourt la route de a vers b
    uint8_t pad[3];
};

struct Path {
    static constexpr int kMaxSteps = 128;
    PathStep steps[kMaxSteps];
    int count = 0;
    float startAlong = 0; // position de départ sur la 1re route (mètres depuis a)
    float goalAlong = 0;  // position d'arrivée sur la dernière route (mètres depuis a)
    bool partial = false; // trop long : à recalculer en arrivant au bout
    bool valid = false;
    float cost = 0;
};

// Où se trouve un point sur le graphe.
struct GraphSpot {
    uint32_t edge = NavGraph::kNone;
    float along = 0;
    int8_t dir = -1; // départ seulement : 1 = vers b, 0 = vers a, -1 = au choix (une voiture ne fait pas demi-tour)
};

class Pathfinder {
public:
    using Ticket = uint32_t;
    static constexpr Ticket kNoTicket = 0;
    enum class Status : uint8_t { Free, Queued, Running, Done, Failed };

    void init(const NavGraph* g, int maxQueue = 64);
    // Demande un chemin. Le résultat arrive plus tard (voir status/result).
    // avoidEdge : tronçon à éviter dans un sens (bloqué), kNone sinon.
    Ticket request(PathMode mode, GraphSpot from, GraphSpot to, uint32_t avoidEdge = NavGraph::kNone, bool avoidForward = true);
    // Calcule tout de suite (pour les tests ou les urgences).
    bool solveNow(PathMode mode, GraphSpot from, GraphSpot to, Path& out);
    // Fait avancer les recherches en attente avec un budget de nœuds explorés.
    void update(int expansionBudget, Profiler* prof = nullptr);
    Status status(Ticket t) const;
    // Copie le résultat et libère la place. Renvoie faux si pas prêt ou échec.
    bool take(Ticket t, Path& out);
    void cancel(Ticket t);
    int queued() const;
    uint64_t totalExpansions() const { return totalExpansions_; }

    // Coût d'un tronçon pour un mode (secondes pour les voitures, mètres pour les piétons).
    float edgeCost(PathMode mode, uint32_t edge, bool forward) const;
    bool usable(PathMode mode, uint32_t edge, bool forward) const;

private:
    struct Request {
        Ticket ticket = 0;
        Status status = Status::Free;
        PathMode mode = PathMode::Car;
        GraphSpot from, to;
        Path result;
        int phase = 0; // 0 régions, 1 couloir, 2 complet
        uint32_t avoidEdge = NavGraph::kNone;
        bool avoidForward = true;
    };
    const NavGraph* g_ = nullptr;
    std::vector<Request> queue_;
    Ticket nextTicket_ = 1;
    int active_ = -1;
    uint64_t totalExpansions_ = 0;

    // État de l'A* en cours.
    std::vector<float> gCost_;
    std::vector<uint32_t> parentLink_; // indice de lien utilisé pour arriver
    std::vector<uint32_t> stamp_;
    std::vector<uint8_t> closed_;
    uint32_t stampId_ = 0;
    struct HeapItem { float f; uint32_t node; };
    std::vector<HeapItem> heap_;
    int heapSize_ = 0;
    // Couloir de régions.
    std::vector<uint8_t> regionAllowed_;
    std::vector<std::vector<uint16_t>> regionAdj_;
    std::vector<float> regionG_;
    std::vector<int> regionParent_;
    std::vector<uint8_t> regionClosed_;
    bool useCorridor_ = false;
    uint32_t goalA_ = 0, goalB_ = 0;
    float goalCostA_ = 0, goalCostB_ = 0;
    Vec2 goalPos_;
    float heuristicScale_ = 1.f;

    void heapPush(float f, uint32_t n);
    uint32_t heapPop();
    void beginSearch(Request& r, bool corridor);
    bool buildCorridor(const Request& r);
    // Renvoie 1 trouvé, -1 échec, 0 pas fini.
    int step(Request& r, int& budget);
    void touch(uint32_t n);
    void extract(Request& r, uint32_t endNode);
    float heuristic(uint32_t n) const;
};

} // namespace mai
