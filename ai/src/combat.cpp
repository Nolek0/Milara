// Milara — combat : cibles, couvertures, tirs équitables (tours de tir), contournement, repli,
// coordination d'équipe (radio), clans et alliés.
#include "milara_ai/ai_world.h"
#include "milara_ai/json.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace mai {

const char* factionName(Faction f) {
    static const char* n[] = {"civil", "police", "ferrante", "varrone", "carvelli", "luca"};
    return int(f) < int(Faction::Count) ? n[int(f)] : "?";
}
const char* combatActionName(CombatAction a) {
    static const char* n[] = {"aucune", "traine", "avertit", "tient", "patrouille", "cherche", "poursuit", "se met a couvert",
                              "tire a couvert", "tire", "avance", "contourne", "se replie", "recharge", "arrete", "suit",
                              "frappe", "se rend"};
    return int(a) < int(CombatAction::Count) ? n[int(a)] : "?";
}

static int factionIndex(const std::string& s) {
    for (int f = 0; f < int(Faction::Count); ++f)
        if (s == factionName(Faction(f))) return f;
    return -1;
}

bool loadCombatSettings(const Json& cj, const Json& pj, CombatSettings& s, std::string* warn) {
    // Relations : symétriques. Luca = Faction::Player.
    const Json& rel = cj["relations"];
    for (size_t k = 0; k < rel.size(); ++k) {
        int a = factionIndex(rel.keyAt(k));
        if (a < 0) { if (warn && rel.keyAt(k)[0] != '_') *warn += "faction inconnue : " + rel.keyAt(k) + "\n"; continue; }
        const Json& row = rel[k];
        for (size_t q = 0; q < row.size(); ++q) {
            int b = factionIndex(row.keyAt(q));
            if (b < 0) continue;
            s.relation[a][b] = s.relation[b][a] = row[q].f(0);
        }
    }
    const Json& ter = cj["territoires"];
    static const char* zn[] = {"centro", "canali", "porto", "colline"};
    for (int z = 0; z < 4; ++z) {
        int f = factionIndex(ter.getS(zn[z], ""));
        s.territory[z] = f > 0 ? Faction(f) : Faction::Civilian;
    }
    s.gangDay = cj["membres_par_territoire"].getI("jour", s.gangDay);
    s.gangNight = cj["membres_par_territoire"].getI("nuit", s.gangNight);
    static const char* wn[] = {"", "Melee", "Pistol", "Rifle", "Shotgun", ""};
    for (int w = 1; w <= 4; ++w) {
        const Json& a = cj["armes"][wn[w]];
        WeaponStats& ws = s.weapons[w];
        ws.range = a.getF("portee", ws.range);
        ws.damage = a.getF("degats", ws.damage);
        ws.interval = a.getF("cadence", ws.interval);
        ws.clip = a.getI("chargeur", ws.clip);
        ws.reload = a.getF("rechargement", ws.reload);
        ws.accuracy = a.getF("precision", ws.accuracy);
    }
    const Json& t = cj["tir"];
    s.aimTime = t.getF("temps_de_visee", s.aimTime);
    s.playerRunning = t.getF("luca_qui_court", s.playerRunning);
    s.playerCrouched = t.getF("luca_accroupi", s.playerCrouched);
    s.offscreen = t.getF("tireur_hors_ecran", s.offscreen);
    s.gangMaxShooters = t.getI("tireurs_max_clans", s.gangMaxShooters);
    s.tokenHold = t.getF("garde_le_tour", s.tokenHold);
    const Json& c = cj["couverture"];
    s.coverSearch = c.getF("recherche", s.coverSearch);
    s.idealMin = c.getF("distance_ideale_min", s.idealMin);
    s.idealMax = c.getF("distance_ideale_max", s.idealMax);
    s.flankAngle = c.getF("angle_contournement", s.flankAngle);
    s.retreatHealth = c.getF("sante_repli", s.retreatHealth);
    // Police.
    const Json& cr = pj["crimes"];
    for (int e = 0; e <= int(EventType::Custom); ++e) s.crimeHeat[e] = cr.getF(eventTypeName(EventType(e)), s.crimeHeat[e]);
    s.assaultCop = cr.getF("attaque_policier", s.assaultCop);
    s.copKilled = cr.getF("policier_tue", s.copKilled);
    for (int k = 0; k < 5; ++k) s.levelThreshold[k] = pj["seuils_etoiles"][size_t(k)].f(s.levelThreshold[k]);
    for (int k = 0; k < 5; ++k) {
        const Json& l = pj["par_niveau"][size_t(k)];
        PoliceLevel& pl = s.levels[k];
        pl.cars = l.getI("voitures", pl.cars);
        pl.roadblocks = l.getI("barrages", pl.roadblocks);
        pl.evade = l.getF("semer_en", pl.evade);
        pl.accuracy = l.getF("precision", pl.accuracy);
        pl.maxShooters = l.getI("tireurs_max", pl.maxShooters);
        pl.arrest = l.getB("arrestation", pl.arrest);
    }
    const Json& r = pj["recherche"];
    s.searchStart = r.getF("rayon_depart", s.searchStart);
    s.searchGrow = r.getF("agrandissement_par_seconde", s.searchGrow);
    s.searchMax = r.getF("rayon_max", s.searchMax);
    s.darkFactor = r.getF("nuit_ou_brouillard", s.darkFactor);
    s.reinforceEvery = r.getF("renfort_toutes_les", s.reinforceEvery);
    s.spawnMin = r.getF("apparition_min", s.spawnMin);
    s.spawnMax = r.getF("apparition_max", s.spawnMax);
    s.roadblockRadius = r.getF("rayon_barrages", s.roadblockRadius);
    s.deployDistance = r.getF("distance_descente_de_voiture", s.deployDistance);
    s.arrestDistance = r.getF("arrestation_distance", s.arrestDistance);
    s.arrestTime = r.getF("arrestation_duree", s.arrestTime);
    return true;
}

