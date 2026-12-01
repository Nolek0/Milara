#include "game/CityLife.h"

#include "core/Log.h"
#include "physics/PhysicsWorld.h"
#include "platform/Paths.h"

#include <glm/gtc/matrix_transform.hpp>

#include <SDL.h>

#include <algorithm>
#include <cmath>

namespace milara {

namespace {

const char* const kModels[] = {"passant_h1", "passant_h2", "passant_h3", "passant_h4", "passant_f1", "passant_f2"};
const char* const kCars[] = {"citadine_0", "berline_1", "citadine_2", "berline_3", "citadine_3", "berline_4", "citadine_5", "berline_0", "fourgon_0", "fourgon_4"};
constexpr float kShown = 85.0f;    // metres : au-dela, les passants ne sont pas dessines
constexpr float kShownCars = 190.0f;

mai::Json settings(const char* name)
{
    std::string error;
    mai::Json json = mai::Json::loadFile(paths::asset(std::string("ai/") + name), &error);
    if (!error.empty())
        log::error("Reglages de l'IA : %s", error.c_str());
    return json;
}

}

bool CityLife::init(const ClipSet* clips, PhysicsWorld* world, const std::vector<std::string>& propModels)
{
    clips_ = clips;
    physics_ = world;
    std::string error;
    if (!graph_.load(paths::asset("ai/graphe.bin"), &error)) {
        log::error("Graphe de la ville : %s", error.c_str());
        return false;
    }
    mai::AiConfig config;
    config.maxPeds = 80;
    config.maxCars = 48;
    config.pathBudget = 1600;
    mai::loadPerceptionSettings(settings("perception.json"), config.perception);
    config.decisionsLoaded = mai::loadDecisionSettings(settings("decisions.json"), config.decisions);
    mai::loadPopulationSettings(settings("population.json"), config.population);
    mai::loadCombatSettings(settings("combat.json"), settings("police.json"), config.combat);
    mai::loadDrivingSettings(settings("conduite.json"), config.driving);
    config.population.enabled = true;
    config.gangsEnabled = false; // les clans viendront avec les missions : ils tirent sur Luca
    for (const char* name : kModels) {
        auto model = std::make_unique<CharacterModel>();
        if (model->load(paths::asset(std::string("models/persos/") + name + ".prs")))
            models_.push_back(std::move(model));
    }
    for (const char* name : kCars) {
        const std::string file = std::string("ville/objet_") + name + ".mdl";
        const auto found = std::find(propModels.begin(), propModels.end(), file);
        if (found != propModels.end())
            carModels_.push_back(static_cast<int>(found - propModels.begin()));
    }
    if (models_.empty() || !world_.init(&graph_, this, config)) {
        log::error("IA de la ville indisponible");
        return false;
    }
    if (obstacles_.load(paths::asset("models/ville/obstacles.bin")))
        world_.setObstacles(&obstacles_);
    else
        log::error("Carte des obstacles absente : les passants traverseront les murs");
    for (int i = 0; i < kPeople; ++i)
        bodies_.push_back(std::make_unique<Body>());
    ready_ = true;
    log::info("IA : %d passants differents, %d voitures, graphe de %d noeuds", static_cast<int>(models_.size()),
        static_cast<int>(carModels_.size()), static_cast<int>(graph_.nodes.size()));
    return true;
}

void CityLife::shutdown()
{
    for (const auto& body : bodies_) {
        if (body->instance.model())
            body->instance.shutdown();
    }
    bodies_.clear();
    for (const auto& model : models_)
        model->shutdown();
    models_.clear();
    ready_ = false;
}

void CityLife::dress(Body& body, const mai::PedAgent& ped, int model)
{
    if (!body.instance.model() || body.model != model) {
        if (body.instance.model())
            body.instance.shutdown();
        body.model = model;
        body.instance.init(models_[static_cast<std::size_t>(model)].get());
    }
    body.instance.lowest(1); // un passant n'a jamais la version de gros plan
    body.animator = Animator();
    body.animator.init(clips_, models_[static_cast<std::size_t>(model)].get(), ped.id);
    body.who = ped.id;
    body.shown = mai::PedAnim::Count;
    body.waited = 0.0f;
}

void CityLife::show(Body& body, const mai::PedAgent& ped, float seconds, float away, int frame)
{
    using mai::PedAnim;
    if (ped.anim != body.shown) {
        body.shown = ped.anim;
        const char* standing[] = {"breathing idle", "neutral idle", "homme idle", "happy idle"};
        std::string idle = standing[ped.id % 4u];
        switch (ped.anim) {
        case PedAnim::Sit: idle = "sitting idle"; break;
        case PedAnim::Phone:
        case PedAnim::CallPhone: idle = "talking on phone"; break;
        case PedAnim::Film:
        case PedAnim::Read: idle = "texting while standing"; break;
        case PedAnim::Talk:
        case PedAnim::Argue:
        case PedAnim::Insult:
        case PedAnim::Sell:
        case PedAnim::Point: idle = "talking"; break;
        case PedAnim::Injured: idle = "sad idle"; break;
        case PedAnim::TakeCover: idle = "cover idle"; break;
        case PedAnim::Aim:
        case PedAnim::Shoot:
        case PedAnim::Reload: idle = "pistolet pistol idle"; break;
        case PedAnim::Dead: idle = "dying"; break;
        case PedAnim::Punch: body.animator.play("punching"); break;
        case PedAnim::Shove: body.animator.play("hook punch"); break;
        case PedAnim::Stumble:
        case PedAnim::Block: body.animator.play("hit reaction"); break;
        case PedAnim::Fall: body.animator.play("knocked out"); break;
        case PedAnim::Dive: body.animator.play("falling to roll"); break;
        default: break;
        }
        body.animator.idle(idle);
        body.animator.talk(idle == "talking" || idle == "talking on phone");
    }
    const bool low = ped.anim == PedAnim::Cower || ped.anim == PedAnim::Hide;
    const bool still = ped.anim == PedAnim::Sit || ped.anim == PedAnim::Dead;
    body.animator.move(still ? 0.0f : mai::length(ped.vel), true, low);
    body.animator.emotion(ped.mind.emo.fear > 0.5f ? "peur" : ped.mind.emo.anger > 0.5f ? "colere" : "");
    body.waited += seconds;
    // Au loin, une image sur deux ou sur trois suffit.
    const glm::vec3 chest(ped.pos.x, luca_.position.y + 0.9f, ped.pos.z);
    bool seen = true;
    for (const glm::vec4& plane : planes_)
        seen = seen && glm::dot(glm::vec3(plane), chest) + plane.w > -1.6f;
    const int every = !seen ? 6 : away < 18.0f ? 1 : away < 40.0f ? 2 : 4;
    const glm::vec2 at(ped.pos.x + ped.vel.x * owed_, ped.pos.z + ped.vel.z * owed_);
    const glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), {at.x, groundHeight(at.x, at.y), at.y}), 1.5707963f - ped.heading, glm::vec3(0, 1, 0)); // l'IA mesure ses angles depuis x
    if ((frame + static_cast<int>(ped.id)) % every == 0) {
        body.animator.update(body.waited, place, body.instance, away < 12.0f);
        body.waited = 0.0f;
    } else {
        body.instance.transform = place;
    }
}

