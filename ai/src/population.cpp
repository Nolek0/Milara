// Milara — population : passants avec emploi du temps, groupes, densité par heure, zone et météo,
// apparition et disparition hors du champ de la caméra, niveau de détail autour de Luca.
#include "milara_ai/ai_world.h"
#include "milara_ai/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace mai {

// ---------------------------------------------------------------- Réglages

bool pedAnimFromName(const std::string& s, PedAnim& out) {
    for (int a = 0; a < int(PedAnim::Count); ++a)
        if (s == pedAnimName(PedAnim(a))) { out = PedAnim(a); return true; }
    return false;
}

int PopulationSettings::activityIndex(const std::string& name) const {
    for (size_t i = 0; i < activities.size(); ++i)
        if (activities[i].name == name) return int(i);
    return -1;
}

static int zoneIndex(const std::string& n) {
    for (int z = 0; z < int(Zone::Count); ++z)
        if (n == zoneName(Zone(z))) return z;
    return -1;
}

bool loadPopulationSettings(const Json& j, PopulationSettings& s, std::string* warn) {
    if (!j.isObject()) return false;
    const Json& a = j["autour_de_luca"];
    s.spawnMin = a.getF("apparition_min", s.spawnMin);
    s.spawnMax = a.getF("apparition_max", s.spawnMax);
    s.despawn = a.getF("disparition", s.despawn);
    s.detailPeds = a.getI("detail_pietons", s.detailPeds);
    s.detailCars = a.getI("detail_voitures", s.detailCars);
    s.detailRadius = a.getF("rayon_detail", s.detailRadius);
    s.carSpawnMin = a.getF("voitures_apparition_min", s.carSpawnMin);
    s.carSpawnMax = a.getF("voitures_apparition_max", s.carSpawnMax);
    s.carDespawn = a.getF("voitures_disparition", s.carDespawn);
    s.maxSpawnsPerSecond = a.getF("max_apparitions_par_seconde", s.maxSpawnsPerSecond);
    const Json& d = j["densite_heure"];
    for (int h = 0; h < 24; ++h) {
        s.pedsPerHour[h] = d["pietons"][size_t(h)].f(20);
        s.carsPerHour[h] = d["voitures"][size_t(h)].f(10);
    }
    const Json& z = j["zones"];
    for (size_t k = 0; k < z.size(); ++k) {
        int zi = zoneIndex(z.keyAt(k));
        if (zi < 0) continue;
        s.zonePeds[zi] = z[k].getF("pietons", 1);
        s.zoneCars[zi] = z[k].getF("voitures", 1);
    }
    const Json& m = j["meteo"];
    static const char* wn[] = {"Sun", "Cloudy", "Rain", "Storm", "Fog", "Snow"};
    for (int w = 0; w < 6; ++w) {
        s.weatherPeds[w] = m[wn[w]].getF("pietons", 1);
        s.weatherCars[w] = m[wn[w]].getF("voitures", 1);
        s.weatherUmbrella[w] = m[wn[w]].getF("parapluie", 0);
    }
    const Json& g = j["groupes"];
    s.alone = g.getF("seul", s.alone);
    s.couple = g.getF("couple", s.couple);
    s.group = g.getF("groupe", s.group);
    s.groupMax = g.getI("taille_groupe_max", s.groupMax);
    // Activités d'abord (les emplois du temps y renvoient).
    s.activities.clear();
    const Json& acts = j["activites"];
    for (size_t k = 0; k < acts.size(); ++k) {
        if (acts.keyAt(k)[0] == '_') continue;
        const Json& ad = acts[k];
        ActivityDef def;
        def.name = acts.keyAt(k);
        const Json& places = ad["lieu"];
        for (size_t p = 0; p < places.size() && def.placeCount < 6; ++p) {
            bool ok;
            PoiType t = poiTypeFromName(places[p].str(), &ok);
            if (ok) def.places[def.placeCount++] = t;
            else if (warn) *warn += "lieu inconnu : " + places[p].str() + "\n";
        }
        def.durMin = ad["duree"][size_t(0)].f(0.5f);
        def.durMax = ad["duree"][size_t(1)].f(1.5f);
        if (ad.has("anim") && !pedAnimFromName(ad.getS("anim", ""), def.anim) && warn) *warn += "animation inconnue : " + ad.getS("anim", "") + "\n";
        def.enters = ad.getB("entre", false);
        def.outside = ad.getB("dehors", !def.enters);
        def.run = ad.getB("course_a_pied", false);
        def.alley = ad.getB("ruelle", false);
        def.sitProb = ad.getF("assis", 0.f);
        s.activities.push_back(def);
    }
    s.types.clear();
    const Json& types = j["types"];
    for (size_t k = 0; k < types.size(); ++k) {
        const Json& td = types[k];
        ArchetypeDef t;
        t.name = types.keyAt(k);
        t.frequency = td.getF("frequence", 1);
        t.speedMin = td["vitesse"][size_t(0)].f(1.2f);
        t.speedMax = td["vitesse"][size_t(1)].f(1.5f);
        const Json& c = td["caractere"];
        t.base.bravery = c.getF("courage", 0.5f);
        t.base.aggression = c.getF("agressivite", 0.3f);
        t.base.curiosity = c.getF("curiosite", 0.5f);
        t.base.civic = c.getF("civisme", 0.5f);
        t.base.nervousness = c.getF("nervosite", 0.4f);
        t.base.sociability = c.getF("sociabilite", 0.5f);
        const Json& zw = td["zones"];
        for (size_t q = 0; q < zw.size(); ++q) {
            int zi = zoneIndex(zw.keyAt(q));
            if (zi >= 0) t.zoneWeight[zi] = zw[q].f(1);
        }
        const Json& fw = td["meteo_interdite"];
        for (size_t q = 0; q < fw.size(); ++q)
            for (int w = 0; w < 6; ++w)
                if (fw[q].str() == wn[w]) t.forbiddenWeather |= uint8_t(1 << w);
        const Json& hs = td["horaires"];
        for (size_t b = 0; b < hs.size() && t.blockCount < 12; ++b) {
            ScheduleBlock& bl = t.blocks[t.blockCount++];
            bl.from = hs[b].getF("de", 0);
            bl.to = hs[b].getF("a", 24);
            const Json& av = hs[b]["activites"];
            for (size_t q = 0; q < av.size() && bl.count < 8; ++q) {
                int ai = s.activityIndex(av.keyAt(q));
                if (ai < 0) {
                    if (warn) *warn += "activite inconnue : " + av.keyAt(q) + "\n";
                    continue;
                }
                bl.acts[bl.count] = uint8_t(ai);
                bl.weights[bl.count] = av[q].f(1);
                bl.count++;
            }
        }
        s.types.push_back(t);
    }
    return !s.types.empty() && !s.activities.empty();
}