// ---------------------------------------------------------------- Factions

void AiWorld::setRelation(Faction a, Faction b, float v) {
    cfg_.combat.relation[int(a)][int(b)] = cfg_.combat.relation[int(b)][int(a)] = clampf(v, -1.f, 1.f);
}
float AiWorld::relation(Faction a, Faction b) const {
    if (a == b) return 1.f;
    return cfg_.combat.relation[int(a)][int(b)];
}

bool AiWorld::hostileToPlayer(const PedAgent& p) const {
    const Combatant& cb = p.combat;
    if (cb.role == CombatRole::None || cb.role == CombatRole::Ally) return false;
    if (cb.faction == Faction::Police) return wanted_.level > 0;
    return relation(cb.faction, Faction::Player) < -0.3f;
}

int AiWorld::createSquad(Faction f) {
    for (size_t k = 0; k < squads_.size(); ++k)
        if (!squads_[k].active) { squads_[k] = Squad(); squads_[k].active = true; squads_[k].faction = f; return int(k); }
    if (squads_.size() >= 64) return -1;
    Squad s;
    s.active = true;
    s.faction = f;
    squads_.push_back(s);
    return int(squads_.size()) - 1;
}

void AiWorld::addToSquad(int squad, int ped) {
    if (squad < 0 || squad >= int(squads_.size())) return;
    Squad& s = squads_[size_t(squad)];
    if (s.count >= 8) return;
    s.members[s.count++] = peds_[size_t(ped)].id;
    peds_[size_t(ped)].combat.squad = squad;
}

int AiWorld::spawnCombatant(Vec2 pos, Faction f, CombatRole role, WeaponClass w, int squad) {
    int i = spawnPed(pos, rng_.range(1.35f, 1.6f));
    if (i < 0) return -1;
    PedAgent& p = peds_[size_t(i)];
    Combatant& cb = p.combat;
    cb.faction = f;
    cb.role = role;
    cb.weapon = w;
    cb.ammo = cfg_.combat.weapons[int(w)].clip;
    cb.skill = clampf(0.5f + rng_.gaussian() * 0.15f, 0.2f, 0.9f);
    cb.post = pos;
    cb.act = role == CombatRole::Ally ? CombatAction::Follow : CombatAction::Hold;
    cb.actStart = time_;
    p.mind.pers.bravery = clampf(0.75f + rng_.gaussian() * 0.12f, 0.f, 1.f);
    p.mind.pers.aggression = clampf(0.65f + rng_.gaussian() * 0.15f, 0.f, 1.f);
    p.mind.pers.nervousness = clampf(0.25f + rng_.gaussian() * 0.1f, 0.f, 1.f);
    p.action = Action::Idle;
    if (squad >= 0) addToSquad(squad, i);
    return i;
}

// ---------------------------------------------------------------- Couvertures