void CityLife::update(const Luca& luca, const View& view, float seconds)
{
    if (!ready_)
        return;
    luca_ = luca;
    view_ = view;
    const glm::mat4 m = glm::transpose(view.projection * view.view);
    const glm::vec4 planes[6] = {m[3] + m[0], m[3] - m[0], m[3] + m[1], m[3] - m[1], m[3] + m[2], m[3] - m[2]};
    for (int i = 0; i < 6; ++i)
        planes_[i] = planes[i] / glm::length(glm::vec3(planes[i]));
    if (ground_.size() > 30000u)
        ground_.clear();

    // Bousculer quelqu'un en courant.
    bumpWait_ -= seconds;
    if (bumpWait_ <= 0.0f && !luca.driving && glm::length(luca.velocity) > 2.2f) {
        for (const mai::PedAgent& ped : world_.peds()) {
            if (ped.active && mai::dist(ped.pos, {luca.position.x, luca.position.z}) < 0.75f) {
                mai::GameEvent event;
                event.type = mai::EventType::Bump;
                event.source = mai::kPlayerId;
                event.target = ped.id;
                event.position = {luca.position.x, luca.position.y, luca.position.z};
                event.strength = std::min(glm::length(luca.velocity) / 5.0f, 1.2f);
                events_.push(event);
                bumpWait_ = 1.2f;
                break;
            }
        }
    }

    const Uint64 start = SDL_GetPerformanceCounter();
    // L'IA pense une image sur deux ; entre deux, chacun continue tout droit.
    owed_ += seconds;
    mai::GameEvent out[64];
    if (frame_ % 2 == 0) {
        world_.setTimeOfDay(18.0, 2); // la lumiere du jeu est celle d'une fin d'apres-midi
        world_.update(owed_);
        owed_ = 0.0f;
    }
    const int count = world_.drainOutgoing(out, 64);
    for (int i = 0; i < count; ++i) {
        if (out[i].type == mai::EventType::Punch && out[i].target == mai::kPlayerId)
            hit_ = true;
        if (out[i].type == mai::EventType::Custom && out[i].custom == 1u) {
            log::info("Luca est arrete");
            world_.clearWanted();
        }
    }

    // Les passants les plus proches recoivent un corps.
    struct Near {
        float away;
        int index;
    };
    std::vector<Near> near;
    const std::vector<mai::PedAgent>& peds = world_.peds();
    for (int i = 0; i < static_cast<int>(peds.size()); ++i) {
        const mai::PedAgent& ped = peds[static_cast<std::size_t>(i)];
        if (!ped.active || ped.carSeat >= 0)
            continue;
        const float away = glm::length(glm::vec3(ped.pos.x, luca.position.y, ped.pos.z) - view.position);
        if (away < kShown)
            near.push_back({away, i});
    }
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.away < b.away; });
    const std::size_t most = std::max<std::size_t>(8, static_cast<std::size_t>(static_cast<float>(bodies_.size()) * share_));
    if (near.size() > most)
        near.resize(most);
    for (const auto& body : bodies_)
        body->used = false;
    std::vector<const Near*> homeless;
    for (const Near& item : near) {
        const mai::PedAgent& ped = peds[static_cast<std::size_t>(item.index)];
        const auto found = std::find_if(bodies_.begin(), bodies_.end(), [&](const auto& body) { return body->who == ped.id; });
        if (found == bodies_.end()) {
            homeless.push_back(&item);
        } else {
            (*found)->used = true;
            show(**found, ped, seconds, item.away, frame_);
        }
    }
    for (const Near* item : homeless) {
        const mai::PedAgent& ped = peds[static_cast<std::size_t>(item->index)];
        const int model = static_cast<int>((ped.id * 2654435761u >> 8) % models_.size());
        // De preference un corps deja habille pareil.
        auto found = std::find_if(bodies_.begin(), bodies_.end(), [&](const auto& body) { return !body->used && body->instance.model() && body->model == model; });
        if (found == bodies_.end())
            found = std::find_if(bodies_.begin(), bodies_.end(), [](const auto& body) { return !body->used; });
        if (found == bodies_.end())
            break;
        dress(**found, ped, model);
        (*found)->used = true;
        show(**found, ped, seconds, item->away, frame_);
        (*found)->animator.update(0.0f, (*found)->instance.transform, (*found)->instance, false);
    }
    shownPeople_ = 0;
    for (const auto& body : bodies_) {
        if (!body->used)
            body->who = mai::kNoEntity;
        else
            ++shownPeople_;
    }
    placeCars(seconds);
    ++frame_;
    const float ms = static_cast<float>(SDL_GetPerformanceCounter() - start) * 1000.0f / static_cast<float>(SDL_GetPerformanceFrequency());
    milliseconds_ += (ms - milliseconds_) * 0.05f;
}