// ---------------------------------------------------------------- Densité

static float hourly(const float* table, double hour) {
    int h0 = int(hour) % 24, h1 = (h0 + 1) % 24;
    float t = float(hour - std::floor(hour));
    return lerpf(table[h0], table[h1], t);
}

float AiWorld::targetPeds() const {
    const PopulationSettings& ps = cfg_.population;
    Vec2 P = flat(view_->player().position);
    uint32_t n = g_->nearestNode(P, 200.f, 0);
    int zone = n == NavGraph::kNone ? 0 : g_->nodes[n].zone;
    int w = int(view_->weather().kind);
    return hourly(ps.pedsPerHour, gameHour_) * ps.zonePeds[zone] * ps.weatherPeds[w];
}

float AiWorld::targetCars() const {
    const PopulationSettings& ps = cfg_.population;
    Vec2 P = flat(view_->player().position);
    uint32_t n = g_->nearestNode(P, 200.f, 0);
    int zone = n == NavGraph::kNone ? 0 : g_->nodes[n].zone;
    int w = int(view_->weather().kind);
    return hourly(ps.carsPerHour, gameHour_) * ps.zoneCars[zone] * ps.weatherCars[w];
}

int AiWorld::activeCount() const {
    int n = 0;
    for (const PedAgent& p : peds_) n += p.active;
    return n;
}