// mode : 0 se mettre à couvert, 1 avancer, 2 contourner, 3 se replier
bool AiWorld::findCover(int i, Vec2 threat, int mode, int& out) {
    const PedAgent& p = peds_[size_t(i)];
    const CombatSettings& cs = cfg_.combat;
    int sec = g_->sectorOf(p.pos);
    if (sec < 0) return false;
    int sx = sec % g_->sectorsX, sz = sec / g_->sectorsX;
    struct Cand { uint32_t k; float score; };
    Cand cand[48];
    int n = 0;
    float myAngle = headingOf(p.pos - threat);
    float myDist = dist(p.pos, threat);
    for (int z = sz - 1; z <= sz + 1; ++z)
        for (int x = sx - 1; x <= sx + 1; ++x) {
            if (x < 0 || z < 0 || x >= g_->sectorsX || z >= g_->sectorsZ) continue;
            const Sector& s = g_->sectors[size_t(z * g_->sectorsX + x)];
            for (uint32_t k = s.firstCover; k < s.firstCover + s.coverCount; ++k) {
                const CoverPoint& c = g_->covers[k];
                float travel = dist(c.pos, p.pos);
                if (travel > cs.coverSearch * (mode == 3 ? 1.6f : 1.f)) continue;
                Vec2 toT = threat - c.pos;
                float dT = length(toT);
                // Le mur doit être entre la menace et nous.
                if (dot(toT, c.normal) > -0.1f * dT) continue;
                float score = -travel * 0.6f;
                if (dT < cs.idealMin) score -= (cs.idealMin - dT) * 3.f;
                if (dT > cs.idealMax) score -= (dT - cs.idealMax) * 1.5f;
                if (mode == 1 && dT > myDist - 4.f) continue;   // avancer : plus près
                if (mode == 3 && dT < myDist + 6.f) continue;   // se replier : plus loin
                if (mode == 3) score += dT * 0.5f;
                if (mode == 2) {
                    float da = std::fabs(wrapAngle(headingOf(c.pos - threat) - myAngle)) * 180.f / kPi;
                    if (da < cs.flankAngle) continue;
                    score += da * 0.15f;
                }
                // Pas la place d'un équipier, pas collé à un autre.
                bool taken = false;
                for (const PedAgent& o : peds_) {
                    if (!o.active || &o == &p || o.combat.role == CombatRole::None) continue;
                    if ((o.combat.cover == int(k)) || distSq(o.pos, c.pos) < 1.5f * 1.5f) { taken = true; break; }
                }
                if (taken) continue;
                if (c.type == 0) score += 2.f; // les coins permettent de tirer en se penchant
                if (n < 48) cand[n++] = {k, score};
                else {
                    int worst = 0;
                    for (int q = 1; q < 48; ++q) if (cand[q].score < cand[worst].score) worst = q;
                    if (score > cand[worst].score) cand[worst] = {k, score};
                }
            }
        }
    // Voitures arrêtées : on s'accroupit du côté opposé à la menace.
    float bestCar = -1e9f;
    Vec2 carSpot;
    for (const CarAgent& c : cars_) {
        if (!c.active || c.speed > 0.5f) continue;
        float travel = dist(c.pos, p.pos);
        if (travel > cs.coverSearch) continue;
        Vec2 away = normalizeOr(c.pos - threat, {1, 0});
        Vec2 spot = c.pos + away * (c.width * 0.5f + 0.75f);
        float dT = dist(spot, threat);
        if (mode == 1 && dT > myDist - 4.f) continue;
        if (mode == 3 && dT < myDist + 6.f) continue;
        if (mode == 2 && std::fabs(wrapAngle(headingOf(spot - threat) - myAngle)) * 180.f / kPi < cs.flankAngle) continue;
        bool taken = false;
        for (const PedAgent& o : peds_)
            if (o.active && &o != &p && o.combat.role != CombatRole::None && distSq(o.combat.coverPos, spot) < 1.5f * 1.5f && o.combat.cover != -1) taken = true;
        if (taken || (view_ && !view_->raycast(lift(threat, 1.3f), lift(spot, 1.3f)).blocked == false && false)) continue;
        float score = -travel * 0.6f + (mode == 3 ? dT * 0.5f : 0.f) - (dT < cs.idealMin ? (cs.idealMin - dT) * 3.f : 0.f) -
                      (dT > cs.idealMax ? (dT - cs.idealMax) * 1.5f : 0.f) - 1.f;
        if (score > bestCar) { bestCar = score; carSpot = spot; }
    }
    std::sort(cand, cand + n, [](const Cand& a, const Cand& b) { return a.score > b.score; });
    // Vérification par rayon : la menace ne nous voit vraiment pas derrière ce mur.
    for (int q = 0; q < n && q < 8; ++q) {
        const CoverPoint& c = g_->covers[cand[q].k];
        stats.rays++;
        if (view_ && !view_->raycast(lift(threat, 1.3f), lift(c.pos, 0.9f)).blocked) continue;
        // Une couverture d'où l'on ne peut jamais tirer ne sert qu'au repli.
        Vec2 pk;
        if (mode != 3 && !peekPoint(int(cand[q].k), threat, pk)) continue;
        if (bestCar > cand[q].score) break; // la voiture est un meilleur abri
        out = int(cand[q].k);
        peds_[size_t(i)].combat.coverPos = c.pos;
        return true;
    }
    if (bestCar > -1e8f) {
        out = -2;
        peds_[size_t(i)].combat.coverPos = carSpot;
        return true;
    }
    return false;
}

// D'où peut-on voir la cible en sortant d'un pas de sa couverture ?
bool AiWorld::peekPoint(int cover, Vec2 target, Vec2& out) const {
    if (cover == -2) return false; // derrière une voiture : voir peekCar (on se relève)
    if (cover < 0 || !view_) return false;
    const CoverPoint& c = g_->covers[size_t(cover)];
    Vec2 side = rightOf(c.normal);
    const Vec2 tries[4] = {c.pos + side * 1.1f + c.normal * 0.2f, c.pos - side * 1.1f + c.normal * 0.2f,
                           c.pos + c.normal * 1.0f, c.pos + side * 1.8f + c.normal * 0.4f};
    for (const Vec2& q : tries) {
        const_cast<AiWorld*>(this)->stats.rays++;
        if (!view_->raycast(lift(q, 1.4f), lift(target, 1.3f)).blocked) { out = q; return true; }
    }
    return false;
}

// ---------------------------------------------------------------- Tours de tir (précision équitable)