void CityLife::fill(const Luca& luca, float seconds)
{
    if (!ready_)
        return;
    luca_ = luca;
    filling_ = true;
    world_.setTimeOfDay(18.0, 2);
    for (float t = 0.0f; t < seconds; t += 0.1f)
        world_.update(0.1f);
    mai::GameEvent out[64];
    while (world_.drainOutgoing(out, 64) > 0) {}
    filling_ = false;
}

void CityLife::placeCars(float seconds)
{
    carPlaces_.clear();
    if (carModels_.empty())
        return;
    struct Solid {
        float away;
        glm::vec3 center;
        float yaw;
    };
    std::vector<Solid> solids;
    for (const mai::CarAgent& car : world_.cars()) {
        if (!car.active)
            continue;
        const float further = car.speed * owed_;
        const glm::vec2 at(car.pos.x + std::cos(car.heading) * further, car.pos.z + std::sin(car.heading) * further);
        const glm::vec3 p(at.x, groundHeight(at.x, at.y), at.y);
        const float away = glm::length(p - view_.position);
        if (away > kShownCars)
            continue;
        // Les modeles regardent vers x.
        const float yaw = -car.heading;
        glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), p), yaw, glm::vec3(0, 1, 0));
        const int model = car.police ? carModels_[1 % carModels_.size()] : carModels_[(car.id * 2654435761u >> 9) % carModels_.size()];
        carPlaces_.emplace_back(model, place);
        if (car.ghostTimer <= 0.0f && away < 60.0f)
            solids.push_back({glm::length(p - luca_.position), p + glm::vec3(0, 0.75f, 0), yaw});
    }
    shownCars_ = static_cast<int>(carPlaces_.size());
    std::sort(solids.begin(), solids.end(), [](const Solid& a, const Solid& b) { return a.away < b.away; });
    for (int i = 0; i < kSolidCars; ++i) {
        const bool on = i < static_cast<int>(solids.size());
        physics_->moveMover(i, on ? solids[static_cast<std::size_t>(i)].center : glm::vec3(0, -500.0f - 5.0f * static_cast<float>(i), 0),
            on ? solids[static_cast<std::size_t>(i)].yaw : 0.0f, {2.1f, 0.70f, 0.85f}, seconds);
    }
}