int AiWorld::activeCarCount() const {
    int n = 0;
    for (const CarAgent& c : cars_) n += c.active;
    return n;
}

// ---------------------------------------------------------------- Lieux et activités

bool AiWorld::findPoiNear(Vec2 from, const PoiType* types, int nTypes, float radius, uint32_t& out, bool alley) {
    int sec = g_->sectorOf(from);
    if (sec < 0) return false;
    int sx = sec % g_->sectorsX, sz = sec / g_->sectorsX;
    int r = int(radius / NavGraph::kSectorSize) + 1;
    uint32_t cand[32];
    float wgt[32];
    int n = 0;
    float total = 0;
    for (int z = sz - r; z <= sz + r; ++z)
        for (int x = sx - r; x <= sx + r; ++x) {
            if (x < 0 || z < 0 || x >= g_->sectorsX || z >= g_->sectorsZ) continue;
            const Sector& s = g_->sectors[size_t(z * g_->sectorsX + x)];
            for (uint32_t k = s.firstPoi; k < s.firstPoi + s.poiCount; ++k) {
                const Poi& p = g_->pois[k];
                bool ok = false;
                for (int t = 0; t < nTypes && !ok; ++t) ok = PoiType(p.type) == types[t];
                if (!ok || (g_->edges[p.edge].flags & EdgeIsolated)) continue;
                float d = dist(p.door, from);
                if (d > radius || d < 15.f) continue;
                float w = 1.f / (1.f + d / 90.f);
                RoadKind rk = RoadKind(g_->edges[p.edge].kind);
                if (alley && (rk == RoadKind::Service || rk == RoadKind::Pedestrian || rk == RoadKind::Living)) w *= 4.f;
                if (n < 32) {
                    cand[n] = k;
                    wgt[n] = w;
                    total += w;
                    ++n;
                } else {
                    // Réservoir : on remplace parfois un candidat.
                    int slot = int(rng_.below(32));
                    total += w - wgt[slot];
                    cand[slot] = k;
                    wgt[slot] = w;
                }
            }
        }
    if (!n) return false;
    float pick = rng_.uniform() * total;
    for (int k = 0; k < n; ++k) {
        pick -= wgt[k];
        if (pick <= 0) { out = cand[k]; return true; }
    }
    out = cand[n - 1];
    return true;
}

bool AiWorld::chooseActivity(int i) {
    PedAgent& p = peds_[size_t(i)];
    const PopulationSettings& ps = cfg_.population;
    if (p.archetype < 0 || p.archetype >= int(ps.types.size())) return false;
    const ArchetypeDef& t = ps.types[size_t(p.archetype)];
    const ScheduleBlock* bl = nullptr;
    for (int b = 0; b < t.blockCount; ++b)
        if (gameHour_ >= t.blocks[b].from && gameHour_ < t.blocks[b].to) { bl = &t.blocks[b]; break; }
    if (!bl || !bl->count) return false;
    int w = view_ ? int(view_->weather().kind) : 0;
    bool wet = w == int(Weather::Rain) || w == int(Weather::Storm) || w == int(Weather::Snow);
    float weights[8], total = 0;
    for (int k = 0; k < bl->count; ++k) {
        const ActivityDef& a = ps.activities[bl->acts[k]];
        float wt = bl->weights[k];
        if (wet && a.outside && !a.enters && a.anim != PedAnim::Sell && a.anim != PedAnim::Carry) wt *= 0.3f; // il pleut : on reste à l'abri
        if (a.run && (t.forbiddenWeather & (1 << w))) wt = 0.f;
        weights[k] = wt;
        total += wt;
    }
    if (total <= 0) return false;
    float pick = rng_.uniform() * total;
    int chosen = bl->count - 1;
    for (int k = 0; k < bl->count; ++k) {
        pick -= weights[k];
        if (pick <= 0) { chosen = k; break; }
    }
    int act = bl->acts[chosen];
    const ActivityDef& a = ps.activities[size_t(act)];
    uint32_t poi;
    if (!findPoiNear(p.pos, a.places, a.placeCount, 380.f, poi, a.alley)) return false;
    if (!pedGoTo(i, g_->pois[poi].door)) return false;
    p.activity = int8_t(act);
    p.atActivity = false;
    p.wantsDespawn = false;
    p.speedFactor = 1.f;
    p.activityTimer = 0;
    return true;
}