void AiWorld::updateCombatTokens(float dt) {
    const CombatSettings& cs = cfg_.combat;
    int maxShooters = cs.gangMaxShooters;
    if (wanted_.level > 0) maxShooters += cs.levels[wanted_.level - 1].maxShooters;
    int holders = 0;
    for (PedAgent& p : peds_) {
        if (!p.active || !p.combat.token) continue;
        p.combat.tokenTime += dt;
        bool shooting = p.combat.act == CombatAction::ShootFromCover || p.combat.act == CombatAction::Shoot;
        // Chacun son tour : au bout de quelques secondes on laisse la place.
        if (!shooting || !p.combat.targetVisible || p.combat.target != kPlayerId || p.mind.health <= 0 ||
            p.combat.tokenTime > cs.tokenHold) {
            p.combat.token = false;
            p.combat.tokenTime = 0;
        } else ++holders;
    }
    if (holders >= maxShooters) {
        if (uint64_t(holders) > stats.maxSimultaneousShooters) stats.maxSimultaneousShooters = uint64_t(holders);
        return;
    }
    // Priorité aux tireurs que Luca peut voir à l'écran (pas de tir dans le dos sans prévenir),
    // puis à ceux qui visent depuis longtemps.
    for (int pass = 0; pass < 3 && holders < maxShooters; ++pass)
        for (PedAgent& p : peds_) {
            if (holders >= maxShooters) break;
            Combatant& cb = p.combat;
            if (!p.active || cb.token || cb.target != kPlayerId || !cb.targetVisible || p.mind.health <= 0) continue;
            bool shooting = cb.act == CombatAction::ShootFromCover || cb.act == CombatAction::Shoot;
            if (!shooting || (pass == 0 && cb.aim < 0.5f)) continue;
            bool onScreen = view_ && view_->visibleToCamera(lift(p.pos, p.height + 1.f), 0.5f);
            if (pass < 2 && !onScreen) continue;
            cb.token = true;
            cb.tokenTime = 0;
            ++holders;
        }
    if (uint64_t(holders) > stats.maxSimultaneousShooters) stats.maxSimultaneousShooters = uint64_t(holders);
}

void AiWorld::fireAt(int i, float dt) {
    PedAgent& p = peds_[size_t(i)];
    Combatant& cb = p.combat;
    const CombatSettings& cs = cfg_.combat;
    const WeaponStats& w = cs.weapons[int(cb.weapon)];
    cb.fireTimer -= dt;
    if (cb.reloadTimer > 0.f) { cb.reloadTimer -= dt; p.anim = PedAnim::Reload; if (cb.reloadTimer <= 0) cb.ammo = w.clip; return; }
    if (cb.target == kPlayerId && !cb.token) { p.anim = PedAnim::Aim; return; } // attend son tour, en visant
    if (cb.fireTimer > 0.f) return;
    if (cb.ammo <= 0 && w.clip > 0) { cb.reloadTimer = w.reload; return; }
    cb.fireTimer = w.interval * (0.8f + 0.4f * rng_.uniform());
    if (w.clip > 0) cb.ammo--;
    p.anim = PedAnim::Shoot;
    float d = dist(p.pos, cb.targetPos);
    float pHit = w.accuracy * (0.6f + 0.8f * cb.skill) * maxf(0.f, 1.f - d / maxf(w.range, 1.f) * 0.7f);
    pHit *= minf(1.f, cb.aim / maxf(cs.aimTime, 0.1f));
    bool offscreen = false;
    if (cb.target == kPlayerId && view_) {
        PlayerState pl = view_->player();
        if (cb.faction == Faction::Police && wanted_.level > 0) pHit *= cs.levels[wanted_.level - 1].accuracy;
        if (length(pl.velocity) > 3.f) pHit *= cs.playerRunning;
        if (pl.crouching) pHit *= cs.playerCrouched;
        // Pas de balle « dans le dos » : un tireur que Luca ne peut pas voir touche rarement.
        offscreen = !view_->visibleToCamera(lift(p.pos, p.height + 1.f), 0.5f);
        if (offscreen) pHit *= cs.offscreen;
    }
    bool hit = rng_.chance(saturate(pHit));
    stats.shots++;
    cb.shotsFired++;
    if (hit) { stats.hits++; cb.hits++; }
    GameEvent g;
    g.type = cb.weapon == WeaponClass::Melee ? EventType::Punch : EventType::Gunshot;
    g.source = p.id;
    g.target = cb.target;
    g.position = lift(p.pos, p.height + 1.4f);
    g.weapon = cb.weapon;
    g.strength = hit ? w.damage : 0.f;
    g.custom = hit ? 1u : 0u;
    if (cb.target == kPlayerId) {
        stats.shotsAtPlayer++;
        if (hit) { stats.hitsOnPlayer++; if (offscreen) stats.offscreenHits++; }
    }
    // Le tir lui-même (tout le monde l'entend). La cible n'est pas « ressentie » ici : seul un
    // impact l'est.
    GameEvent heard = g;
    heard.target = kNoEntity;
    if (outbox_.size() < outbox_.capacity()) outbox_.push_back(g);
    pushEvent(heard);
    if (hit && cb.target != kPlayerId) {
        GameEvent s;
        s.type = cb.weapon == WeaponClass::Melee ? EventType::Punch : EventType::Shot;
        s.source = p.id;
        s.target = cb.target;
        s.position = lift(cb.targetPos, 1.f);
        s.strength = w.damage;
        pushEvent(s);
    }
}