void CityLife::punch()
{
    if (!ready_)
        return;
    const glm::vec2 ahead(std::sin(luca_.yaw), std::cos(luca_.yaw));
    const mai::PedAgent* best = nullptr;
    float closest = 1.5f;
    for (const mai::PedAgent& ped : world_.peds()) {
        if (!ped.active)
            continue;
        const glm::vec2 to(ped.pos.x - luca_.position.x, ped.pos.z - luca_.position.z);
        const float away = glm::length(to);
        if (away < closest && (away < 0.4f || glm::dot(to / away, ahead) > 0.5f)) {
            closest = away;
            best = &ped;
        }
    }
    if (!best)
        return;
    mai::GameEvent event;
    event.type = mai::EventType::Punch;
    event.source = mai::kPlayerId;
    event.target = best->id;
    event.position = {luca_.position.x, luca_.position.y, luca_.position.z};
    event.weapon = mai::WeaponClass::Melee;
    events_.push(event);
}

std::vector<CharacterModel*> CityLife::models() const
{
    std::vector<CharacterModel*> out;
    for (const auto& model : models_)
        out.push_back(model.get());
    return out;
}

void CityLife::alert(int level)
{
    if (!ready_)
        return;
    for (int i = 0; i < level * 3 && world_.wanted().level < level; ++i)
        world_.addCrime(mai::EventType::Gunshot, {luca_.position.x, luca_.position.z}, true);
}

int CityLife::takeCar(const glm::vec3& near, glm::vec3& place, float& yaw)
{
    if (!ready_ || carModels_.empty())
        return -1;
    int best = -1;
    float close = 3.6f;
    const std::vector<mai::CarAgent>& cars = world_.cars();
    for (std::size_t i = 0; i < cars.size(); ++i) {
        const float away = mai::dist(cars[i].pos, {near.x, near.z});
        if (cars[i].active && !cars[i].police && cars[i].speed < 5.0f && away < close) {
            close = away;
            best = static_cast<int>(i);
        }
    }
    if (best < 0)
        return -1;
    const mai::CarAgent& car = cars[static_cast<std::size_t>(best)];
    place = {car.pos.x, groundHeight(car.pos.x, car.pos.z), car.pos.z};
    yaw = 1.5707963f - car.heading;
    const int model = carModels_[(car.id * 2654435761u >> 9) % carModels_.size()];
    mai::GameEvent event;
    event.type = mai::EventType::VehicleJacked;
    event.source = mai::kPlayerId;
    event.target = car.id;
    event.position = {place.x, place.y, place.z};
    events_.push(event);
    world_.despawnCar(best);
    return model;
}