void AiWorld::routineTick(int i, float dt) {
    PedAgent& p = peds_[size_t(i)];
    const PopulationSettings& ps = cfg_.population;
    if (p.archetype < 0 || !ps.enabled) {
        if ((p.move == PedMove::Route && p.route.arrived && !p.route.ticket) || p.move == PedMove::None)
            if (p.timer > 4.f) { p.timer = 0; wander(i); }
        return;
    }
    // Membre d'un groupe : suit son meneur, côte à côte.
    if (p.leader >= 0) {
        PedAgent& L = peds_[size_t(p.leader)];
        if (!L.active || L.leader >= 0 || L.action != Action::Routine || dist(L.pos, p.pos) > 25.f) {
            p.leader = -1;
            chooseActivity(i);
            return;
        }
        Vec2 fwd = dirOf(L.heading);
        float side = (p.groupSlot % 2 ? 1.f : -1.f) * 0.75f * float((p.groupSlot + 1) / 2);
        Vec2 spot = L.pos + rightOf(fwd) * side - fwd * (p.groupSlot > 2 ? 0.9f : 0.f);
        float d = dist(p.pos, spot);
        if (d > 0.45f) {
            float ls = length(L.vel);
            pedWalkStraight(i, spot, clampf((ls + d * 0.8f) / maxf(p.walkSpeed, 0.5f), 0.4f, 2.2f));
        } else {
            if (p.move != PedMove::None) pedStop(i);
            if (L.atActivity) {
                p.anim = L.anim == PedAnim::Sit ? PedAnim::Sit : PedAnim::Talk;
                p.heading = headingOf(L.pos - p.pos);
            } else {
                p.heading = L.heading;
            }
        }
        p.wantsDespawn = L.wantsDespawn;
        return;
    }
    if (p.activity < 0) {
        if (p.timer > 1.f && !chooseActivity(i)) { p.timer = 0; wander(i); }
        return;
    }
    const ActivityDef& a = ps.activities[size_t(p.activity)];
    if (!p.atActivity) {
        bool arrived = p.move == PedMove::Route && p.route.arrived && !p.route.ticket;
        if (arrived) {
            pedStop(i);
            if (a.enters) {
                p.wantsDespawn = true; // la population le fera disparaître dès qu'on ne le voit plus
                p.anim = PedAnim::Idle;
                p.atActivity = true;
                p.activityTimer = 60.f; // vu trop longtemps : il repartira
            } else {
                p.atActivity = true;
                p.activityTimer = rng_.range(a.durMin, a.durMax) * 60.f;
                bool sit = rng_.chance(a.sitProb);
                p.activityAnim = sit ? PedAnim::Sit : a.anim;
                p.heading = rng_.range(-kPi, kPi);
            }
        } else if (p.move == PedMove::None || p.stuckTime > 8.f) {
            p.activity = -1; // chemin impossible : on choisit autre chose
            p.stuckTime = 0;
        }
        return;
    }
    p.activityTimer -= dt;
    if (!a.enters) p.anim = p.activityAnim;
    if (p.activityTimer <= 0.f) {
        p.atActivity = false;
        p.wantsDespawn = false;
        if (!chooseActivity(i)) p.activity = -1;
    }
}

// ---------------------------------------------------------------- Apparition

