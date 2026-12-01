#include "milara_ai/ai_world.h"
#include <chrono>

namespace mai {

const char* pedAnimName(PedAnim a) {
    static const char* n[] = {"idle", "walk", "run", "sprint", "wait", "sit", "phone", "talk", "smoke", "drink", "eat", "read",
                              "shop", "work", "film", "wave", "umbrella", "carry", "jog", "sweep", "sell", "look_around",
                              "point", "argue", "insult", "shove", "punch", "block", "stumble", "fall", "get_up", "cower",
                              "hands_up", "hide", "call_phone", "aim", "shoot", "reload", "take_cover", "injured", "dead",
                              "help", "cheer", "dive", "exit_car"};
    static_assert(sizeof(n) / sizeof(n[0]) == size_t(PedAnim::Count), "noms des animations");
    return int(a) < int(PedAnim::Count) ? n[int(a)] : "?";
}

bool AiWorld::init(const NavGraph* graph, WorldView* view, const AiConfig& cfg) {
    g_ = graph;
    view_ = view;
    cfg_ = cfg;
    rng_.reseed(cfg.seed, 7);
    pf_.init(graph, 256);
    peds_.assign(size_t(cfg.maxPeds), PedAgent());
    cars_.assign(size_t(cfg.maxCars), CarAgent());
    laneHead_.assign(graph->edges.size() * 2, -1);
    touchedLanes_.clear();
    touchedLanes_.reserve(size_t(cfg.maxCars) * 4);
    gridHead_.assign(kGridBuckets, -1);
    gridNext_.assign(size_t(cfg.maxPeds), -1);
    carGridHead_.assign(kGridBuckets, -1);
    carGridNext_.assign(size_t(cfg.maxCars), -1);
    crossings_.clear();
    crossings_.reserve(size_t(cfg.maxPeds));
    events_.clear();
    events_.reserve(256);
    outbox_.clear();
    outbox_.reserve(256);
    reports_.clear();
    reports_.reserve(64);
    if (!cfg_.decisionsLoaded) cfg_.decisions.setDefaults();
    if (cfg_.driving.styleCount == 0) {
        cfg_.driving.styleNames[0] = "normal";
        cfg_.driving.styles[0] = DriveStyle();
        cfg_.driving.styleCount = 1;
    }
    wanted_ = WantedState();
    roadblocks_.clear();
    roadblocks_.reserve(8);
    squads_.clear();
    squads_.reserve(64);
    reportsDone_ = 0;
    policeSquad_ = -1;
    for (double& t : countedCrimes_) t = 0;
    countedNext_ = 0;
    // Armes par défaut si combat.json n'est pas chargé.
    if (cfg_.combat.weapons[int(WeaponClass::Pistol)].clip == 12 && cfg_.combat.weapons[int(WeaponClass::Melee)].range == 30) {
        WeaponStats& m = cfg_.combat.weapons[int(WeaponClass::Melee)];
        m.range = 2.f; m.damage = 0.12f; m.interval = 0.9f; m.clip = 0; m.accuracy = 0.8f;
    }
    nodeMaxWidth_.assign(graph->nodes.size(), 0);
    for (uint32_t n = 0; n < graph->nodes.size(); ++n) {
        const NavLink* l = graph->linksOf(n);
        float w = 0;
        for (int k = 0; k < graph->nodes[n].linkCount; ++k) w = maxf(w, graph->edges[l[k].edge].width);
        nodeMaxWidth_[n] = w;
    }
    linkClear_.assign(graph->links.size(), 0.f);
    for (uint32_t n = 0; n < graph->nodes.size(); ++n)
        for (int k = 0; k < graph->nodes[n].linkCount; ++k)
            linkClear_[graph->nodes[n].firstLink + uint32_t(k)] = graph->armClearance(n, k);
    time_ = 0;
    return true;
}

float AiWorld::crosswalkDistance(uint32_t node, uint32_t edge) const {
    const NavNode& n = g_->nodes[node];
    if (n.linkCount < 3) return 0.f;
    const NavLink* L = g_->linksOf(node);
    for (int k = 0; k < n.linkCount; ++k)
        if (L[k].edge == edge) return linkClear_[n.firstLink + uint32_t(k)];
    return minf(nodeMaxWidth_[node] * 0.5f + 2.5f, g_->edges[edge].length * 0.45f);
}

float AiWorld::junctionRadius(uint32_t node, uint32_t edge) const {
    const NavNode& n = g_->nodes[node];
    float len = g_->edges[edge].length;
    if (n.linkCount >= 3) return minf(crosswalkDistance(node, edge) + 2.0f, len * 0.45f);
    if (n.linkCount == 1 || n.carLinks <= 1) return minf(5.f, len * 0.4f);
    return minf(4.f, len * 0.3f);
}

LightState AiWorld::lightFor(uint32_t node, int group) const {
    const NavNode& n = g_->nodes[node];
    if (n.signal == 0xffff) return LightState();
    return signalState(g_->signals[n.signal], group, time_);
}

int AiWorld::signalGroupFor(uint32_t node, uint32_t edge) const {
    const NavNode& n = g_->nodes[node];
    if (n.signal == 0xffff) return 0xff;
    const NavLink* l = g_->linksOf(node);
    for (int k = 0; k < n.linkCount; ++k)
        if (l[k].edge == edge) return l[k].signalGroup;
    return 0xff;
}

int AiWorld::spawnPed(Vec2 pos, float walkSpeed) {
    if (obstacles_) {
        pos = obstacles_->nearestFree(pos, 30.f);
        if (obstacles_->blocked(pos)) return -1; // endroit ferme : personne n'y nait
    }
    for (size_t i = 0; i < peds_.size(); ++i) {
        if (peds_[i].active) continue;
        PedAgent& p = peds_[i];
        p = PedAgent();
        p.active = true;
        p.id = nextId_++;
        p.pos = pos;
        p.walkSpeed = walkSpeed;
        p.route.lateral = rng_.range(-0.45f, 0.45f);
        p.heading = rng_.range(-kPi, kPi);
        // Personnalité au hasard (la population la remplacera selon le type de passant).
        Personality& pe = p.mind.pers;
        pe.bravery = clampf(0.45f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        pe.aggression = clampf(0.3f + rng_.gaussian() * 0.18f, 0.f, 1.f);
        pe.curiosity = clampf(0.5f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        pe.civic = clampf(0.5f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        pe.nervousness = clampf(0.4f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        pe.sociability = clampf(0.5f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        p.mind.thinkTimer = rng_.range(0.f, 0.25f); // réflexions étalées dans le temps
        p.mind.lastThink = time_;
        return int(i);
    }
    return -1;
}

int AiWorld::spawnCar(uint32_t edge, float along, bool forward, int lane) {
    for (size_t i = 0; i < cars_.size(); ++i) {
        if (cars_[i].active) continue;
        CarAgent& c = cars_[i];
        c = CarAgent();
        c.active = true;
        c.id = nextId_++;
        c.path.count = 1;
        c.path.steps[0] = {edge, uint8_t(forward ? 1 : 0), {0, 0, 0}};
        c.path.goalAlong = forward ? edgeLen(edge) : 0.f;
        c.path.valid = true;
        c.step = 0;
        c.s = forward ? along : edgeLen(edge) - along;
        int lanes = forward ? g_->edges[edge].lanesAB : g_->edges[edge].lanesBA;
        c.lane = lane < lanes ? lane : lanes - 1;
        c.lateral = c.targetLateral = g_->laneOffset(edge, forward, c.lane);
        c.arrived = true;
        c.driverPers.bravery = clampf(0.5f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        c.driverPers.aggression = clampf(0.35f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        c.driverPers.nervousness = clampf(0.4f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        c.driverPers.civic = clampf(0.5f + rng_.gaussian() * 0.2f, 0.f, 1.f);
        c.style.hornPatience = lerpf(7.f, 2.5f, c.driverPers.aggression);
        placeCar(c);
        return int(i);
    }
    return -1;
}

void AiWorld::despawnPed(int i) {
    if (peds_[size_t(i)].route.ticket) pf_.cancel(peds_[size_t(i)].route.ticket);
    peds_[size_t(i)].active = false;
}

void AiWorld::despawnCar(int i) {
    if (cars_[size_t(i)].ticket) pf_.cancel(cars_[size_t(i)].ticket);
    cars_[size_t(i)].active = false;
}

int AiWorld::findPed(EntityId id) const {
    for (int i = 0; i < int(peds_.size()); ++i)
        if (peds_[size_t(i)].active && peds_[size_t(i)].id == id) return i;
    return -1;
}

int AiWorld::findCar(EntityId id) const {
    for (int i = 0; i < int(cars_.size()); ++i)
        if (cars_[size_t(i)].active && cars_[size_t(i)].id == id) return i;
    return -1;
}

bool AiWorld::pedGoTo(int i, Vec2 dest, bool urgent) {
    PedAgent& p = peds_[size_t(i)];
    GraphSpot from, to;
    from.edge = g_->nearestEdge(p.pos, 60.f, EdgePeds, &from.along);
    to.edge = g_->nearestEdge(dest, 80.f, EdgePeds, &to.along);
    if (from.edge == NavGraph::kNone || to.edge == NavGraph::kNone) return false;
    if (p.route.ticket) pf_.cancel(p.route.ticket);
    p.route.finalPoint = obstacles_ ? obstacles_->nearestFree(dest, 30.f) : dest;
    if (urgent) {
        Path path;
        if (!pf_.solveNow(PathMode::Ped, from, to, path)) { stats.pathFailures++; return false; }
        p.route.path = path;
        p.route.ticket = 0;
        startPedPath(p);
    } else {
        p.route.ticket = pf_.request(PathMode::Ped, from, to);
        p.route.path.valid = false;
        // File pleine : l'appelant redemandera plus tard.
        p.route.arrived = p.route.ticket == 0;
        if (!p.route.ticket) return false;
    }
    p.move = PedMove::Route;
    return true;
}

void AiWorld::pedWalkStraight(int i, Vec2 dest, float speedFactor) {
    PedAgent& p = peds_[size_t(i)];
    p.move = PedMove::GoTo;
    p.target = dest;
    p.speedFactor = speedFactor;
}

void AiWorld::pedFlee(int i, Vec2 from, float speedFactor) {
    PedAgent& p = peds_[size_t(i)];
    p.move = PedMove::FleeFrom;
    p.target = from;
    p.speedFactor = speedFactor;
}

void AiWorld::pedStop(int i) {
    PedAgent& p = peds_[size_t(i)];
    p.move = PedMove::None;
    if (p.route.ticket) { pf_.cancel(p.route.ticket); p.route.ticket = 0; }
}

bool AiWorld::carGoTo(int i, uint32_t edge, float along, bool urgent) {
    CarAgent& c = cars_[size_t(i)];
    if (c.inJunction) return false; // on attend d'être sorti du carrefour
    const PathStep& cur = c.path.steps[c.step];
    GraphSpot from, to;
    from.edge = cur.edge;
    from.along = cur.forward ? c.s : edgeLen(cur.edge) - c.s;
    from.dir = int8_t(cur.forward);
    to.edge = edge;
    to.along = along;
    if (c.ticket) pf_.cancel(c.ticket);
    c.ticket = 0;
    if (urgent) {
        Path path;
        if (!pf_.solveNow(PathMode::Car, from, to, path)) { stats.pathFailures++; return false; }
        c.path = path;
        startCarPath(c);
        return true;
    }
    c.ticket = pf_.request(PathMode::Car, from, to);
    return c.ticket != 0;
}

void AiWorld::update(float dt) {
    if (dt <= 0) return;
    prof_.beginFrame();
    auto t0 = std::chrono::steady_clock::now();
    time_ += dt;
    pf_.update(cfg_.pathBudget, &prof_);
    // Récupère les chemins prêts.
    for (auto& p : peds_) {
        if (!p.active || !p.route.ticket) continue;
        Pathfinder::Status st = pf_.status(p.route.ticket);
        if (st == Pathfinder::Status::Done) {
            pf_.take(p.route.ticket, p.route.path);
            p.route.ticket = 0;
            startPedPath(p);
        } else if (st == Pathfinder::Status::Failed || st == Pathfinder::Status::Free) {
            Path dummy;
            pf_.take(p.route.ticket, dummy);
            p.route.ticket = 0;
            p.route.arrived = true;
            stats.pathFailures++;
        }
    }
    for (auto& c : cars_) {
        if (!c.active || !c.ticket || c.inJunction) continue;
        Pathfinder::Status st = pf_.status(c.ticket);
        if (st == Pathfinder::Status::Done) {
            Path path;
            pf_.take(c.ticket, path);
            c.ticket = 0;
            // La voiture a avancé pendant le calcul : on recolle le chemin à sa position.
            if (path.valid && path.steps[0].edge == c.path.steps[c.step].edge &&
                path.steps[0].forward == c.path.steps[c.step].forward) {
                c.path = path;
                startCarPath(c);
                c.pathFails = 0;
            }
        } else if (st == Pathfinder::Status::Failed || st == Pathfinder::Status::Free) {
            Path dummy;
            pf_.take(c.ticket, dummy);
            c.ticket = 0;
            stats.pathFailures++;
            if (c.pathFails < 255) c.pathFails++;
        }
    }
    updatePopulation(dt);
    rebuildCarLists();
    rebuildPedGrid();
    ingestEvents();
    updatePerception(dt);
    updatePolice(dt);
    updateReactions(dt);
    updateDriving(dt);
    dodgeCars(dt);
    // Comportements (ordres de déplacement, animations) avant le déplacement.
    for (int i = 0; i < int(peds_.size()); ++i)
        if (peds_[size_t(i)].active) runBehavior(i, dt);
    updateCars(dt);
    syncCrew();
    updatePeds(dt);
    prof_.addTime(AiSystem::Total, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    prof_.endFrame();
}

} // namespace mai