void CityLife::runOver(const glm::vec3& place, float yaw, float speed)
{
    if (!ready_ || std::fabs(speed) < 3.5f || bumpWait_ > 0.0f)
        return;
    const glm::vec2 ahead(std::sin(yaw), std::cos(yaw));
    for (const mai::PedAgent& ped : world_.peds()) {
        if (!ped.active || ped.carSeat >= 0)
            continue;
        const glm::vec2 to(ped.pos.x - place.x, ped.pos.z - place.z);
        if (std::fabs(glm::dot(to, ahead)) > 2.5f || std::fabs(to.x * ahead.y - to.y * ahead.x) > 1.15f)
            continue;
        mai::GameEvent event;
        event.type = mai::EventType::VehicleHit;
        event.source = mai::kPlayerId;
        event.target = ped.id;
        event.position = {ped.pos.x, place.y, ped.pos.z};
        event.strength = std::min(std::fabs(speed) / 10.0f, 1.5f);
        events_.push(event);
        bumpWait_ = 0.6f;
        return;
    }
}

bool CityLife::hitLuca()
{
    const bool was = hit_;
    hit_ = false;
    return was;
}

void CityLife::collect(std::vector<CharacterInstance*>& people) const
{
    for (const auto& body : bodies_) {
        if (body->used)
            people.push_back(&body->instance);
    }
}

mai::RayResult CityLife::raycast(const mai::Vec3& from, const mai::Vec3& to) const
{
    const glm::vec3 a(from.x, from.y, from.z);
    const glm::vec3 b(to.x, to.y, to.z);
    const float free = physics_->castSphere(a, b, 0.05f);
    mai::RayResult result;
    result.blocked = free < 1.0f;
    result.distance = glm::length(b - a) * free;
    return result;
}

float CityLife::groundHeight(float x, float z) const
{
    // Par cases de 75 cm, gardees en memoire : un seul rayon par case.
    const long long cx = static_cast<long long>(std::floor(x / 0.75f));
    const long long cz = static_cast<long long>(std::floor(z / 0.75f));
    const long long key = cx * 4294967296LL + (cz & 0xFFFFFFFFLL);
    const auto found = ground_.find(key);
    if (found != ground_.end())
        return found->second;
    const glm::vec2 to(x - luca_.position.x, z - luca_.position.z);
    const float base = luca_.position.y;
    if (glm::length(to) > 130.0f)
        return std::min(base, 0.15f); // collisions pas encore chargees
    const glm::vec3 high(x, base + 3.5f, z);
    const glm::vec3 low(x, base - 9.0f, z);
    const float free = physics_->castSphere(high, low, 0.06f);
    if (free >= 1.0f)
        return std::min(base, 0.15f);
    const float height = glm::mix(high.y, low.y, free) - 0.06f;
    ground_[key] = height;
    return height;
}

float CityLife::lightLevel(const mai::Vec3&) const
{
    return 0.9f;
}

mai::PlayerState CityLife::player() const
{
    mai::PlayerState state;
    state.position = {luca_.position.x, luca_.position.y, luca_.position.z};
    state.velocity = {luca_.velocity.x, luca_.velocity.z};
    state.heading = 1.5707963f - luca_.yaw;
    state.crouching = luca_.crouched;
    state.sprinting = luca_.sprinting;
    state.inVehicle = luca_.driving;
    return state;
}

bool CityLife::visibleToCamera(const mai::Vec3& p, float radius) const
{
    if (filling_)
        return false;
    const glm::vec3 at(p.x, p.y + 0.9f, p.z);
    if (glm::length(at - view_.position) > 150.0f)
        return false;
    for (const glm::vec4& plane : planes_) {
        if (glm::dot(glm::vec3(plane), at) + plane.w < -radius - 0.9f)
            return false;
    }
    return physics_->castSphere(view_.position, at, 0.05f) >= 1.0f; // cache derriere un mur : invisible
}

mai::WeatherState CityLife::weather() const
{
    return {};
}

int CityLife::drainEvents(mai::GameEvent* out, int maxCount)
{
    return events_.drain(out, maxCount);
}

}