int AiWorld::pickArchetype(Zone z) {
    const PopulationSettings& ps = cfg_.population;
    float total = 0, w[32];
    int n = std::min(int(ps.types.size()), 32);
    for (int k = 0; k < n; ++k) {
        const ArchetypeDef& t = ps.types[size_t(k)];
        float wt = t.frequency * t.zoneWeight[int(z)];
        // Ceux qui, à cette heure, sont chez eux ne se promènent pas : on les fait rarement apparaître.
        float active = 0, home = 0;
        for (int b = 0; b < t.blockCount; ++b) {
            const ScheduleBlock& bl = t.blocks[b];
            if (gameHour_ < bl.from || gameHour_ >= bl.to) continue;
            for (int q = 0; q < bl.count; ++q) {
                const ActivityDef& a = ps.activities[bl.acts[q]];
                (a.enters && (a.places[0] == PoiType::Home || a.places[0] == PoiType::Hotel) ? home : active) += bl.weights[q];
            }
        }
        if (active + home > 0) wt *= 0.15f + 0.85f * active / (active + home);
        int wi = view_ ? int(view_->weather().kind) : 0;
        if (t.forbiddenWeather & (1 << wi)) wt *= 0.1f;
        w[k] = wt;
        total += wt;
    }
    float pick = rng_.uniform() * total;
    for (int k = 0; k < n; ++k) {
        pick -= w[k];
        if (pick <= 0) return k;
    }
    return n - 1;
}

int AiWorld::spawnCitizen(Vec2 at, int archetype, int leader, int slot) {
    const PopulationSettings& ps = cfg_.population;
    const ArchetypeDef& t = ps.types[size_t(archetype)];
    int i = spawnPed(at, rng_.range(t.speedMin, t.speedMax));
    if (i < 0) return -1;
    PedAgent& p = peds_[size_t(i)];
    p.archetype = int8_t(archetype);
    Personality& pe = p.mind.pers;
    pe.bravery = clampf(t.base.bravery + rng_.gaussian() * 0.12f, 0.f, 1.f);
    pe.aggression = clampf(t.base.aggression + rng_.gaussian() * 0.12f, 0.f, 1.f);
    pe.curiosity = clampf(t.base.curiosity + rng_.gaussian() * 0.12f, 0.f, 1.f);
    pe.civic = clampf(t.base.civic + rng_.gaussian() * 0.12f, 0.f, 1.f);
    pe.nervousness = clampf(t.base.nervousness + rng_.gaussian() * 0.12f, 0.f, 1.f);
    pe.sociability = clampf(t.base.sociability + rng_.gaussian() * 0.12f, 0.f, 1.f);
    int w = view_ ? int(view_->weather().kind) : 0;
    p.umbrella = rng_.chance(ps.weatherUmbrella[w]);
    p.leader = int16_t(leader);
    p.groupSlot = int8_t(slot);
    p.action = Action::Routine;
    p.actionStart = time_;
    stats.pedSpawns++;
    return i;
}

void AiWorld::carWander(int i) {
    CarAgent& c = cars_[size_t(i)];
    for (int tries = 0; tries < 8; ++tries) {
        float ang = rng_.range(-kPi, kPi), d = rng_.range(250.f, 700.f);
        int sec = g_->sectorOf(c.pos + dirOf(ang) * d);
        if (sec < 0) continue;
        const Sector& s = g_->sectors[size_t(sec)];
        if (!s.edgeCount) continue;
        uint32_t e = s.firstEdge + rng_.below(s.edgeCount);
        const NavEdge& ed = g_->edges[e];
        if (!(ed.flags & EdgeCars) || (ed.flags & (EdgeIsolated | EdgeNoTraffic)) || ed.length < 10.f) continue;
        if (carGoTo(i, e, ed.length * 0.5f)) return;
    }
}