// ---------------------------------------------------------------- Décision de combat

void AiWorld::enterCombatAction(int i, CombatAction a) {
    PedAgent& p = peds_[size_t(i)];
    Combatant& cb = p.combat;
    if (cb.act == a) return;
    cb.act = a;
    cb.actStart = time_;
    p.phase = 0;
    p.timer = 0;
    p.speedFactor = 1.f;
    if (a != CombatAction::ShootFromCover && a != CombatAction::Reload && a != CombatAction::Hold) { cb.inCover = false; }
    switch (a) {
        case CombatAction::TakeCover:
        case CombatAction::Advance:
        case CombatAction::Flank:
        case CombatAction::Retreat: {
            int mode = a == CombatAction::TakeCover ? 0 : a == CombatAction::Advance ? 1 : a == CombatAction::Flank ? 2 : 3;
            int k;
            if (findCover(i, cb.targetPos, mode, k)) {
                cb.cover = k;
                Vec2 cp = cb.coverPos;
                if (view_ && !view_->raycast(lift(p.pos, 1.f), lift(cp, 1.f)).blocked && dist(p.pos, cp) < 25.f) pedWalkStraight(i, cp, 2.6f);
                else if (!pedGoTo(i, cp, true)) pedWalkStraight(i, cp, 2.6f);
                p.speedFactor = 2.6f;
                if (a == CombatAction::Flank) stats.flanks++;
                if (a == CombatAction::TakeCover) stats.coversTaken++;
            } else {
                cb.cover = -1;
                cb.act = a == CombatAction::Retreat ? CombatAction::Retreat : CombatAction::Shoot;
                if (a == CombatAction::Retreat) pedFlee(i, cb.targetPos, 2.4f);
                else pedStop(i);
            }
            break;
        }
        case CombatAction::Chase:
            if (!pedGoTo(i, cb.targetPos, true)) pedWalkStraight(i, cb.targetPos, 2.4f);
            p.speedFactor = 2.4f;
            break;
        case CombatAction::Search:
        case CombatAction::Patrol: {
            float r = a == CombatAction::Search ? maxf(wanted_.searchRadius, 15.f) : 15.f;
            Vec2 c = a == CombatAction::Search ? wanted_.lkp : cb.post;
            Vec2 q = c + dirOf(rng_.range(-kPi, kPi)) * rng_.range(0.f, r);
            if (!pedGoTo(i, q)) pedStop(i);
            p.speedFactor = a == CombatAction::Search ? 1.4f : 1.f;
            break;
        }
        case CombatAction::Surrender:
            pedStop(i);
            p.anim = PedAnim::HandsUp;
            sayBark(p, Bark::Plead, 3.f);
            break;
        case CombatAction::Warn:
            pedStop(i);
            sayBark(p, Bark::Warn, 3.f);
            break;
        case CombatAction::Arrest:
            sayBark(p, Bark::Warn, 3.f);
            break;
        default:
            break;
    }
}

