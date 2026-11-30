// Milara — police : crimes, étoiles, dernière position connue, zone de recherche, voitures de
// patrouille (renforts), barrages, descente de voiture, perte de vue, arrestation. Bandes de quartier.
#include "milara_ai/ai_world.h"
#include <chrono>
#include <cmath>

namespace mai {

static int levelForHeat(const CombatSettings& cs, float heat) {
    int lvl = 0;
    for (int k = 0; k < 5; ++k)
        if (heat >= cs.levelThreshold[k]) lvl = k + 1;
    return lvl;
}

void AiWorld::addCrime(EventType type, Vec2 where, bool seenByPolice) {
    if (!cfg_.policeEnabled) return;
    const CombatSettings& cs = cfg_.combat;
    float h = cs.crimeHeat[int(type)] * (seenByPolice ? 1.2f : 0.7f);
    if (h <= 0.f) return;
    wanted_.heat += h;
    int lvl = levelForHeat(cs, wanted_.heat);
    if (lvl > wanted_.level) wanted_.level = lvl;
    if (seenByPolice || wanted_.lastSeen < time_ - 5.0) {
        wanted_.lkp = where;
        if (seenByPolice) { wanted_.lastSeen = time_; wanted_.seenNow = true; }
        else if (wanted_.lastSeen < 0) wanted_.lastSeen = time_ - 2.0;
    }
    wanted_.arrested = false;
}

bool AiWorld::crimeAlreadyCounted(double crimeTime) {
    for (double t : countedCrimes_)
        if (t != 0 && std::fabs(t - crimeTime) < 0.05) return true;
    countedCrimes_[countedNext_] = crimeTime;
    countedNext_ = (countedNext_ + 1) % 16;
    return false;
}

void AiWorld::setWantedLevel(int level) {
    const CombatSettings& cs = cfg_.combat;
    level = level < 0 ? 0 : (level > 5 ? 5 : level);
    if (level == 0) { clearWanted(); return; }
    wanted_.level = level;
    wanted_.heat = cs.levelThreshold[level - 1];
    if (view_) { wanted_.lkp = flat(view_->player().position); wanted_.lastSeen = time_; }
}

void AiWorld::clearWanted() {
    wanted_ = WantedState();
    // Les policiers repartent (la population / la police les retire hors de la vue).
    for (PedAgent& p : peds_)
        if (p.active && p.combat.role == CombatRole::Cop) { p.combat.target = kNoEntity; p.combat.token = false; }
    for (Roadblock& r : roadblocks_) r.active = false;
}

// Un policier reconnaît-il Luca ?
bool AiWorld::recognizes(const PedAgent& cop) const {
    if (wanted_.level <= 0 || !view_) return false;
    PlayerState pl = view_->player();
    Vec2 P = flat(pl.position);
    // Il l'a vu commettre un crime, ou il le suit des yeux depuis peu.
    if (cop.mind.witness.valid) return true;
    if (time_ - wanted_.lastSeen < 6.0) return true;
    // Dans la zone de recherche, quelqu'un qui correspond au signalement.
    bool inZone = dist(P, wanted_.lkp) < wanted_.searchRadius + 30.f;
    bool matches = (wanted_.knowOutfit && !pl.masked && !pl.inVehicle && pl.outfitId == wanted_.outfit) ||
                   (wanted_.knowVehicle && pl.inVehicle && pl.vehicleLookId == wanted_.vehicle);
    bool noDescription = !wanted_.knowOutfit && !wanted_.knowVehicle;
    if (matches) return true;
    // Sans signalement, la police sait seulement où chercher : la personne trouvée dans la zone.
    if (noDescription && inZone) return true;
    return false;
}

void AiWorld::syncCrew() {
    for (CarAgent& c : cars_) {
        if (!c.active || !c.police) continue;
        for (int k = 0; k < 2; ++k) {
            int pi = findPed(c.crew[k]);
            if (pi < 0) { c.crew[k] = kNoEntity; continue; }
            PedAgent& p = peds_[size_t(pi)];
            if (p.carSeat < 0) continue;
            p.pos = c.pos + rightOf(dirOf(c.heading)) * (k == 0 ? -0.45f : 0.45f);
            p.heading = c.heading;
            p.vel = dirOf(c.heading) * c.speed;
        }
    }
}

bool AiWorld::dispatchPoliceCar() {
    const CombatSettings& cs = cfg_.combat;
    if (policeSquad_ < 0 || !squads_[size_t(policeSquad_)].active) policeSquad_ = createSquad(Faction::Police);
    for (int tries = 0; tries < 16; ++tries) {
        float ang = rng_.range(-kPi, kPi), d = rng_.range(cs.spawnMin, cs.spawnMax);
        int sec = g_->sectorOf(wanted_.lkp + dirOf(ang) * d);
        if (sec < 0) continue;
        const Sector& s = g_->sectors[size_t(sec)];
        if (!s.edgeCount) continue;
        uint32_t e = s.firstEdge + rng_.below(s.edgeCount);
        const NavEdge& ed = g_->edges[e];
        if (!(ed.flags & EdgeCars) || (ed.flags & (EdgeIsolated | EdgeNoTraffic | EdgeElevated)) || ed.length < 12.f) continue;
        float along = ed.length * 0.5f;
        Vec2 q = g_->pointAt(e, along);
        if (view_ && (view_->visibleToCamera(lift(q, 0), 4.f) || dist(q, flat(view_->player().position)) < 90.f)) continue;
        bool crowded = false;
        for (const CarAgent& o : cars_) if (o.active && distSq(o.pos, q) < 14.f * 14.f) { crowded = true; break; }
        if (crowded) continue;
        int ci = spawnCar(e, along, (ed.flags & EdgeOneWay) ? true : rng_.chance(0.5f), 0);
        if (ci < 0) return false;
        CarAgent& c = cars_[size_t(ci)];
        c.police = true;
        c.siren = true;
        c.populated = false;
        c.managedByPolice = true;
        c.style.speedFactor = 1.45f;
        c.style.runsRedLights = true;
        c.style.accel = 3.f;
        c.style.headway = 0.9f;
        c.driverPers.bravery = 0.9f;
        WeaponClass w = wanted_.level >= 4 ? WeaponClass::Rifle : (wanted_.level == 3 && rng_.chance(0.5f) ? WeaponClass::Shotgun : WeaponClass::Pistol);
        for (int k = 0; k < 2; ++k) {
            int pi = spawnCombatant(c.pos, Faction::Police, CombatRole::Cop, w, policeSquad_);
            if (pi < 0) break;
            PedAgent& p = peds_[size_t(pi)];
            p.carSeat = int16_t(k);
            p.managedByPolice = true;
            p.mind.pers.civic = 1.f;
            p.combat.vehicle = c.id;
            c.crew[k] = p.id;
        }
        c.policeTimer = 0;
        stats.policeCars++;
        // Direction : la dernière position connue.
        float a2;
        uint32_t te = g_->nearestDriveEdge(wanted_.lkp, 80.f, &a2);
        if (te != NavGraph::kNone) carGoTo(ci, te, a2, true);
        return true;
    }
    return false;
}

void AiWorld::placeRoadblock() {
    const CombatSettings& cs = cfg_.combat;
    for (int tries = 0; tries < 24; ++tries) {
        float ang = rng_.range(-kPi, kPi);
        bool spaced = true;
        for (const Roadblock& r : roadblocks_)
            if (r.active && std::fabs(wrapAngle(headingOf(r.pos - wanted_.lkp) - ang)) < 0.9f) spaced = false;
        if (!spaced) continue;
        Vec2 q = wanted_.lkp + dirOf(ang) * cs.roadblockRadius;
        float along;
        uint32_t e = g_->nearestDriveEdge(q, 40.f, &along);
        if (e == NavGraph::kNone) continue;
        const NavEdge& ed = g_->edges[e];
        if (ed.flags & (EdgeIsolated | EdgeElevated | EdgeNoTraffic)) continue;
        Vec2 dir;
        Vec2 c = g_->pointAt(e, along, &dir);
        if (view_ && (view_->visibleToCamera(lift(c, 0), 6.f) || dist(c, flat(view_->player().position)) < 60.f)) continue;
        bool crowded = false;
        for (const CarAgent& o : cars_) if (o.active && distSq(o.pos, c) < 12.f * 12.f) { crowded = true; break; }
        if (crowded) continue;
        Roadblock rb;
        rb.active = true;
        rb.pos = c;
        rb.heading = headingOf(dir) + kPi * 0.5f;
        rb.edge = e;
        // Deux voitures en travers de la route, deux policiers derrière.
        for (int k = 0; k < 2; ++k) {
            int ci = spawnCar(e, clampf(along + (k ? 3.f : -3.f), 1.f, ed.length - 1.f), true, 0);
            if (ci < 0) break;
            CarAgent& car = cars_[size_t(ci)];
            car.police = true;
            car.parked = true;
            car.roadblock = true;
            car.managedByPolice = true;
            car.lateral = car.targetLateral = (k ? 1.f : -1.f) * ed.width * 0.22f;
            placeCar(car);
            car.heading = rb.heading + (k ? 0.15f : -0.15f);
            rb.cars[k] = car.id;
            Vec2 behind = c - normalizeOr(wanted_.lkp - c, dir) * 4.f + rightOf(dir) * (k ? 2.f : -2.f);
            int pi = spawnCombatant(behind, Faction::Police, CombatRole::Cop, wanted_.level >= 4 ? WeaponClass::Rifle : WeaponClass::Pistol, policeSquad_);
            if (pi >= 0) {
                peds_[size_t(pi)].managedByPolice = true;
                peds_[size_t(pi)].combat.post = behind;
                peds_[size_t(pi)].combat.leash = 6.f;
                rb.cops[k] = peds_[size_t(pi)].id;
            }
        }
        for (Roadblock& r : roadblocks_) if (!r.active) { r = rb; wanted_.roadblockCount++; return; }
        if (roadblocks_.size() < 8) { roadblocks_.push_back(rb); wanted_.roadblockCount++; }
        return;
    }
}

void AiWorld::updatePoliceCars(float dt) {
    const CombatSettings& cs = cfg_.combat;
    PlayerState pl = view_->player();
    Vec2 P = flat(pl.position);
    for (int ci = 0; ci < int(cars_.size()); ++ci) {
        CarAgent& c = cars_[size_t(ci)];
        if (!c.active || !c.police || c.roadblock || !c.managedByPolice) continue;
        c.policeTimer += dt;
        int aboard = 0;
        for (int k = 0; k < 2; ++k) {
            int pi = findPed(c.crew[k]);
            if (pi >= 0 && peds_[size_t(pi)].carSeat >= 0) ++aboard;
        }
        if (!aboard) { c.siren = false; continue; }
        if (wanted_.level == 0) {
            // Fin de l'alerte : sirène coupée, on repart.
            c.siren = false;
            if (c.arrived && !c.ticket) carWander(ci);
            continue;
        }
        Vec2 target = wanted_.seenNow ? P : wanted_.lkp;
        float d = dist(c.pos, target);
        bool playerOnFoot = !pl.inVehicle;
        // Descente de voiture près de la cible (si Luca est à pied, ou arrêté).
        if ((d < cs.deployDistance && (playerOnFoot || length(pl.velocity) < 2.f)) || (c.arrived && d < 60.f)) {
            c.parked = true;
            c.siren = true;
            Vec2 f = dirOf(c.heading);
            for (int k = 0; k < 2; ++k) {
                int pi = findPed(c.crew[k]);
                if (pi < 0) continue;
                PedAgent& p = peds_[size_t(pi)];
                if (p.carSeat < 0) continue;
                p.carSeat = -1;
                p.pos = c.pos + rightOf(f) * (k == 0 ? -(c.width * 0.5f + 0.6f) : (c.width * 0.5f + 0.6f));
                p.anim = PedAnim::ExitCar;
                p.mind.thinkTimer = 0.4f;
                p.combat.cover = -1;
                p.combat.act = CombatAction::None;
            }
            continue;
        }
        // Luca en voiture et en vue : vraie poursuite (rues puis conduite libre, percussion à 3 étoiles et plus).
        if (wanted_.seenNow && pl.inVehicle) {
            if (c.mode != CarAgent::Mode::Chase) carChase(ci, kPlayerId, wanted_.level >= 3);
            continue;
        }
        if (c.mode == CarAgent::Mode::Chase && !wanted_.seenNow) { carNormal(ci); c.style.speedFactor = 1.45f; c.style.runsRedLights = true; }
        // Poursuite : on recalcule le trajet vers la cible régulièrement.
        if (c.policeTimer > 1.5f && !c.inJunction && !c.committed) {
            c.policeTimer = 0;
            float along;
            uint32_t te = g_->nearestDriveEdge(target, 80.f, &along);
            if (te != NavGraph::kNone && (c.arrived || dist(target, g_->pointAt(c.path.steps[c.path.count - 1].edge, c.path.goalAlong)) > 20.f))
                carGoTo(ci, te, along, true);
        }
    }
}

void AiWorld::spawnGangs() {
    const CombatSettings& cs = cfg_.combat;
    if (!cfg_.gangsEnabled || !view_) return;
    Vec2 P = flat(view_->player().position);
    uint32_t n = g_->nearestNode(P, 200.f, 0);
    if (n == NavGraph::kNone) return;
    Faction f = cs.territory[g_->nodes[n].zone];
    if (f == Faction::Civilian) return;
    bool night = gameHour_ >= 20.0 || gameHour_ < 5.0;
    int want = night ? cs.gangNight : cs.gangDay;
    int have = 0;
    for (const PedAgent& p : peds_) have += p.active && p.combat.role == CombatRole::Gangster && dist(p.pos, P) < 180.f;
    if (have + 2 > want) return;
    // Une petite bande devant un bar, un club ou un entrepôt du quartier.
    static const PoiType places[] = {PoiType::Bar, PoiType::Club, PoiType::Warehouse, PoiType::Garage};
    uint32_t poi;
    for (int tries = 0; tries < 6; ++tries) {
        if (!findPoiNear(P + dirOf(rng_.range(-kPi, kPi)) * 90.f, places, 4, 70.f, poi, true)) continue;
        Vec2 door = g_->pois[poi].door;
        if (dist(door, P) < 60.f || view_->visibleToCamera(lift(door, 0), 3.f)) continue;
        int sq = createSquad(f);
        int size = rng_.range(2, 4);
        for (int k = 0; k < size; ++k) {
            Vec2 at = door + Vec2(rng_.range(-1.5f, 1.5f), rng_.range(-1.5f, 1.5f));
            WeaponClass w = rng_.chance(0.6f) ? WeaponClass::Pistol : WeaponClass::Melee;
            int pi = spawnCombatant(at, f, CombatRole::Gangster, w, sq);
            if (pi < 0) break;
            PedAgent& p = peds_[size_t(pi)];
            p.combat.post = door;
            p.combat.leash = 20.f;
            p.combat.act = CombatAction::Hangout;
            p.archetype = -1;
            p.managedByPolice = true; // retiré hors de la vue comme les policiers
        }
        return;
    }
}

void AiWorld::updatePolice(float dt) {
    if (!view_) return;
    auto t0 = std::chrono::steady_clock::now();
    const CombatSettings& cs = cfg_.combat;
    syncCrew();
    updateCombatTokens(dt);
    policeTimer_ += dt;
    if (policeTimer_ < 0.25f) return;
    float step = policeTimer_;
    policeTimer_ = 0;
    PlayerState pl = view_->player();
    Vec2 P = flat(pl.position);
    if (cfg_.policeEnabled) {
        // ---- Appels des témoins ----
        if (reportsDone_ > reports_.size()) reportsDone_ = 0;
        for (; reportsDone_ < reports_.size(); ++reportsDone_) {
            const PoliceReport& r = reports_[reportsDone_];
            // Plusieurs témoins du même crime, ou un témoin qui revoit Luca : seule la position change.
            if (crimeAlreadyCounted(r.info.crimeTime)) {
                if (r.info.when > wanted_.lastSeen && !wanted_.seenNow && wanted_.level > 0) { wanted_.lkp = r.info.where; wanted_.lastSeen = r.info.when; wanted_.searchTime = 0; }
            } else addCrime(EventType(r.info.crime), r.info.where, false);
            if (r.info.confidence > 0.4f && !r.info.masked) {
                if (r.info.sawVehicle) { wanted_.knowVehicle = true; wanted_.vehicle = r.info.vehicleLookId; }
                else { wanted_.knowOutfit = true; wanted_.outfit = r.info.outfitId; }
            }
        }
        // ---- Crimes vus par un policier, attaques contre la police ----
        for (PedAgent& p : peds_) {
            if (!p.active || p.combat.role != CombatRole::Cop) continue;
            WitnessReport& w = p.mind.witness;
            if (w.valid && !w.reported) {
                w.reported = true;
                if (!crimeAlreadyCounted(w.crimeTime)) addCrime(EventType(w.crime), w.where, true);
                else { wanted_.lkp = w.where; wanted_.lastSeen = time_; }
                wanted_.knowOutfit = !w.masked;
                wanted_.outfit = w.outfitId;
            }
        }
        for (const TimedEvent& te : events_) {
            if (te.time < time_ - step - 1e-6 || te.e.source != kPlayerId) continue;
            int ti = findPed(te.e.target);
            if (ti < 0 || peds_[size_t(ti)].combat.role != CombatRole::Cop) continue;
            bool killed = peds_[size_t(ti)].mind.health <= 0.f;
            wanted_.heat += killed ? cs.copKilled : cs.assaultCop;
            wanted_.level = std::max(wanted_.level, levelForHeat(cs, wanted_.heat));
            wanted_.lkp = P;
            wanted_.lastSeen = time_;
        }
        // ---- Vu / perdu de vue ----
        if (wanted_.level > 0) {
            if (time_ - wanted_.lastSeen > 0.6) wanted_.seenNow = false;
            float since = float(time_ - wanted_.lastSeen);
            wanted_.searchRadius = wanted_.seenNow ? 0.f : minf(cs.searchMax, cs.searchStart + cs.searchGrow * since);
            WeatherState w = view_->weather();
            bool dark = view_->lightLevel(pl.position) < 0.4f || w.kind == Weather::Fog || w.kind == Weather::Storm;
            float evade = cs.levels[wanted_.level - 1].evade * (dark ? cs.darkFactor : 1.f);
            // Le temps pour semer ne compte que si des policiers fouillent la zone.
            bool searching = false;
            for (const PedAgent& p : peds_)
                if (p.active && p.combat.role == CombatRole::Cop && p.mind.health > 0 && p.carSeat < 0 &&
                    dist(p.pos, wanted_.lkp) < wanted_.searchRadius + 40.f) { searching = true; break; }
            if (wanted_.seenNow) wanted_.searchTime = 0;
            else if (searching || since > evade * 3.f) wanted_.searchTime += step;
            if (!wanted_.seenNow && wanted_.searchTime > evade) {
                clearWanted();
                stats.evaded++;
            }
        }
        // ---- Renforts et barrages ----
        if (wanted_.level > 0) {
            int cars = 0;
            for (const CarAgent& c : cars_) {
                if (!c.active || !c.police || c.roadblock) continue;
                int crew = 0;
                for (EntityId id : c.crew) { int pi = findPed(id); crew += pi >= 0 && peds_[size_t(pi)].mind.health > 0; }
                cars += crew > 0;
            }
            int units = 0;
            for (const PedAgent& p : peds_) units += p.active && p.combat.role == CombatRole::Cop && p.carSeat < 0 && p.mind.health > 0 && dist(p.pos, wanted_.lkp) < 120.f;
            int wantCars = cs.levels[wanted_.level - 1].cars;
            if (cars + units / 2 < wantCars && time_ - wanted_.lastDispatch > (wanted_.lastDispatch < 0 ? 0.0 : double(cs.reinforceEvery) / wanted_.level)) {
                if (dispatchPoliceCar()) wanted_.lastDispatch = time_;
            }
            int activeRb = 0;
            for (const Roadblock& r : roadblocks_) activeRb += r.active;
            if (activeRb < cs.levels[wanted_.level - 1].roadblocks) placeRoadblock();
        }
    }
    // ---- Fin d'alerte : on retire policiers et barrages qu'on ne voit plus ----
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || !p.managedByPolice) continue;
        bool cop = p.combat.role == CombatRole::Cop;
        bool done = cop ? (wanted_.level == 0) : false;
        // Loin de Luca ET loin de la zone de recherche (sinon ils fouillent encore).
        bool far = dist(p.pos, P) > 260.f && (wanted_.level == 0 || dist(p.pos, wanted_.lkp) > wanted_.searchRadius + 150.f);
        bool dead = p.mind.health <= 0 && time_ - p.actionStart > 90.0;
        if ((done || far || dead) && !view_->visibleToCamera(lift(p.pos, 1.f), 1.f)) { despawnPed(i); continue; }
        if (done && p.carSeat < 0 && p.combat.act != CombatAction::Patrol) { p.combat.act = CombatAction::None; }
    }
    for (int ci = 0; ci < int(cars_.size()); ++ci) {
        CarAgent& c = cars_[size_t(ci)];
        if (!c.active || !c.police || !c.managedByPolice) continue;
        bool empty = true;
        for (EntityId id : c.crew) { int pi = findPed(id); empty = empty && (pi < 0 || peds_[size_t(pi)].carSeat < 0); }
        bool done = wanted_.level == 0 && (empty || c.roadblock);
        bool carFar = dist(c.pos, P) > 320.f && (wanted_.level == 0 || dist(c.pos, wanted_.lkp) > wanted_.searchRadius + 200.f);
        if ((done || carFar) && !view_->visibleToCamera(lift(c.pos, 1.f), 3.f)) {
            for (EntityId id : c.crew) { int pi = findPed(id); if (pi >= 0 && peds_[size_t(pi)].carSeat >= 0) despawnPed(pi); }
            despawnCar(ci);
        }
    }
    for (Roadblock& r : roadblocks_) {
        if (!r.active) continue;
        bool exists = false;
        for (EntityId id : r.cars) exists = exists || findCar(id) >= 0;
        if (!exists) r.active = false;
    }
    updatePoliceCars(step);
    spawnGangs();
    prof_.addOps(AiSystem::Police, 2000);
    prof_.addTime(AiSystem::Police, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

} // namespace mai