void AiWorld::updatePopulation(float dt) {
    const PopulationSettings& ps = cfg_.population;
    if (!ps.enabled || !view_ || ps.types.empty()) return;
    auto t0 = std::chrono::steady_clock::now();
    spawnBudget_ = minf(spawnBudget_ + dt * ps.maxSpawnsPerSecond, 12.f);
    popTimer_ += dt;
    if (popTimer_ < 0.25f) return;
    popTimer_ = 0;
    PlayerState pl = view_->player();
    Vec2 P = flat(pl.position);

    // ---- Disparitions (jamais sous les yeux de Luca) ----
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (!p.active || p.archetype < 0) continue;
        float d = dist(p.pos, P);
        bool far = d > ps.despawn;
        bool gone = p.wantsDespawn && p.atActivity;
        bool stuck = p.stuckTime > 20.f;
        bool dead = p.mind.health <= 0.f && time_ - p.actionStart > 60.0;
        if (!(far || gone || stuck || dead)) {
            // Vu trop longtemps devant sa porte : il repart.
            if (gone && p.activityTimer <= 0.f) { p.atActivity = false; p.wantsDespawn = false; chooseActivity(i); }
            continue;
        }
        if (view_->visibleToCamera(lift(p.pos, p.height), 1.0f)) {
            if (gone) p.activityTimer -= 0.25f;
            continue;
        }
        // Le groupe disparaît avec son meneur.
        despawnPed(i);
        stats.pedDespawns++;
    }
    for (int i = 0; i < int(peds_.size()); ++i) {
        PedAgent& p = peds_[size_t(i)];
        if (p.active && p.leader >= 0 && !peds_[size_t(p.leader)].active) p.leader = -1;
    }
    for (int i = 0; i < int(cars_.size()); ++i) {
        CarAgent& c = cars_[size_t(i)];
        if (!c.active || !c.populated) continue;
        float d = dist(c.pos, P);
        bool bad = c.pathFails >= 3 || c.waitTime > 90.f;
        if (!(d > ps.carDespawn || bad)) {
            if (c.arrived && !c.ticket) carWander(i);
            continue;
        }
        if (view_->visibleToCamera(lift(c.pos, c.height), 2.5f)) continue;
        despawnCar(i);
        stats.carDespawns++;
    }

    // ---- Niveau de détail : les plus proches de Luca sont simulés en détail ----
    {
        float dists[512];
        int idx[512], n = 0;
        for (int i = 0; i < int(peds_.size()) && n < 512; ++i)
            if (peds_[size_t(i)].active) { dists[n] = distSq(peds_[size_t(i)].pos, P); idx[n] = i; ++n; }
        int order[512];
        for (int k = 0; k < n; ++k) order[k] = k;
        std::sort(order, order + n, [&](int a, int b) { return dists[a] < dists[b]; });
        for (int k = 0; k < n; ++k) {
            PedAgent& p = peds_[size_t(idx[order[k]])];
            p.detailedThink = k < ps.detailPeds && dists[order[k]] < ps.detailRadius * ps.detailRadius;
            p.detailed = p.detailedThink;
        }
        n = 0;
        for (int i = 0; i < int(cars_.size()) && n < 512; ++i)
            if (cars_[size_t(i)].active) { dists[n] = distSq(cars_[size_t(i)].pos, P); idx[n] = i; ++n; }
        for (int k = 0; k < n; ++k) order[k] = k;
        std::sort(order, order + n, [&](int a, int b) { return dists[a] < dists[b]; });
        for (int k = 0; k < n; ++k)
            cars_[size_t(idx[order[k]])].detailed = k < ps.detailCars || dists[order[k]] < ps.detailRadius * ps.detailRadius;
    }

    // ---- Apparitions ----
    int count = 0;
    for (const PedAgent& p : peds_) count += p.active && dist(p.pos, P) < ps.despawn;
    float want = targetPeds();
    for (int tries = 0; tries < 12 && float(count) < want && spawnBudget_ >= 1.f; ++tries) {
        float ang = rng_.range(-kPi, kPi), d = rng_.range(ps.spawnMin, ps.spawnMax);
        int sec = g_->sectorOf(P + dirOf(ang) * d);
        if (sec < 0) continue;
        const Sector& s = g_->sectors[size_t(sec)];
        if (!s.poiCount) continue;
        const Poi& poi = g_->pois[s.firstPoi + rng_.below(s.poiCount)];
        if (PoiType(poi.type) == PoiType::Parking || (g_->edges[poi.edge].flags & EdgeIsolated) ||
            !(g_->edges[poi.edge].flags & EdgePeds))
            continue;
        float dd = dist(poi.door, P);
        if (dd < ps.spawnMin * 0.9f || dd > ps.spawnMax * 1.1f) continue;
        // Caché, et encore caché s'il fait un pas (marge autour de la porte).
        bool seen = view_->visibleToCamera(lift(poi.door, 0.f), 3.0f);
        for (int k = 0; k < 4 && !seen; ++k)
            seen = view_->visibleToCamera(lift(poi.door + dirOf(float(k) * kPi * 0.5f) * 1.5f, 0.f), 3.0f);
        if (seen) continue;
        bool crowded = false;
        for (const PedAgent& o : peds_) if (o.active && distSq(o.pos, poi.door) < 4.f * 4.f) { crowded = true; break; }
        if (crowded) continue;
        int arch = pickArchetype(Zone(poi.zone));
        float r = rng_.uniform();
        int size = r < ps.alone ? 1 : (r < ps.alone + ps.couple ? 2 : rng_.range(3, maxf(3, ps.groupMax) > 3 ? ps.groupMax : 3));
        int leader = spawnCitizen(poi.door, arch, -1, 0);
        if (leader < 0) break;
        // Parfois il est déjà en pleine activité devant ce lieu (terrasse, vendeur...).
        chooseActivity(leader);
        for (int k = 1; k < size; ++k) {
            Vec2 off = Vec2(rng_.range(-1.f, 1.f), rng_.range(-1.f, 1.f));
            if (view_->visibleToCamera(lift(poi.door + off, 0.f), 1.0f)) off = Vec2(0, 0);
            if (view_->visibleToCamera(lift(poi.door + off, 0.f), 1.0f)) break;
            if (spawnCitizen(poi.door + off, arch, leader, k) < 0) break;
        }
        if (size > 1) stats.groupsSpawned++;
        count += size;
        spawnBudget_ -= float(size);
    }
    int carCount = 0;
    for (const CarAgent& c : cars_) carCount += c.active && dist(c.pos, P) < ps.carDespawn;
    float wantCars = targetCars();
    for (int tries = 0; tries < 8 && float(carCount) < wantCars && spawnBudget_ >= 1.f; ++tries) {
        float ang = rng_.range(-kPi, kPi), d = rng_.range(ps.carSpawnMin, ps.carSpawnMax);
        int sec = g_->sectorOf(P + dirOf(ang) * d);
        if (sec < 0) continue;
        const Sector& s = g_->sectors[size_t(sec)];
        if (!s.edgeCount) continue;
        uint32_t e = s.firstEdge + rng_.below(s.edgeCount);
        const NavEdge& ed = g_->edges[e];
        if (!(ed.flags & EdgeCars) || (ed.flags & (EdgeIsolated | EdgeNoTraffic)) || ed.length < 14.f) continue;
        float along = ed.length * rng_.range(0.3f, 0.7f);
        Vec2 q = g_->pointAt(e, along);
        float dd = dist(q, P);
        if (dd < ps.carSpawnMin * 0.9f || dd > ps.carSpawnMax * 1.1f) continue;
        if (view_->visibleToCamera(lift(q, 0.f), 3.f)) continue;
        bool crowded = false;
        for (const CarAgent& o : cars_) if (o.active && distSq(o.pos, q) < 15.f * 15.f) { crowded = true; break; }
        for (const PedAgent& o : peds_) if (!crowded && o.active && distSq(o.pos, q) < 4.f * 4.f) crowded = true;
        if (crowded) continue;
        bool fw = (ed.flags & EdgeOneWay) ? true : rng_.chance(0.5f);
        int ci = spawnCar(e, along, fw, 0);
        if (ci < 0) break;
        CarAgent& c = cars_[size_t(ci)];
        c.populated = true;
        // Mélange de conducteurs : prudents, normaux, pressés, taxis.
        const DrivingSettings& dset = cfg_.driving;
        float tot = 0;
        for (int k = 0; k < dset.styleCount; ++k) tot += dset.trafficMix[k];
        if (tot > 0) {
            float pick = rng_.uniform() * tot;
            for (int k = 0; k < dset.styleCount; ++k) { pick -= dset.trafficMix[k]; if (pick <= 0) { c.style = dset.styles[k]; c.styleIndex = int8_t(k); break; } }
        }
        c.style.speedFactor *= rng_.range(0.93f, 1.07f);
        carWander(ci);
        stats.carSpawns++;
        ++carCount;
        spawnBudget_ -= 1.f;
    }
    prof_.addTime(AiSystem::Population, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    prof_.addOps(AiSystem::Population, 3000);
}

} // namespace mai