void AiWorld::combatDecide(int i) {
    PedAgent& p = peds_[size_t(i)];
    Combatant& cb = p.combat;
    const CombatSettings& cs = cfg_.combat;
    if (p.mind.health <= 0) return;
    if (p.carSeat >= 0) return; // dans une voiture : c'est la voiture qui décide (police)
    PlayerState pl = view_ ? view_->player() : PlayerState();
    Vec2 P = flat(pl.position);
    // ---- Choix de la cible ----
    EntityId tgt = kNoEntity;
    Vec2 tpos;
    bool hostilePlayer = hostileToPlayer(p);
    if (cb.role == CombatRole::Cop) {
        if (wanted_.level > 0) { tgt = kPlayerId; tpos = wanted_.lkp; }
    } else if (hostilePlayer && (p.mind.playerAwareness >= 1.f || (cb.squad >= 0 && squads_[size_t(cb.squad)].target == kPlayerId))) {
        tgt = kPlayerId;
        tpos = P;
    }
    // Clans entre eux, et alliés contre les ennemis de Luca : l'ennemi visible le plus proche.
    float best = 40.f * 40.f;
    for (const PedAgent& o : peds_) {
        if (!o.active || &o == &p || o.combat.role == CombatRole::None || o.mind.health <= 0) continue;
        bool hostile = cb.role == CombatRole::Ally ? hostileToPlayer(o) : relation(cb.faction, o.combat.faction) < -0.3f;
        if (!hostile) continue;
        float d2 = distSq(o.pos, p.pos);
        if (d2 >= best) continue;
        // On le voit, ou on l'entend tirer, ou il est tout près.
        bool loud = o.combat.target != kNoEntity && (o.combat.act == CombatAction::ShootFromCover || o.combat.act == CombatAction::Shoot ||
                                                     o.combat.act == CombatAction::Melee);
        if (!loud && d2 > 10.f * 10.f && seeFactor(i, lift(o.pos, o.height + 1.2f), 0.8f) <= 0.f) continue;
        best = d2;
        if (tgt == kNoEntity || d2 < distSq(tpos, p.pos)) { tgt = o.id; tpos = o.pos; }
    }
    cb.target = tgt;
    // ---- Ce qu'on sait de la cible ----
    cb.targetVisible = false;
    cb.hasPeek = cb.inCover && cb.cover >= 0 && tgt != kNoEntity && peekPoint(cb.cover, tgt == kPlayerId ? P : tpos, cb.peekPos);
    if (cb.inCover && cb.cover == -2 && tgt != kNoEntity && view_) {
        stats.rays++;
        cb.hasPeek = !view_->raycast(lift(p.pos, 1.5f), lift(tgt == kPlayerId ? P : tpos, 1.3f)).blocked;
        cb.peekPos = p.pos;
    }
    if (tgt == kPlayerId) {
        // À couvert, on « voit » la cible si on peut se pencher pour la voir.
        bool sees = (cb.hasPeek && p.mind.playerAwareness >= 1.f) || seeFactor(i, pl.position + Vec3(0, 1.2f, 0), 0.9f) > 0.f;
        sees = sees && (cb.role != CombatRole::Cop || recognizes(p));
        if (sees) {
            cb.targetVisible = true;
            cb.targetPos = P;
            cb.targetSeen = time_;
            if (cb.role == CombatRole::Cop) { wanted_.lkp = P; wanted_.lastSeen = time_; wanted_.seenNow = true; }
        } else if (cb.role == CombatRole::Cop) {
            cb.targetPos = wanted_.lkp; // radio
        }
    } else if (tgt != kNoEntity) {
        cb.targetVisible = true;
        cb.targetPos = tpos;
        cb.targetSeen = time_;
    }
    if (cb.squad >= 0) {
        Squad& sq = squads_[size_t(cb.squad)];
        if (cb.targetVisible && tgt == kPlayerId) { sq.target = tgt; sq.targetPos = cb.targetPos; sq.targetSeen = time_; }
        else if (tgt == kPlayerId && sq.targetSeen > cb.targetSeen) { cb.targetPos = sq.targetPos; cb.targetSeen = sq.targetSeen; }
    }
    // La visée se perd seulement si on n'a plus vu la cible depuis 2 s (se cacher un instant ne la perd pas).
    if (cb.aim > 0 && !cb.targetVisible && time_ - cb.targetSeen > 2.0) cb.aim = 0;
    // ---- Moral ----
    cb.morale = saturate(p.mind.health * 1.1f + 0.3f * p.mind.pers.bravery - 0.5f * p.mind.emo.fear);
    float held = float(time_ - cb.actStart);
    CombatAction next = cb.act;
    if (tgt == kNoEntity) {
        switch (cb.role) {
            case CombatRole::Ally: next = CombatAction::Follow; break;
            case CombatRole::Cop: next = wanted_.level > 0 ? CombatAction::Search : CombatAction::Patrol; break;
            case CombatRole::Gangster: {
                // Luca dans le quartier d'un clan qui ne l'aime pas : avertissement, puis attaque.
                float d = dist(P, p.pos);
                float rel = relation(cb.faction, Faction::Player);
                if (rel < -0.1f && p.mind.playerAwareness >= 1.f && d < 12.f) {
                    if (cb.act != CombatAction::Warn) cb.warnTime = 0;
                    next = CombatAction::Warn;
                    if (cb.warnTime > 4.f || d < 5.f || pl.weaponDrawn) {
                        // Il ne part pas : on devient ennemis (toute la bande).
                        setRelation(cb.faction, Faction::Player, minf(rel, -0.5f));
                    }
                } else next = CombatAction::Hangout;
                break;
            }
            default: next = CombatAction::Hold; break;
        }
        if (cb.role == CombatRole::Cop && cb.act == CombatAction::Search && held < 8.f && !(p.move == PedMove::Route && p.route.arrived)) next = cb.act;
        if (next != cb.act) enterCombatAction(i, next);
        return;
    }
    float d = dist(p.pos, cb.targetPos);
    const WeaponStats& w = cs.weapons[int(cb.weapon)];
    if (cb.morale < 0.3f && p.mind.health < cs.retreatHealth) next = cb.role == CombatRole::Gangster && p.mind.health < 0.2f ? CombatAction::Surrender : CombatAction::Retreat;
    else if (cb.role == CombatRole::Cop && wanted_.level > 0 && cs.levels[wanted_.level - 1].arrest && !pl.weaponDrawn && tgt == kPlayerId)
        next = CombatAction::Arrest; // pas de tir sur un homme désarmé à 1-2 étoiles : on l'arrête
    else if (cb.weapon == WeaponClass::None || cb.weapon == WeaponClass::Melee) next = d > 1.6f ? CombatAction::Chase : CombatAction::Melee;
    else if (cb.ammo <= 0 && w.clip > 0) next = CombatAction::Reload;
    else if (!cb.targetVisible) {
        next = (time_ - cb.targetSeen < 3.0 && cb.inCover) ? CombatAction::Hold : (cb.role == CombatRole::Cop && time_ - cb.targetSeen > 8.0 ? CombatAction::Search : CombatAction::Chase);
    } else if (d > w.range * 0.9f) next = CombatAction::Advance;
    else if (!cb.inCover) {
        bool moving = (cb.act == CombatAction::TakeCover || cb.act == CombatAction::Advance || cb.act == CombatAction::Flank ||
                       cb.act == CombatAction::Retreat) && cb.cover != -1;
        next = moving ? cb.act : CombatAction::TakeCover;
        if (cb.act == CombatAction::Shoot && held < 3.f) next = CombatAction::Shoot; // pas de couverture trouvée
    } else {
        next = CombatAction::ShootFromCover;
        // Coordination : pendant qu'un équipier tient la cible sous son feu, un autre contourne.
        if (!cb.token && held > 4.f && cb.squad >= 0 && squads_[size_t(cb.squad)].count >= 2 && rng_.chance(0.12f)) next = CombatAction::Flank;
        else if (d > cs.idealMax && held > 3.f) next = CombatAction::Advance;
    }
    // Pas d'hésitation : une action de déplacement va au bout (sauf repli ou arrestation).
    bool moving = cb.act == CombatAction::TakeCover || cb.act == CombatAction::Advance || cb.act == CombatAction::Flank || cb.act == CombatAction::Retreat;
    if (moving && next != CombatAction::Retreat && next != CombatAction::Surrender && cb.cover != -1 && held < 6.f) return;
    if (next == CombatAction::Reload && cb.act == CombatAction::ShootFromCover) return; // il recharge à couvert (dans le tir)
    if (next != cb.act) enterCombatAction(i, next);
}

void AiWorld::combatTick(int i, float dt) {
    PedAgent& p = peds_[size_t(i)];
    Combatant& cb = p.combat;
    const CombatSettings& cs = cfg_.combat;
    if (p.carSeat >= 0) return;
    auto face = [&](Vec2 where) {
        Vec2 d = where - p.pos;
        if (lengthSq(d) > 0.01f) p.heading = headingOf(d);
        p.hasLookAt = true;
        p.lookAt = lift(where, 1.5f);
    };
    if (cb.targetVisible) cb.aim += dt;
    PlayerState pl = view_ ? view_->player() : PlayerState();
    switch (cb.act) {
        case CombatAction::Hangout:
            if (dist(p.pos, cb.post) > cb.leash) { if (p.move == PedMove::None) pedGoTo(i, cb.post); }
            else if (p.move == PedMove::None || (p.move == PedMove::Route && p.route.arrived)) {
                pedStop(i);
                p.anim = (p.id % 3 == 0) ? PedAnim::Smoke : PedAnim::Talk;
            }
            break;
        case CombatAction::Warn:
            cb.warnTime += dt;
            face(flat(pl.position));
            p.anim = PedAnim::Point;
            sayBark(p, Bark::Warn, 3.f);
            break;
        case CombatAction::Hold:
            if (p.move != PedMove::None && (p.move != PedMove::Route || p.route.arrived)) pedStop(i);
            p.anim = cb.weapon != WeaponClass::None ? PedAnim::Aim : PedAnim::LookAround;
            if (cb.inCover) p.anim = PedAnim::TakeCover;
            if (cb.target != kNoEntity) face(cb.targetPos);
            break;
        case CombatAction::Patrol:
        case CombatAction::Search:
            if (p.move == PedMove::None || (p.move == PedMove::Route && p.route.arrived)) {
                p.anim = PedAnim::LookAround;
                if (p.timer > 3.f) enterCombatAction(i, CombatAction::None), enterCombatAction(i, cb.role == CombatRole::Cop && wanted_.level > 0 ? CombatAction::Search : CombatAction::Patrol);
            }
            break;
        case CombatAction::Chase:
            if (p.timer > 1.5f) {
                p.timer = 0;
                if (dist(p.pos, cb.targetPos) < 18.f && view_ && !view_->raycast(lift(p.pos, 1.f), lift(cb.targetPos, 1.f)).blocked)
                    pedWalkStraight(i, cb.targetPos, 2.4f);
                else if (!pedGoTo(i, cb.targetPos, true)) pedWalkStraight(i, cb.targetPos, 2.4f);
            }
            if (dist(p.pos, cb.targetPos) < 2.f && !cb.targetVisible) pedStop(i), p.anim = PedAnim::LookAround;
            break;
        case CombatAction::TakeCover:
        case CombatAction::Advance:
        case CombatAction::Flank:
        case CombatAction::Retreat: {
            if (cb.cover == -1) { if (p.move == PedMove::None) cb.act = CombatAction::Shoot; break; }
            Vec2 cp = cb.coverPos;
            if (dist(p.pos, cp) < 0.9f || (p.move == PedMove::Route && p.route.arrived) || p.timer > 12.f) {
                pedStop(i);
                cb.inCover = true;
                cb.peek = 0;
                cb.act = CombatAction::ShootFromCover;
                cb.actStart = time_;
                p.anim = PedAnim::TakeCover;
            } else if (cb.weapon != WeaponClass::None && cb.targetVisible && cb.act != CombatAction::Retreat && cb.token) {
                fireAt(i, dt); // tir en courant (rare, moins précis : la visée repart de zéro)
                cb.aim = minf(cb.aim, 0.3f);
            }
            break;
        }
        case CombatAction::ShootFromCover: {
            // Cycle : se montrer et tirer, puis se cacher.
            cb.peek += dt;
            bool behindCar = cb.cover == -2;
            float showFor = 1.6f, hideFor = 1.3f;
            bool showing = std::fmod(cb.peek + float(p.id % 7) * 0.3f, showFor + hideFor) < showFor;
            face(cb.targetPos);
            if (showing && cb.targetVisible) {
                if (behindCar) p.anim = PedAnim::Aim; // il se relève au-dessus du capot
                else if (cb.hasPeek && dist(p.pos, cb.peekPos) > 0.3f) pedWalkStraight(i, cb.peekPos, 1.2f);
                else if (p.move != PedMove::None) pedStop(i);
                face(cb.targetPos);
                fireAt(i, dt);
                if (p.anim != PedAnim::Shoot && p.anim != PedAnim::Reload) p.anim = PedAnim::Aim;
            } else {
                if (cb.cover != -1 && dist(p.pos, cb.coverPos) > 0.3f) pedWalkStraight(i, cb.coverPos, 1.2f);
                else if (p.move != PedMove::None) pedStop(i);
                p.anim = PedAnim::TakeCover;
                if (cb.ammo < cs.weapons[int(cb.weapon)].clip / 3 && cb.reloadTimer <= 0) cb.reloadTimer = cs.weapons[int(cb.weapon)].reload;
                if (cb.reloadTimer > 0) { cb.reloadTimer -= dt; if (cb.reloadTimer <= 0) cb.ammo = cs.weapons[int(cb.weapon)].clip; }
            }
            break;
        }
        case CombatAction::Shoot:
            if (p.move != PedMove::None) pedStop(i);
            face(cb.targetPos);
            if (cb.targetVisible) fireAt(i, dt); else p.anim = PedAnim::Aim;
            break;
        case CombatAction::Reload:
            if (p.move != PedMove::None) pedStop(i);
            if (cb.reloadTimer <= 0) cb.reloadTimer = cs.weapons[int(cb.weapon)].reload;
            p.anim = PedAnim::Reload;
            cb.reloadTimer -= dt;
            if (cb.reloadTimer <= 0) { cb.ammo = cs.weapons[int(cb.weapon)].clip; cb.act = cb.inCover ? CombatAction::ShootFromCover : CombatAction::Hold; }
            break;
        case CombatAction::Arrest: {
            Vec2 P = flat(pl.position);
            float d = dist(p.pos, P);
            face(P);
            if (d > 1.8f) {
                if (p.timer > 1.f || p.move == PedMove::None) { p.timer = 0; pedWalkStraight(i, P, d > 10.f ? 2.2f : 1.2f); }
                p.anim = d > 8.f ? PedAnim::Run : PedAnim::Aim;
            } else {
                if (p.move != PedMove::None) pedStop(i);
                p.anim = PedAnim::Aim;
            }
            sayBark(p, Bark::Warn, 4.f);
            if (d < cs.arrestDistance + 0.8f && length(pl.velocity) < 0.5f && !pl.weaponDrawn && !pl.inVehicle) cb.arrestTime += dt;
            else cb.arrestTime = maxf(0.f, cb.arrestTime - dt);
            if (cb.arrestTime > cs.arrestTime && !wanted_.arrested) {
                wanted_.arrested = true;
                GameEvent a;
                a.type = EventType::Custom;
                a.custom = 1; // 1 = Luca arrêté
                a.source = p.id;
                a.target = kPlayerId;
                a.position = pl.position;
                if (outbox_.size() < outbox_.capacity()) outbox_.push_back(a);
                stats.arrests++;
            }
            break;
        }
        case CombatAction::Melee: {
            float d = dist(p.pos, cb.targetPos);
            face(cb.targetPos);
            if (d > 1.3f) pedWalkStraight(i, cb.targetPos, 2.f);
            else {
                if (p.move != PedMove::None) pedStop(i);
                cb.fireTimer -= dt;
                if (cb.fireTimer <= 0) {
                    WeaponClass keep = cb.weapon;
                    cb.weapon = WeaponClass::Melee;
                    cb.token = true; // le corps à corps n'attend pas son tour
                    fireAt(i, 0.f);
                    cb.weapon = keep;
                    p.anim = PedAnim::Punch;
                }
            }
            break;
        }
        case CombatAction::Follow: {
            Vec2 P = flat(pl.position);
            float d = dist(p.pos, P);
            if (d > 6.f) {
                if (p.timer > 1.f || p.move == PedMove::None) {
                    p.timer = 0;
                    Vec2 spot = P - dirOf(pl.heading) * 2.5f + rightOf(dirOf(pl.heading)) * (float(int(p.id % 3)) - 1.f) * 1.5f;
                    if (d < 20.f) pedWalkStraight(i, spot, d > 12.f ? 2.6f : 1.4f);
                    else if (!pedGoTo(i, spot, true)) pedWalkStraight(i, spot, 2.6f);
                }
            } else if (d < 3.f && p.move != PedMove::None) pedStop(i);
            break;
        }
        case CombatAction::Surrender:
            p.anim = PedAnim::HandsUp;
            break;
        default: break;
    }
}

} // namespace mai
