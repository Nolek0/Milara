#include "game/Fleet.h"

#include "core/Log.h"
#include "game/CityLife.h"
#include "physics/PhysicsWorld.h"
#include "platform/Input.h"
#include "render/Particles.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace milara {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kCell = 64.0f;
constexpr int kFirstOwn = 10;    // obstacles mobiles : 0 a 9 pour le trafic
constexpr int kOwn = 8;
constexpr int kFirstParked = kFirstOwn + kOwn;
constexpr int kParked = 22;
// Les petits objets que les voitures renversent : nom et masse.
struct LooseKind {
    const char* name;
    float mass;
    bool fuel;
    float health;
};
constexpr LooseKind kLoose[] = {{"scooter", 115.0f, true, 45.0f}, {"velo", 15.0f, false, 999.0f}, {"poubelle", 22.0f, false, 999.0f}, {"panneau", 20.0f, false, 999.0f},
    {"pot", 45.0f, false, 999.0f}, {"jardiniere", 130.0f, false, 999.0f}, {"bacs", 160.0f, false, 999.0f}, {"boite", 60.0f, false, 999.0f}, {"terrasse", 55.0f, false, 999.0f},
    {"etal", 110.0f, false, 999.0f}, {"fleurs", 25.0f, false, 999.0f}, {"borne_eau", 160.0f, false, 999.0f}, {"banc", 90.0f, false, 999.0f}};
constexpr std::size_t kMostWrecks = 18;
// Distances des versions d'une voiture (metres, depuis la camera). Entre deux, un fondu en trame :
// rien ne change d'un coup quand on approche.
constexpr float kHeroIn = 26.0f, kHeroOut = 32.0f; // version complete, puis fondu vers l'allegee
constexpr int kHeroes = 10;
constexpr float kMiddleIn = 54.0f, kMiddleOut = 62.0f; // allegee, puis fondu vers celle de loin
constexpr float kHand = 82.0f; // au-dela, le decor dessine la voiture : le meme objet que notre version de loin
constexpr float kAppear = 1.2f; // secondes pour qu'une voiture du trafic apparaisse en fondu
// Durees, en secondes.
constexpr float kOpen = 0.25f, kSitFrom = 0.70f, kSitTo = 1.55f, kShut = 1.45f, kGo = 2.0f;
constexpr float kOutFrom = 0.45f, kOutTo = 1.25f, kOutShut = 1.20f, kDone = 1.55f;

float ease(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
}

bool Fleet::init(SceneRenderer& renderer, PhysicsWorld& world, CityLife* life, const std::vector<std::string>& objects)
{
    renderer_ = &renderer;
    world_ = &world;
    life_ = life;
    if (!set_.load(objects, renderer.instanceBuffer()))
        return false;
    for (std::size_t i = 0; i < renderer.parkedCount(); ++i) {
        const int type = set_.fromObject(renderer.parkedModel(i));
        if (type < 0)
            continue;
        Parked p;
        p.ref = i;
        p.type = type;
        const glm::mat4& m = renderer.parkedPlace(i);
        p.place = glm::vec3(m[3]);
        p.yaw = std::atan2(m[0].x, m[0].z); // le modele regarde vers x
        p.color = VehicleSet::paint(VehicleSet::mix(static_cast<unsigned>(i) * 2654435761u + 7u), set_.type(type));
        renderer.colorParked(i, p.color);
        cells_[{static_cast<int>(std::floor(p.place.x / kCell)), static_cast<int>(std::floor(p.place.z / kCell))}].push_back(parked_.size());
        parked_.push_back(p);
    }
    solid_.assign(kParked, -1);
    log::info("Voitures garees : %d", static_cast<int>(parked_.size()));
    ready_ = true;
    return true;
}

std::vector<std::string> Fleet::looseNames()
{
    std::vector<std::string> out;
    for (const LooseKind& kind : kLoose)
        out.emplace_back(kind.name);
    return out;
}

// Deux rectangles au sol se touchent-ils ?
bool Fleet::touch(const Contact& a, const Contact& b)
{
    const glm::vec2 to = b.at - a.at;
    const glm::vec2 sideA(-a.ahead.y, a.ahead.x);
    const glm::vec2 sideB(-b.ahead.y, b.ahead.x);
    for (const glm::vec2& axis : {a.ahead, sideA, b.ahead, sideB}) {
        const float reach = a.length * std::fabs(glm::dot(a.ahead, axis)) + a.width * std::fabs(glm::dot(sideA, axis)) + b.length * std::fabs(glm::dot(b.ahead, axis)) + b.width * std::fabs(glm::dot(sideB, axis));
        if (std::fabs(glm::dot(to, axis)) > reach)
            return false;
    }
    return true;
}

Fleet::Contact Fleet::rectangle(const Wreck& w) const
{
    Contact c;
    c.at = {w.pose[3].x, w.pose[3].z};
    // L'axe le plus couche de la boite donne la longueur au sol.
    glm::vec2 best(1.0f, 0.0f);
    float longest = -1.0f;
    for (int k = 0; k < 3; ++k) {
        const glm::vec2 flat(w.pose[k].x * w.half[k], w.pose[k].z * w.half[k]);
        if (glm::length(flat) > longest) {
            longest = glm::length(flat);
            best = flat / std::max(longest, 0.001f);
        }
    }
    c.ahead = best;
    const glm::vec2 side(-best.y, best.x);
    for (int k = 0; k < 3; ++k) {
        const glm::vec2 flat(w.pose[k].x * w.half[k], w.pose[k].z * w.half[k]);
        c.length += std::fabs(glm::dot(flat, best));
        c.width += std::fabs(glm::dot(flat, side));
    }
    return c;
}

Fleet::Wreck* Fleet::addWreck(const Wreck& wreck, const glm::mat4& turn, const glm::vec3& center, const glm::vec3& speed, const glm::vec3& spin)
{
    if (wrecks_.size() >= kMostWrecks) { // la plus vieille qui ne bouge plus s'en va
        std::size_t oldest = 0;
        float most = -1.0f;
        for (std::size_t i = 0; i < wrecks_.size(); ++i) {
            const float rank = wrecks_[i].age + wrecks_[i].still * 2.0f - (wrecks_[i].burning >= 0.0f ? 1000.0f : 0.0f);
            if (rank > most) {
                most = rank;
                oldest = i;
            }
        }
        world_->removeLoose(wrecks_[oldest].body);
        wrecks_.erase(wrecks_.begin() + static_cast<std::ptrdiff_t>(oldest));
    }
    Wreck w = wreck;
    if (w.wheels) { // une vraie voiture : roues, pneus, freins
        glm::mat4 origin = turn;
        origin[3] = glm::vec4(center - glm::mat3(turn) * w.middle, 1.0f);
        w.body = world_->addLooseCar(vehicleSpec(set_.type(w.type)), origin, w.middle, speed, spin);
    } else {
        w.body = world_->addLoose(center, w.half, turn, w.mass, speed, spin);
    }
    if (w.body < 0)
        return nullptr;
    w.pose = turn;
    w.pose[3] = glm::vec4(center, 1.0f);
    w.speed = speed;
    wrecks_.push_back(w);
    return &wrecks_.back();
}

Fleet::Wreck* Fleet::wreckVehicle(const VehicleType& type, int index, const glm::mat4& base, const glm::vec3& color, float health, const glm::vec3& speed, const glm::vec3& spin, int driver)
{
    Wreck w;
    w.type = index;
    w.wheels = driver != kBox && type.wheels.size() >= 2;
    w.driver = driver;
    w.mass = type.mass;
    w.health = health;
    w.color = color;
    w.half = {type.half().x * 0.97f, (type.high.y - 0.06f) * 0.5f, type.half().z * 0.95f};
    w.middle = {type.middle().x, 0.06f + w.half.y, type.middle().z};
    glm::mat4 turn = base;
    turn[3] = glm::vec4(0, 0, 0, 1);
    return addWreck(w, turn, glm::vec3(base * glm::vec4(w.middle, 1.0f)) + glm::vec3(0, 0.03f, 0), speed, spin);
}

// Choc entre la voiture de Luca et une masse : change sa vitesse, donne celle de l'autre. Renvoie la force.
float Fleet::bounce(Vehicle& car, const glm::vec2& normal, float mass, const glm::vec3& theirs, glm::vec3& shove)
{
    const glm::vec3 n(normal.x, 0.0f, normal.y);
    const glm::vec3 mine = car.forward() * car.speed;
    const float closing = glm::dot(mine - theirs, n);
    if (closing < 0.6f)
        return 0.0f;
    if (physical_) { // Jolt calcule lui-meme le choc entre les deux voitures
        shove = glm::vec3(0.0f);
        return closing;
    }
    const float own = car.type->mass;
    const float push = 1.25f * closing / (own + mass);
    shove = n * (push * own) + glm::vec3(0.0f, std::min(closing * 0.10f * std::min(own / mass, 4.0f), 3.2f), 0.0f);
    const float lost = push * mass * glm::dot(n, car.forward() * (car.speed >= 0.0f ? 1.0f : -1.0f));
    const float keep = std::max(std::fabs(car.speed) - std::max(lost, 0.0f), 0.0f);
    car.speed = std::copysign(keep, car.speed);
    return closing;
}

void Fleet::hurt(Wreck& w, float force)
{
    if (w.burnt)
        return;
    const float most = w.type >= 0 ? 100.0f : kLoose[w.kind].health;
    seed_ = VehicleSet::mix(seed_ + 91u);
    w.health -= std::max(force - 4.0f, 0.0f) * (most < 100.0f ? 2.2f + static_cast<float>(seed_ % 100u) * 0.028f : 4.0f);
    if (w.health <= 0.0f && w.burning < 0.0f && (w.type >= 0 || kLoose[w.kind].fuel))
        w.burning = w.type >= 0 ? 5.0f : 1.6f;
}

void Fleet::explode(const glm::vec3& place, float power)
{
    blasts_.push_back({place, power});
    sounds_.emplace_back(Audio::Sound::Explosion, place);
    world_->explode(place - glm::vec3(0, 0.6f, 0), 9.0f * power, 13.0f * power);
    for (Wreck& w : wrecks_) { // les voisines prennent feu a leur tour
        const float away = glm::length(glm::vec3(w.pose[3]) - place);
        if (away < 7.0f * power)
            hurt(w, 4.0f + 34.0f * (1.0f - away / (7.0f * power)));
    }
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const float away = glm::length(cars_[i].position - place);
        if (away < 7.0f * power)
            cars_[i].health -= 110.0f * (1.0f - away / (7.0f * power));
    }
    // Les garees toutes proches sont projetees.
    nearParked(place);
    for (const std::size_t i : close_) {
        Parked& q = parked_[i];
        const glm::vec3 to = q.place - place;
        const float away = glm::length(to);
        if (away > 6.5f * power || q.gone || wrecks_.size() >= kMostWrecks)
            continue;
        q.gone = true;
        renderer_->hideParked(q.ref, true);
        const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), q.place), q.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
        const float force = (1.0f - away / (6.5f * power)) * 6.0f * power;
        const glm::vec3 dir = away > 0.2f ? to / away : glm::vec3(1, 0, 0);
        Wreck* w = wreckVehicle(set_.type(q.type), q.type, base, q.color, 100.0f, dir * force + glm::vec3(0, force * 0.6f, 0), glm::vec3(dir.z, 0.0f, -dir.x) * force * 0.5f);
        if (w)
            hurt(*w, 6.0f + force * 3.0f);
    }
    for (int& slot : solid_) {
        if (slot >= 0 && parked_[static_cast<std::size_t>(slot)].gone)
            slot = -1;
    }
    close_.erase(std::remove_if(close_.begin(), close_.end(), [&](std::size_t i) { return parked_[i].gone; }), close_.end());
}

bool Fleet::takeBlast(Blast& blast)
{
    if (blasts_.empty())
        return false;
    blast = blasts_.back();
    blasts_.pop_back();
    return true;
}

bool Fleet::lucaBurns()
{
    const bool was = lucaBurnt_;
    lucaBurnt_ = false;
    return was;
}

// Ce que la voiture de Luca percute pendant cette image.
void Fleet::dentWreck(Wreck& w, const glm::vec3& point, const glm::vec3& inward, float force)
{
    if (w.type < 0)
        return;
    const glm::mat4 base = glm::translate(w.pose, -w.middle);
    addDent(w.dents, glm::inverse(base), point, inward, force);
}

Fleet::Wreck* Fleet::wreckTraffic(unsigned id, glm::vec3 place, float yaw, float speed, bool police, const glm::vec3& extra, float spin)
{
    CityLife::Traffic q; // copie : la liste du trafic change quand la voiture le quitte
    q.id = id;
    q.place = place;
    q.yaw = yaw;
    q.speed = speed;
    q.police = police;
    if (!life_ || !life_->wreckCar(q.id))
        return nullptr;
    // Son obstacle fixe part tout de suite : l'epave libre prend sa place.
    for (int i = 0; i < CityLife::solidCars(); ++i) {
        if (life_->solidCar(i) == q.id + 1u)
            world_->moveMover(i, {0.0f, -500.0f - 5.0f * static_cast<float>(i), 0.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 0.0f);
    }
    const int type = set_.pick(VehicleSet::mix(q.id), q.police);
    const VehicleType& o = set_.type(type);
    const glm::vec3 ahead(std::sin(q.yaw), 0, std::cos(q.yaw));
    const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), q.place), q.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
    return wreckVehicle(o, type, base, VehicleSet::paint(VehicleSet::mix(q.id + 5u), o), 100.0f, ahead * q.speed + extra,
        {0.0f, std::clamp(spin, -2.5f, 2.5f), 0.0f}, kDriven);
}

void Fleet::chainCrashes()
{
    if (!life_)
        return;
    LooseHit hit;
    while (world_->takeLooseHit(hit)) {
        if (hit.mover < 0 || hit.mover >= CityLife::solidCars())
            continue; // pas une voiture du trafic
        const unsigned id = life_->solidCar(hit.mover);
        if (id == 0u)
            continue;
        // Seule une voiture lancee emporte une voiture du trafic (pas une poubelle ou un velo).
        const bool heavy = std::any_of(wrecks_.begin(), wrecks_.end(), [&](const Wreck& w) { return w.body == hit.loose && w.type >= 0 && w.mass > 400.0f; });
        if (!heavy || hit.speed < 3.0f)
            continue;
        const auto& list = life_->traffic();
        const auto found = std::find_if(list.begin(), list.end(), [&](const CityLife::Traffic& q) { return q.id + 1u == id; });
        if (found == list.end())
            continue;
        // L'epave pousse la voiture du trafic : elle part dans le sens du choc, et toutes deux s'abiment.
        Wreck* w = wreckTraffic(found->id, found->place, found->yaw, found->speed, found->police, hit.normal * (hit.speed * 0.35f), 0.0f);
        if (!w)
            continue;
        dentWreck(*w, hit.point, -hit.normal, hit.speed);
        hurt(*w, hit.speed);
        Wreck* hitter = nullptr; // cherchee apres : la liste a pu changer
        for (Wreck& other : wrecks_)
            if (other.body == hit.loose)
                hitter = &other;
        if (hitter) {
            dentWreck(*hitter, hit.point, hit.normal, hit.speed);
            hurt(*hitter, hit.speed);
        }
        sounds_.emplace_back(hit.speed > 5.0f ? Audio::Sound::Crash : Audio::Sound::Metal, hit.point);
        if (hit.speed > 4.0f)
            sparks_.push_back(hit.point);
    }
}

void Fleet::strike(Vehicle& car, float seconds)
{
    const VehicleType& t = *car.type;
    physical_ = car.serial != 0u && world_->carSerial() == car.serial;
    const glm::vec3 f = car.forward();
    const float going = car.speed * seconds;
    Contact me;
    me.ahead = {f.x, f.z};
    const glm::vec3 center = car.position + f * (t.middle().x + going * 0.5f);
    me.at = {center.x, center.z};
    me.length = t.half().x + std::fabs(going) * 0.5f + 0.08f;
    me.width = t.half().z + 0.06f;
    const float fast = std::fabs(car.speed);
    if (fast < 0.8f)
        return;
    const auto normalTo = [&](const glm::vec2& at) { // du nez de la voiture vers l'autre
        const glm::vec2 to = at - me.at;
        const float along = std::clamp(glm::dot(to, me.ahead), -t.half().x * 0.8f, t.half().x * 0.8f);
        glm::vec2 n = to - me.ahead * along;
        n += me.ahead * (car.speed > 0.0f ? 0.8f : -0.8f);
        return glm::normalize(n + glm::vec2(1e-4f));
    };
    const auto noise = [&](float force, const glm::vec3& at, bool light) {
        if (force > 2.0f)
            sounds_.emplace_back(light ? Audio::Sound::Metal : force > 5.0f ? Audio::Sound::Crash : Audio::Sound::Scrape, at);
        if (force > 4.0f)
            sparks_.push_back(at + glm::vec3(0, 0.5f, 0));
    };
    // Voitures garees.
    if (fast > 1.6f) {
        for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), 10); ++k) {
            Parked& q = parked_[close_[k]];
            if (q.gone)
                continue;
            const VehicleType& o = set_.type(q.type);
            const glm::vec3 ahead(std::sin(q.yaw), 0, std::cos(q.yaw));
            const glm::vec3 c = q.place + ahead * o.middle().x;
            const Contact it{{c.x, c.z}, {ahead.x, ahead.z}, o.half().x, o.half().z};
            if (std::fabs(q.place.y - car.position.y) > 1.5f || !touch(me, it))
                continue;
            glm::vec3 shove(0.0f);
            const glm::vec2 n = normalTo(it.at);
            const float force = bounce(car, n, o.mass, glm::vec3(0.0f), shove);
            if (force <= 0.0f)
                continue;
            q.gone = true;
            renderer_->hideParked(q.ref, true);
            const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), q.place), q.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
            const glm::vec2 arm = me.at + me.ahead * t.half().x * (car.speed > 0 ? 1.0f : -1.0f) - it.at;
            const float spin = (arm.y * shove.x - arm.x * shove.z) * 0.30f;
            Wreck* w = wreckVehicle(o, q.type, base, q.color, 100.0f, shove, {0.0f, std::clamp(spin, -2.5f, 2.5f), 0.0f}, kParked);
            if (w)
                hurt(*w, force);
            car.health -= std::max(force - 5.0f, 0.0f) * 2.2f;
            car.crash = std::max(car.crash, force * 0.6f);
            noise(force, c, false);
        }
        for (std::size_t i = 0; i < solid_.size(); ++i) {
            int& slot = solid_[i];
            if (slot >= 0 && parked_[static_cast<std::size_t>(slot)].gone) {
                slot = -1; // son obstacle fixe part tout de suite : l'epave libre prend sa place
                world_->moveMover(kFirstParked + static_cast<int>(i), {0.0f, -700.0f - 5.0f * static_cast<float>(i), 0.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 0.0f);
            }
        }
        close_.erase(std::remove_if(close_.begin(), close_.end(), [&](std::size_t i) { return parked_[i].gone; }), close_.end());
    }
    // Voitures du trafic.
    if (life_ && fast > 1.6f) {
        for (const CityLife::Traffic& q : life_->traffic()) {
            const int type = set_.pick(VehicleSet::mix(q.id), q.police);
            const VehicleType& o = set_.type(type);
            const glm::vec3 ahead(std::sin(q.yaw), 0, std::cos(q.yaw));
            const glm::vec3 c = q.place + ahead * o.middle().x;
            const Contact it{{c.x, c.z}, {ahead.x, ahead.z}, o.half().x, o.half().z};
            if (glm::length(q.place - car.position) > 14.0f || std::fabs(q.place.y - car.position.y) > 1.5f || !touch(me, it))
                continue;
            glm::vec3 shove(0.0f);
            const glm::vec3 theirs = ahead * q.speed;
            const float force = bounce(car, normalTo(it.at), o.mass, theirs, shove);
            if (force < (physical_ ? 1.0f : 2.0f)) // avec Jolt, le moindre contact rend la voiture a la physique
                continue;
            const glm::vec2 arm = me.at + me.ahead * t.half().x * (car.speed > 0 ? 1.0f : -1.0f) - it.at;
            const float spin = (arm.y * shove.x - arm.x * shove.z) * 0.30f;
            Wreck* w = wreckTraffic(q.id, q.place, q.yaw, q.speed, q.police, shove, spin);
            if (!w)
                continue;
            hurt(*w, force);
            car.health -= std::max(force - 5.0f, 0.0f) * 2.2f;
            car.crash = std::max(car.crash, force * 0.6f);
            noise(force, c, false);
            break;
        }
    }
    // Les autres voitures de Luca.
    for (std::size_t i = 0; i < cars_.size() && fast > 1.6f; ++i) {
        if (static_cast<int>(i) == mine_)
            continue;
        const Vehicle other = cars_[i];
        const VehicleType& o = *other.type;
        const glm::vec3 ahead = other.forward();
        const glm::vec3 c = other.position + ahead * o.middle().x;
        const Contact it{{c.x, c.z}, {ahead.x, ahead.z}, o.half().x, o.half().z};
        if (std::fabs(other.position.y - car.position.y) > 1.5f || !touch(me, it))
            continue;
        glm::vec3 shove(0.0f);
        const float force = bounce(car, normalTo(it.at), o.mass, ahead * other.speed, shove);
        if (force <= 0.0f)
            continue;
        Wreck* w = wreckVehicle(o, other.index, other.ground(), other.color, other.health, shove, glm::vec3(0.0f), kParked);
        if (w) {
            w->dents = other.dents; // garde ses bosses
            hurt(*w, force);
        }
        noise(force, c, false);
        world_->moveMover(kFirstOwn + static_cast<int>(cars_.size()) - 1, {0.0f, -600.0f, 0.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 0.0f);
        cars_.erase(cars_.begin() + static_cast<std::ptrdiff_t>(i));
        if (mine_ > static_cast<int>(i))
            --mine_;
        return; // "car" a pu changer de place en memoire : la suite a l'image suivante
    }
    // Motos, velos, poubelles.
    renderer_->looseAround(center, t.half().x + std::fabs(going) + 3.0f, around_);
    for (const SceneRenderer::Loose& q : around_) {
        const float scale = glm::length(glm::vec3(q.place[0]));
        const glm::vec3 half = (q.high - q.low) * 0.5f * scale;
        const glm::vec3 c(q.place * glm::vec4((q.low + q.high) * 0.5f, 1.0f));
        const glm::vec3 ahead = glm::vec3(q.place[0]) / scale;
        const Contact it{{c.x, c.z}, {ahead.x, ahead.z}, half.x, half.z};
        if (std::fabs(c.y - car.position.y) > 2.2f || !touch(me, it))
            continue;
        glm::vec3 shove(0.0f);
        const LooseKind& kind = kLoose[q.kind];
        const glm::vec2 n = normalTo(it.at);
        const float force = bounce(car, n, kind.mass, glm::vec3(0.0f), shove);
        if (force <= 0.0f)
            continue;
        renderer_->hideLoose(q, true);
        Wreck w;
        w.model = q.model;
        w.kind = q.kind;
        w.scale = scale;
        w.mass = kind.mass;
        w.health = kind.health;
        w.middle = (q.low + q.high) * 0.5f;
        w.half = glm::max(half * 0.96f, glm::vec3(0.06f));
        if (q.kind <= 1)
            w.half.z = q.kind == 0 ? 0.14f : 0.09f; // un deux-roues tient sur une ligne : il tombe
        glm::mat4 turn = q.place;
        for (int k = 0; k < 3; ++k)
            turn[k] /= scale;
        turn[3] = glm::vec4(0, 0, 0, 1);
        const glm::vec3 push(shove.x, 0.0f, shove.z);
        const glm::vec3 tip = glm::vec3(push.z, 0.0f, -push.x) * 0.75f; // bascule dans le sens du choc
        seed_ = VehicleSet::mix(seed_ + 17u);
        const float lean = q.kind <= 1 ? (glm::dot(push, glm::vec3(q.place[2])) >= 0.0f ? 2.6f : -2.6f) : 0.0f;
        Wreck* made = addWreck(w, turn, c + glm::vec3(0, 0.04f, 0), shove, tip + ahead * lean + glm::vec3(0.0f, static_cast<float>(seed_ % 100u) * 0.02f - 1.0f, 0.0f));
        if (made)
            hurt(*made, force);
        noise(std::max(force, 2.5f), c, true);
    }
    // Ce qui est deja renverse : Jolt pousse, mais la voiture ralentit et abime.
    for (Wreck& w : wrecks_) {
        if (w.age - w.lastHit < (w.mass > 400.0f ? 0.12f : 0.35f) || w.age < 0.3f || !touch(me, rectangle(w)) || std::fabs(w.pose[3].y - car.position.y) > 2.0f)
            continue;
        glm::vec3 shove(0.0f);
        const Contact it = rectangle(w);
        const float force = bounce(car, normalTo(it.at), w.mass, w.speed, shove);
        if (force <= 0.0f)
            continue;
        w.lastHit = w.age;
        world_->shoveLoose(w.body, shove, glm::vec3(shove.z, 0.0f, -shove.x) * (w.type >= 0 ? 0.05f : 0.5f));
        hurt(w, force);
        if (w.type >= 0)
            car.health -= std::max(force - 5.0f, 0.0f) * 1.5f;
        noise(force, glm::vec3(w.pose[3]), w.type < 0);
    }
}

void Fleet::stepWrecks(const glm::vec3& luca, float seconds)
{
    if (ram_ && frame_ % 12 == 0) {
        for (const Wreck& w : wrecks_)
            log::info("Essai choc : genre %d, a %.1f %.1f %.1f, debout %.2f, vitesse %.1f, sante %.0f, feu %.1f, brulee %d", w.type >= 0 ? 100 : w.kind, static_cast<double>(w.pose[3].x), static_cast<double>(w.pose[3].y), static_cast<double>(w.pose[3].z),
                static_cast<double>(w.pose[1].y), static_cast<double>(glm::length(w.speed)), static_cast<double>(w.health), static_cast<double>(w.burning), w.burnt ? 1 : 0);
        if (mine_ >= 0)
            log::info("Essai choc : Luca a %.1f m/s, sante %.0f", static_cast<double>(cars_[static_cast<std::size_t>(mine_)].speed), static_cast<double>(cars_[static_cast<std::size_t>(mine_)].health));
    }
    chainCrashes();
    flames_ = 0.0f;
    std::vector<std::pair<glm::vec3, float>> bursts;
    for (std::size_t i = 0; i < wrecks_.size();) {
        Wreck& w = wrecks_[i];
        w.age += seconds;
        const glm::vec3 was = w.speed;
        if (!world_->loosePose(w.body, w.pose, w.speed)) {
            wrecks_.erase(wrecks_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        const float jolt = glm::length(w.speed - was);
        if (w.age > 0.2f && jolt > 3.0f && was.y < -1.5f) // retombe
            sounds_.emplace_back(w.type >= 0 ? Audio::Sound::Crash : Audio::Sound::Metal, glm::vec3(w.pose[3]));
        if (w.age > 0.25f && jolt > 5.5f)
            hurt(w, jolt);
        w.still = glm::length(w.speed) < 0.15f ? w.still + seconds : 0.0f;
        const glm::vec3 at(w.pose[3]);
        if (w.wheels) {
            const float far = glm::length(at - luca);
            if (w.pose[1].y < 0.6f || w.burnt || w.burning >= 0.0f || (w.still > 2.0f && far > 50.0f)) {
                world_->settleLooseCar(w.body); // couchee, en feu, ou loin et arretee : plus besoin des roues
                w.wheels = false;
            } else {
                // Garee : frein a main. Avec un conducteur : surpris un instant, puis il pile (s'il est en etat).
                const bool awake = w.driver == kDriven && w.health > 20.0f;
                const float brake = awake && w.age > 0.6f ? 1.0f : 0.0f;
                const float hand = w.driver == kParked || (awake && glm::length(w.speed) < 1.0f) ? 1.0f : 0.0f;
                world_->brakeLooseCar(w.body, brake, hand);
                world_->looseCarWheels(w.body, w.spin, w.skid);
            }
        }
        // Une voiture sur le toit finit par prendre feu.
        if (w.type >= 0 && !w.burnt && w.burning < 0.0f && w.pose[1].y < -0.2f && w.still > 2.5f)
            w.burning = 4.0f;
        if (w.burning >= 0.0f) {
            w.burning -= seconds;
            flames_ = std::max(flames_, 1.0f);
            flamesAt_ = at;
            if (w.burning < 0.0f) {
                w.burning = -1.0f;
                w.burnt = true;
                w.color = glm::vec3(0.16f, 0.15f, 0.14f);
                w.age = 0.0f;
                bursts.emplace_back(at, w.type >= 0 ? 1.0f : 0.62f);
            }
        }
        const float away = glm::length(at - luca);
        if (away > 160.0f || at.y < -30.0f) {
            world_->removeLoose(w.body);
            wrecks_.erase(wrecks_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        // Une voiture remise sur ses roues redevient une vraie voiture, pour Luca.
        if (w.type >= 0 && !w.burnt && w.burning < 0.0f && w.still > 0.8f && w.pose[1].y > 0.93f && away < 5.0f && state_ == State::Foot) {
            const VehicleType& t = set_.type(w.type);
            const glm::vec3 x(w.pose[0]); // le modele regarde vers x
            Vehicle car;
            glm::vec3 base(w.pose * glm::vec4(-w.middle, 1.0f));
            car.place(&t, w.type, base, std::atan2(x.x, x.z), w.color);
            car.health = w.health;
            world_->removeLoose(w.body);
            wrecks_.erase(wrecks_.begin() + static_cast<std::ptrdiff_t>(i));
            store(car, luca);
            continue;
        }
        if (w.type >= 0 && life_ && away < 90.0f) {
            const Contact c = rectangle(w);
            life_->block(at, std::atan2(c.ahead.x, c.ahead.y), c.length * 2.0f, c.width * 2.0f, 0.0f);
        }
        ++i;
    }
    for (const auto& burst : bursts)
        explode(burst.first, burst.second);
    // Les voitures de Luca, abimees, brulent aussi.
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        Vehicle& c = cars_[i];
        if (c.health <= 0.0f && c.burning < 0.0f)
            c.burning = 5.0f;
        if (c.burning < 0.0f)
            continue;
        c.burning -= seconds;
        flames_ = 1.0f;
        flamesAt_ = c.position;
        if (c.burning > 0.0f)
            continue;
        const bool inside = static_cast<int>(i) == mine_;
        if (inside) {
            lucaBurnt_ = true;
            lucaPlace_ = c.position + c.forward() * 0.5f - glm::vec3(c.forward().z, 0, -c.forward().x) * 2.2f;
            out_ = true;
            leaveNow();
        }
        const glm::vec3 at = c.position;
        Wreck* w = wreckVehicle(*c.type, c.index, c.ground(), glm::vec3(0.16f, 0.15f, 0.14f), 0.0f, glm::vec3(0, 3.5f, 0), glm::vec3(0.6f, 0.4f, 0.8f));
        if (w)
            w->burnt = true;
        world_->moveMover(kFirstOwn + static_cast<int>(cars_.size()) - 1, {0.0f, -600.0f, 0.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 0.0f);
        cars_.erase(cars_.begin() + static_cast<std::ptrdiff_t>(i));
        if (mine_ > static_cast<int>(i))
            --mine_;
        explode(at + glm::vec3(0, 0.6f, 0), 1.0f);
        break;
    }
}

glm::vec3 Fleet::crashTest(const glm::vec3& from, float yaw, bool bike, float speed)
{
    glm::vec3 place = from;
    glm::vec3 goal = from;
    if (bike) {
        renderer_->looseAround(from, 180.0f, around_);
        float most = -1.0f;
        for (const SceneRenderer::Loose& q : around_) { // la moto la plus loin des voitures garees
            if (q.kind != 0)
                continue;
            const glm::vec3 at(q.place[3]);
            nearParked(at);
            const float clear = close_.empty() ? 60.0f : glm::length(parked_[close_.front()].place - at);
            if (clear > most) {
                most = clear;
                goal = at;
            }
        }
        log::info("Essai choc : moto a %.1f m de toute voiture", static_cast<double>(most));
    } else {
        nearParked(from);
        if (!close_.empty())
            goal = parked_[close_.front()].place;
    }
    for (int k = 0; k < 24; ++k) { // un elan sans mur
        const float a = 6.2831853f * static_cast<float>(k) / 24.0f;
        const glm::vec3 back = goal - glm::vec3(std::sin(a), 0, std::cos(a)) * 13.0f + glm::vec3(0, 1.2f, 0);
        if (world_->castSphere(back, goal + glm::vec3(0, 1.2f, 0), 0.9f) >= 1.0f && world_->castSphere(back, back - glm::vec3(0, 3.0f, 0), 0.2f) < 1.0f) {
            place = back - glm::vec3(0, 1.2f, 0);
            yaw = a;
            break;
        }
    }
    const int type = std::max(set_.find("rondine"), 0);
    Vehicle car;
    car.place(&set_.type(type), type, place, yaw, glm::vec3(0.6f, 0.07f, 0.06f));
    cars_.push_back(car);
    mine_ = static_cast<int>(cars_.size()) - 1;
    state_ = State::Drive;
    clip_ = "driving";
    cars_.back().speed = speed;
    crash_ = 0.0f;
    burn_ = false;
    ram_ = true;
    return place;
}

void Fleet::shutdown()
{
    for (const Wreck& w : wrecks_)
        world_->removeLoose(w.body);
    wrecks_.clear();
    set_.shutdown();
    cars_.clear();
    ready_ = false;
}

int Fleet::store(const Vehicle& car, const glm::vec3& luca)
{
    if (static_cast<int>(cars_.size()) < kOwn) {
        cars_.push_back(car);
        return static_cast<int>(cars_.size()) - 1;
    }
    int far = -1;
    float most = -1.0f;
    for (int i = 0; i < static_cast<int>(cars_.size()); ++i) {
        const float away = glm::length(cars_[static_cast<std::size_t>(i)].position - luca);
        if (i != mine_ && away > most) {
            most = away;
            far = i;
        }
    }
    cars_[static_cast<std::size_t>(far)] = car;
    return far;
}

void Fleet::add(const std::string& name, const glm::vec3& place, float yaw)
{
    const int type = set_.find(name);
    if (type < 0)
        return;
    Vehicle car;
    seed_ = VehicleSet::mix(seed_ + 31u);
    car.place(&set_.type(type), type, place, yaw, VehicleSet::paint(seed_, set_.type(type)));
    clearParked(place, yaw, set_.type(type));
    store(car, place);
}

void Fleet::showroom(const glm::vec3& place, float yaw)
{
    const glm::vec3 ahead(std::sin(yaw), 0, std::cos(yaw));
    const glm::vec3 right(-ahead.z, 0, ahead.x);
    for (int i = 0; i < set_.count(); ++i) {
        Vehicle car;
        const float along = 6.0f + static_cast<float>(i / 6) * 9.5f;
        const float across = (static_cast<float>(i % 6) - 2.5f) * 4.6f;
        car.place(&set_.type(i), i, place + ahead * along + right * across, yaw + kPi + 0.55f, VehicleSet::paint(VehicleSet::mix(static_cast<unsigned>(i) * 77u + 3u), set_.type(i)));
        if (i % 5 == 1) {
            for (std::size_t k = 0; k < car.wanted.size(); ++k)
                car.wanted[k] = car.doors[k] = car.type->parts[k].hinged ? 1.0f : 0.0f;
        }
        cars_.push_back(car);
    }
}

void Fleet::sit(const std::string& what)
{
    const std::string name = what.substr(0, what.find(':'));
    const std::string mode = what.size() > name.size() ? what.substr(name.size() + 1) : "";
    cockpit_ = mode == "dedans";
    burn_ = mode == "fumee";
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        if (cars_[i].type->id == name) {
            mine_ = static_cast<int>(i);
            state_ = State::Drive;
            clip_ = "driving";
        }
    }
}

glm::vec3 Fleet::doorPlace(const Vehicle& car, const std::string& door) const
{
    const VehicleType& t = *car.type;
    const int part = t.part(door);
    const float side = door == "porte_ad" || door == "porte_rd" ? 1.0f : -1.0f; // la gauche est -z
    glm::vec3 local(t.seat.x + 0.10f, 0.0f, side * (t.half().z + 0.55f));
    if (door == "coffre" || door == "coffre_d")
        local = {t.low.x - 0.65f, 0.0f, 0.0f};
    else if (part >= 0 && (door == "porte_rg" || door == "porte_rd"))
        local.x = t.parts[static_cast<std::size_t>(part)].at.x - 0.55f;
    return glm::vec3(car.ground() * glm::vec4(local, 1.0f));
}

int Fleet::nearest(const glm::vec3& luca, float& away) const
{
    int best = -1;
    away = 1.0e9f;
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const VehicleType& t = *cars_[i].type;
        // Distance au rectangle de la voiture.
        const glm::vec3 local = glm::vec3(glm::inverse(cars_[i].ground()) * glm::vec4(luca, 1.0f)) - t.middle();
        const float dx = std::max(std::fabs(local.x) - t.half().x, 0.0f);
        const float dz = std::max(std::fabs(local.z) - t.half().z, 0.0f);
        const float d = std::hypot(dx, dz);
        if (d < away && std::fabs(local.y) < 3.0f) {
            away = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

void Fleet::nearParked(const glm::vec3& place)
{
    close_.clear();
    const int cx = static_cast<int>(std::floor(place.x / kCell));
    const int cz = static_cast<int>(std::floor(place.z / kCell));
    for (int x = cx - 2; x <= cx + 2; ++x) {
        for (int z = cz - 2; z <= cz + 2; ++z) {
            const auto found = cells_.find({x, z});
            if (found == cells_.end())
                continue;
            for (const std::size_t i : found->second) {
                const glm::vec3 to = parked_[i].place - place;
                if (!parked_[i].gone && to.x * to.x + to.z * to.z < 95.0f * 95.0f) // jusqu'ou nous les dessinons (kHand)
                    close_.push_back(i);
            }
        }
    }
    std::sort(close_.begin(), close_.end(), [&](std::size_t a, std::size_t b) {
        const glm::vec3 x = parked_[a].place - place;
        const glm::vec3 y = parked_[b].place - place;
        return x.x * x.x + x.z * x.z < y.x * y.x + y.z * y.z;
    });
    // Les plus proches sont des obstacles.
    for (int& slot : solid_) {
        const auto end = close_.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(close_.size(), kParked));
        if (slot >= 0 && std::find(close_.begin(), end, static_cast<std::size_t>(slot)) == end)
            slot = -1;
    }
    for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), kParked); ++k) {
        const int want = static_cast<int>(close_[k]);
        if (std::find(solid_.begin(), solid_.end(), want) != solid_.end())
            continue;
        const auto free = std::find(solid_.begin(), solid_.end(), -1);
        if (free != solid_.end())
            *free = want;
    }
    for (int i = 0; i < kParked; ++i) {
        const int who = solid_[static_cast<std::size_t>(i)];
        if (who < 0) {
            world_->moveMover(kFirstParked + i, {0.0f, -700.0f - 5.0f * static_cast<float>(i), 0.0f}, 0.0f, {2.1f, 0.7f, 0.85f}, 0.0f);
            continue;
        }
        const Parked& p = parked_[static_cast<std::size_t>(who)];
        const VehicleType& t = set_.type(p.type);
        const glm::vec3 ahead(std::sin(p.yaw), 0, std::cos(p.yaw));
        world_->moveMover(kFirstParked + i, p.place + ahead * t.middle().x + glm::vec3(0, 0.15f + t.high.y * 0.5f, 0), p.yaw - kPi * 0.5f,
            {t.half().x * 0.96f, t.high.y * 0.5f - 0.17f, t.half().z * 0.92f}, 0.0f);
    }
}

int Fleet::takeParked(const glm::vec3& luca, float within)
{
    for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), 4); ++k) {
        Parked& p = parked_[close_[k]];
        const VehicleType& t = set_.type(p.type);
        Vehicle car;
        car.place(&t, p.type, p.place, p.yaw, p.color);
        const glm::vec3 local = glm::vec3(glm::inverse(car.ground()) * glm::vec4(luca, 1.0f)) - t.middle();
        if (std::hypot(std::max(std::fabs(local.x) - t.half().x, 0.0f), std::max(std::fabs(local.z) - t.half().z, 0.0f)) > within)
            continue;
        p.gone = true;
        renderer_->hideParked(p.ref, true);
        for (int& slot : solid_) {
            if (slot == static_cast<int>(close_[k]))
                slot = -1;
        }
        close_.erase(close_.begin() + static_cast<std::ptrdiff_t>(k));
        return store(car, luca);
    }
    return -1;
}

void Fleet::clearParked(const glm::vec3& place, float yaw, const VehicleType& type)
{
    nearParked(place);
    const glm::vec3 ahead(std::sin(yaw), 0, std::cos(yaw));
    const float reach = type.half().x + 0.3f;
    for (const std::size_t i : close_) {
        Parked& p = parked_[i];
        const VehicleType& t = set_.type(p.type);
        const glm::vec3 to = p.place - place;
        const float along = std::clamp(glm::dot(to, ahead), -reach, reach);
        if (glm::length(glm::vec2(to.x - ahead.x * along, to.z - ahead.z * along)) > t.half().x * 0.75f + type.half().z)
            continue;
        p.gone = true;
        renderer_->hideParked(p.ref, true);
    }
    close_.erase(std::remove_if(close_.begin(), close_.end(), [&](std::size_t i) { return parked_[i].gone; }), close_.end());
    for (int& slot : solid_) {
        if (slot >= 0 && parked_[static_cast<std::size_t>(slot)].gone)
            slot = -1;
    }
}

int Fleet::takeTraffic(const glm::vec3& luca)
{
    glm::vec3 place;
    float yaw = 0.0f;
    unsigned id = 0;
    bool police = false;
    if (!life_ || !life_->takeCar(luca, place, yaw, id, police))
        return -1;
    const int type = set_.pick(VehicleSet::mix(id), police);
    Vehicle car;
    car.place(&set_.type(type), type, place, yaw, VehicleSet::paint(VehicleSet::mix(id + 5u), set_.type(type)));
    return store(car, luca);
}

bool Fleet::left(glm::vec3& place, float& yaw)
{
    if (!out_)
        return false;
    out_ = false;
    place = lucaPlace_;
    yaw = lucaYaw_;
    return true;
}

bool Fleet::besideParked(const glm::vec3& luca, glm::vec3& place)
{
    nearParked(luca);
    if (close_.empty())
        return false;
    const Parked& p = parked_[close_.front()];
    const VehicleType& t = set_.type(p.type);
    const glm::vec3 ahead(std::sin(p.yaw), 0, std::cos(p.yaw));
    place = p.place + glm::vec3(ahead.z, 0, -ahead.x) * (t.half().z + 0.6f) + ahead * t.seat.x;
    return true;
}

float Fleet::towardParked(const glm::vec3& from, float& away) const
{
    if (close_.empty())
        return 0.0f;
    const Parked& p = parked_[close_.front()];
    const glm::vec3 to = p.place + glm::vec3(std::sin(p.yaw), 0, std::cos(p.yaw)) * set_.type(p.type).seat.x - from;
    away = glm::length(to);
    return std::atan2(to.x, to.z);
}

bool Fleet::parkedBack() const
{
    return std::any_of(parked_.begin(), parked_.end(), [this](const Parked& p) { return p.gone && !renderer_->parkedHidden(p.ref); });
}

void Fleet::leaveNow()
{
    if (mine_ >= 0) {
        Vehicle& car = cars_[static_cast<std::size_t>(mine_)];
        std::fill(car.wanted.begin(), car.wanted.end(), 0.0f);
        car.speed = 0.0f;
    }
    mine_ = -1;
    state_ = State::Foot;
    cockpit_ = false;
    clip_ = "breathing idle";
}

glm::vec3 Fleet::eye() const
{
    const Vehicle& c = cars_[static_cast<std::size_t>(mine_)];
    return c.world(c.type->seat + glm::vec3(-0.08f, 0.74f, 0.0f));
}

void Fleet::update(const Input& input, const glm::vec3& luca, float lucaYaw, bool locked, bool pilot, float seconds)
{
    if (!ready_)
        return;
    ++frame_;
    hint_.clear();
    if (tour_ > 0.0f) {
        const State now = state_;
        tour_ += seconds;
        if (now != told_) {
            told_ = now;
            if (parkedBack())
                log::error("Essai voiture : une voiture prise est revenue dans le decor");
            log::info("Essai voiture : etat %d a %.1f s, Luca %.1f %.1f %.1f, garees %d", static_cast<int>(now), static_cast<double>(tour_), static_cast<double>(luca.x), static_cast<double>(luca.y), static_cast<double>(luca.z), static_cast<int>(close_.size()));
        }
    }
    if (frame_ % 6 == 0)
        nearParked(mine_ >= 0 ? cars_[static_cast<std::size_t>(mine_)].position : luca);
    if (world_->carSerial() != 0u && (state_ != State::Drive || mine_ < 0
            || cars_[static_cast<std::size_t>(mine_)].serial != world_->carSerial()))
        world_->removeCar(); // Luca est descendu : la voiture redevient du decor
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        cars_[i].road = grip_;
        if (static_cast<int>(i) != mine_ || state_ != State::Drive)
            cars_[i].rest(*world_, seconds);
    }
    stepWrecks(luca, seconds);
    if (state_ != State::Drive)
        world_->movePusher(glm::vec3(0.0f), 0.0f, glm::vec3(0.0f), seconds);

    if (state_ == State::Foot) {
        float away = 0.0f;
        const int best = nearest(luca, away);
        const bool press = (input.pressed(Button::X) || pilot || (tour_ > 0.5f && tour_ < 1.5f)) && !locked;
        int chosen = away < 1.9f ? best : -1;
        if (chosen < 0) {
            // Une voiture garee, ou arretee dans la circulation.
            bool some = false;
            for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), 3); ++k) {
                const Parked& p = parked_[close_[k]];
                some = some || glm::length(p.place - luca) < set_.type(p.type).half().x + 1.9f;
            }
            if (some && !locked)
                hint_ = "X : ouvrir la voiture";
            if (press) {
                chosen = takeParked(luca, 1.9f);
                if (chosen < 0)
                    chosen = takeTraffic(luca);
            }
            if (chosen < 0)
                return;
        }
        Vehicle& car = cars_[static_cast<std::size_t>(chosen)];
        // La portiere la plus proche : conducteur, passager, arriere ou coffre.
        std::string door = "porte_ag";
        float close = 1.0e9f;
        for (const char* name : {"porte_ag", "porte_ad", "porte_rg", "porte_rd", "coffre"}) {
            if (car.type->part(name) < 0)
                continue;
            const float d = glm::length(doorPlace(car, name) - luca) + (std::string(name) == "porte_ag" || std::string(name) == "porte_ad" ? -0.35f : 0.0f);
            if (d < close) {
                close = d;
                door = name;
            }
        }
        const bool front = door == "porte_ag" || door == "porte_ad";
        const int part = car.type->part(door);
        const bool opened = part >= 0 && car.wanted[static_cast<std::size_t>(part)] > 0.5f;
        if (!locked)
            hint_ = front ? "X : monter (" + car.type->title + ")" : std::string(opened ? "X : fermer " : "X : ouvrir ") + (door == "coffre" ? "le coffre" : "la portière");
        if (!press)
            return;
        if (!front) {
            for (const char* name : {door.c_str(), door == "coffre" ? "coffre_d" : door.c_str()}) {
                const int k = car.type->part(name);
                if (k >= 0)
                    car.wanted[static_cast<std::size_t>(k)] = opened ? 0.0f : 1.0f;
            }
            sounds_.emplace_back(opened ? Audio::Sound::DoorClose : Audio::Sound::DoorOpen, car.position);
            return;
        }
        mine_ = chosen;
        door_ = door;
        state_ = State::Enter;
        time_ = 0.0f;
        from_ = luca;
        fromYaw_ = lucaYaw;
        lucaPlace_ = luca;
        lucaYaw_ = lucaYaw;
        hint_.clear();
        return;
    }

    Vehicle& car = cars_[static_cast<std::size_t>(mine_)];
    const VehicleType& t = *car.type;
    const int part = t.part(door_);
    const glm::vec3 step = doorPlace(car, door_);
    // Assis : la racine du personnage est sous le siege.
    const glm::vec3 seat = car.world(t.seat + glm::vec3(0.02f, -0.46f, 0.0f));
    const float was = time_;
    time_ += seconds;
    const auto passed = [&](float at) { return was < at && time_ >= at; };
    const auto setDoor = [&](float open) {
        if (part >= 0)
            car.wanted[static_cast<std::size_t>(part)] = open;
    };
    if (state_ == State::Enter) {
        const float walk = ease(time_ / 0.65f);
        if (time_ < kSitFrom) {
            lucaPlace_ = glm::mix(from_, step, walk);
            const float face = car.yaw + (door_ == "porte_ad" ? kPi * 0.5f : -kPi * 0.5f);
            lucaYaw_ = fromYaw_ + std::remainder(face - fromYaw_, 2.0f * kPi) * walk;
            clip_ = "breathing idle";
        } else {
            const float k = ease((time_ - kSitFrom) / (kSitTo - kSitFrom));
            lucaPlace_ = glm::mix(step, seat, k);
            lucaYaw_ = car.yaw + (door_ == "porte_ad" ? kPi * 0.5f : -kPi * 0.5f) * (1.0f - k);
        }
        if (passed(kOpen)) {
            setDoor(1.0f);
            sounds_.emplace_back(Audio::Sound::DoorOpen, car.position);
        }
        if (passed(kSitFrom)) {
            once_ = "entering car";
            clip_ = "driving";
        }
        if (passed(kShut))
            setDoor(0.0f);
        if (passed(kShut + 0.40f))
            sounds_.emplace_back(Audio::Sound::DoorClose, car.position);
        if (passed(kSitTo))
            sounds_.emplace_back(Audio::Sound::Start, car.position);
        if (time_ >= kGo) {
            state_ = State::Drive;
            log::info("Au volant : %s", t.title.c_str());
        }
        return;
    }
    if (state_ == State::Leave) {
        const float k = ease((time_ - kOutFrom) / (kOutTo - kOutFrom));
        lucaPlace_ = glm::mix(seat, step, k);
        lucaYaw_ = car.yaw + (door_ == "porte_ad" ? -kPi * 0.5f : kPi * 0.5f) * k;
        if (passed(0.02f)) {
            setDoor(1.0f);
            sounds_.emplace_back(Audio::Sound::DoorOpen, car.position);
        }
        if (passed(kOutFrom)) {
            once_ = "exiting car";
            clip_ = "breathing idle";
        }
        if (passed(kOutShut))
            setDoor(0.0f);
        if (passed(kOutShut + 0.38f))
            sounds_.emplace_back(Audio::Sound::DoorClose, car.position);
        if (time_ >= kDone) {
            lucaPlace_ = step;
            setDoor(0.0f);
            state_ = State::Foot;
            mine_ = -1;
            out_ = true;
        }
        return;
    }

    // --- Au volant ---
    Vehicle::Controls controls;
    if (!locked) {
        controls.throttle = (input.held(Button::ZR) ? 1.0f : 0.0f) - (input.held(Button::ZL) ? 1.0f : 0.0f);
#ifndef __SWITCH__
        if (controls.throttle == 0.0f)
            controls.throttle = input.left().y; // clavier
#endif
        controls.steer = input.left().x;
        controls.handbrake = input.held(Button::B);
        if (pilot)
            controls.throttle = 0.7f;
        if (tour_ > 0.0f) // essai
            controls.throttle = tour_ < 5.5f ? 0.6f : car.speed > 0.4f ? -1.0f : 0.0f;
        if (burn_) { // essai : les roues patinent sur place
            controls.throttle = 1.0f;
            controls.handbrake = true;
        }
    } else {
        controls.throttle = car.speed > 0.6f ? -1.0f : 0.0f;
        controls.handbrake = true;
    }
    if (ram_)
        controls = {1.0f, 0.0f, false};
    const std::size_t had = cars_.size();
    strike(car, seconds);
    if (cars_.size() != had)
        return;
    const float shock = car.crash;
    car.crash = 0.0f;
    car.update(*world_, controls, seconds);
    CarHit hit;
    if (physical_ && world_->takeCarHit(hit)) { // Jolt a vu le choc : bosses aux deux voitures, la ou elles se touchent
        car.hit(hit.point, -hit.normal, hit.speed);
        if (hit.loose >= 0) {
            for (Wreck& w : wrecks_) {
                if (w.body == hit.loose) {
                    dentWreck(w, hit.point, hit.normal, hit.speed);
                    hurt(w, hit.speed);
                }
            }
        }
        if (hit.speed > 4.0f)
            sparks_.push_back(hit.point);
    }
    {
        const glm::vec3 f = car.forward();
        const glm::vec3 half(t.half().x * 0.90f, std::max(t.high.y * 0.5f - 0.16f, 0.4f), t.half().z * 0.86f); // un peu plus petit : le choc est deja compte
        world_->movePusher(car.position + f * t.middle().x + glm::vec3(0, half.y + 0.18f, 0), car.yaw - kPi * 0.5f, half, seconds);
    }
    if (car.gear != lastGear_) { // le levier, a peine entendu
        if (std::fabs(car.speed) > 2.0f)
            sounds_.emplace_back(Audio::Sound::Shift, car.position);
        lastGear_ = car.gear;
    }
    if ((t.race || t.cylinders >= 8) && lastThrottle_ > 0.8f && controls.throttle < 0.05f && car.rpm > t.redline * 0.7f) {
        seed_ = VehicleSet::mix(seed_ + 57u);
        if (seed_ % 100u < 55u) { // une petarade quand on leve le pied haut dans les tours
            const glm::vec3 pipe = t.exhausts.empty() ? glm::vec3(t.low.x, 0.3f, 0.0f) : t.exhausts.front();
            sounds_.emplace_back(Audio::Sound::Backfire, car.world(pipe));
        }
    }
    lastThrottle_ = controls.throttle;
    if (car.crash > 4.0f) { // contre un mur
        crash_ = std::max(crash_, car.crash);
        sounds_.emplace_back(car.crash > 9.0f ? Audio::Sound::Crash : Audio::Sound::Metal, car.position);
        if (car.crash > 14.0f)
            sounds_.emplace_back(Audio::Sound::Glass, car.position);
        car.health -= (car.crash - 4.0f) * 2.4f;
    }
    crash_ = std::max(crash_, shock);
    car.crash = 0.0f;
    horn_ = input.held(Button::L) && !locked;
    if (input.pressed(Button::RightStick))
        cockpit_ = !cockpit_;
    lucaPlace_ = car.world(t.seat + glm::vec3(0.02f, -0.46f, 0.0f)); // apres le deplacement
    lucaYaw_ = car.yaw;
    clip_ = "driving";
    if ((input.pressed(Button::X) || tour_ > 8.0f) && !locked && std::fabs(car.speed) < 5.0f) {
        car.speed = 0.0f;
        cockpit_ = false;
        // Un mur du cote conducteur : on sort de l'autre cote.
        door_ = "porte_ag";
        const glm::vec3 up(0, 1.0f, 0);
        const glm::vec3 left = doorPlace(car, "porte_ag");
        if (world_->castSphere(car.position + up, left + up, 0.3f) < 1.0f)
            door_ = "porte_ad";
        state_ = State::Leave;
        time_ = 0.0f;
    }
}

void Fleet::drawShape(const Shape& s, int level, float fade)
{
    const VehicleType& t = *s.type;
    const auto hero = [&](const StaticModel& model, const glm::mat4& m, bool glass) { renderer_->hero(model, m, s.color, glass, fade, s.lights); };
    if (level == 2) {
        if (const StaticModel* far = renderer_->propModel(t.far))
            hero(*far, s.base, false);
        return;
    }
    const bool moved = s.own && std::any_of(s.own->doors.begin(), s.own->doors.end(), [](float d) { return d > 0.002f; });
    const std::string wheelName = level == 0 ? "roue" : "roue1";
    if (level == 0 && s.own && moved) {
        for (std::size_t i = 0; i < t.parts.size(); ++i) {
            const VehicleType::Part& p = t.parts[i];
            if (p.name == "complet" || p.name == "roue" || p.name == "roue1" || p.name == "corps1" || p.name == "volant")
                continue;
            const glm::mat4 m = s.body * t.partPlace(p, s.own->doors[i]);
            hero(p.solid, m, false);
            hero(p.glass, m, true);
        }
    } else if (level == 0) {
        const VehicleType::Part& whole = t.parts[static_cast<std::size_t>(t.part("complet"))];
        hero(whole.solid, s.body, false);
        hero(whole.glass, s.body, true);
    } else {
        hero(t.parts[static_cast<std::size_t>(t.part("corps1"))].solid, s.body, false);
    }
    if (level == 0) {
        const int v = t.part("volant");
        if (v >= 0) {
            glm::mat4 m = glm::translate(s.body, t.steering);
            m = glm::rotate(m, 0.42f, glm::vec3(0, 0, 1));
            m = glm::rotate(m, s.steer * 3.4f, glm::vec3(1, 0, 0));
            hero(t.parts[static_cast<std::size_t>(v)].solid, m, false);
        }
    }
    const StaticModel& wheel = t.parts[static_cast<std::size_t>(t.part(wheelName))].solid;
    for (const VehicleType::Wheel& w : t.wheels) {
        const bool left = w.at.z < 0.0f;
        const bool driven = t.drive == 2 || (t.drive == 0) == w.front;
        const float angle = driven ? s.driveSpin : s.spin;
        for (int k = 0; k < (w.dual ? 2 : 1); ++k) {
            glm::vec3 at = w.at;
            at.z += (left ? 1.0f : -1.0f) * static_cast<float>(k) * (t.wheelWidth + 0.03f);
            glm::mat4 m = glm::translate(s.base, at);
            if (w.front)
                m = glm::rotate(m, -s.steer, glm::vec3(0, 1, 0));
            m = glm::rotate(m, angle, glm::vec3(0, 0, 1)); // roule vers l'avant
            if (!left)
                m = glm::rotate(m, kPi, glm::vec3(0, 1, 0));
            hero(wheel, m, false);
        }
    }
}

void Fleet::place(const View& view)
{
    if (!ready_)
        return;
    for (const std::size_t i : hidden_) {
        if (!parked_[i].gone) // celle que Luca vient de prendre ne revient pas
            renderer_->hideParked(parked_[i].ref, false);
    }
    hidden_.clear();
    shapes_.clear();
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        const Vehicle& c = cars_[i];
        Shape s;
        s.type = c.type;
        s.body = c.transform();
        s.base = c.ground();
        s.color = c.color;
        s.spin = c.spin;
        s.driveSpin = c.driveSpin;
        s.steer = c.steer;
        s.own = &c;
        s.dents = &c.dents;
        s.lights = static_cast<int>(i) == mine_ && state_ == State::Drive;
        s.away = glm::length(c.position - view.position) - c.type->half().x;
        shapes_.push_back(s);
        const bool parked = static_cast<int>(i) != mine_ || state_ != State::Drive;
        if (life_)
            life_->block(c.position + c.forward() * c.type->middle().x, c.yaw, c.type->half().x * 2.0f, c.type->half().z * 2.0f, c.speed);
        if (i < static_cast<std::size_t>(kOwn)) {
            const VehicleType& t = *c.type;
            world_->moveMover(kFirstOwn + static_cast<int>(i),
                parked && state_ != State::Enter && state_ != State::Leave ? c.position + c.forward() * t.middle().x + glm::vec3(0, 0.15f + t.high.y * 0.5f, 0) : glm::vec3(0, -600.0f - 5.0f * static_cast<float>(i), 0),
                parked ? c.yaw - kPi * 0.5f : 0.0f, {t.half().x * 0.96f, t.high.y * 0.5f - 0.17f, t.half().z * 0.92f}, 0.0f);
        }
    }
    if (life_) {
        for (const CityLife::Traffic& car : life_->traffic()) {
            const int type = set_.pick(VehicleSet::mix(car.id), car.police);
            const VehicleType& t = set_.type(type);
            Shape s;
            s.type = &t;
            s.base = glm::rotate(glm::translate(glm::mat4(1.0f), car.place), car.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
            s.body = s.base;
            s.color = VehicleSet::paint(VehicleSet::mix(car.id + 5u), t);
            Roll& roll = rolls_[car.id];
            roll.age += car.seconds;
            s.appear = std::min(roll.age / kAppear, 1.0f);
            s.lights = true;
            roll.spin = std::fmod(roll.spin - car.speed * car.seconds / t.wheelRadius, 2.0f * kPi);
            roll.seen = frame_;
            s.spin = s.driveSpin = roll.spin;
            s.steer = car.steer;
            s.away = glm::length(car.place - view.position) - t.half().x;
            shapes_.push_back(s);
        }
        if (frame_ % 300 == 0) {
            for (auto it = rolls_.begin(); it != rolls_.end();)
                it = frame_ - it->second.seen > 300 ? rolls_.erase(it) : std::next(it);
        }
    }
    // Les garees proches : nous les dessinons nous-memes, avec les memes versions que les autres voitures.
    for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), 64); ++k) {
        const Parked& p = parked_[close_[k]];
        if (p.gone)
            continue;
        const VehicleType& t = set_.type(p.type);
        Shape s;
        s.away = glm::length(p.place - view.position) - t.half().x;
        if (s.away > kHand)
            continue;
        s.type = &t;
        s.base = glm::rotate(glm::translate(glm::mat4(1.0f), p.place), p.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
        s.body = s.base;
        s.color = p.color;
        s.parked = true;
        s.who = close_[k];
        shapes_.push_back(s);
    }
    for (const Wreck& w : wrecks_) {
        const glm::mat4 base = glm::translate(w.pose, -w.middle * (w.type >= 0 ? 1.0f : w.scale));
        if (w.type < 0) {
            const glm::mat4 m = glm::scale(base, glm::vec3(w.scale));
            renderer_->far(w.model, m, w.burnt ? glm::vec3(0.12f) : glm::vec3(1.0f), renderer_->sees(glm::vec3(w.pose[3]), 2.0f), true);
            continue;
        }
        const VehicleType& t = set_.type(w.type);
        Shape s;
        s.type = &t;
        s.base = s.body = base;
        s.color = w.color;
        s.dents = &w.dents;
        s.spin = s.driveSpin = w.spin;
        s.away = glm::length(glm::vec3(w.pose[3]) - view.position) - t.half().x;
        shapes_.push_back(s);
    }
    std::sort(shapes_.begin(), shapes_.end(), [](const Shape& a, const Shape& b) { return a.away < b.away; });
    int heroes = 0;
    for (const Shape& s : shapes_) {
        const glm::vec3 middle(s.base * glm::vec4(s.type->middle(), 1.0f));
        const bool seen = renderer_->sees(middle, glm::length(s.type->half()) + 1.0f);
        if (s.parked) {
            if (!seen)
                continue; // le decor s'en charge
            renderer_->hideParked(parked_[s.who].ref, true);
            hidden_.push_back(s.who);
        }
        const bool young = s.appear < 1.0f;
        const bool ours = seen && (s.away < kHand || young); // sinon le decor la dessine, avec le meme objet
        if (s.dents && ours) { // tole enfoncee, la ou elle a pris les chocs
            for (const Dent& d : *s.dents)
                renderer_->dent(glm::vec3(s.body * glm::vec4(d.at, 1.0f)), d.radius, glm::mat3(s.body) * d.push);
        }
        if (ours) {
            // Deux versions voisines se partagent les pixels dans la bande de fondu.
            const auto blend = [&](int nearLevel, float from, float to) {
                const float t = std::clamp((s.away - from) / (to - from), 0.0f, 1.0f);
                if (young) // vient d'apparaitre : une seule version, qui se fond dans l'image
                    drawShape(s, t < 0.5f ? nearLevel : nearLevel + 1, s.appear);
                else if (t <= 0.0f)
                    drawShape(s, nearLevel, 0.0f);
                else if (t >= 1.0f)
                    drawShape(s, nearLevel + 1, 0.0f);
                else {
                    drawShape(s, nearLevel, 1.0f - t);
                    drawShape(s, nearLevel + 1, -(1.0f - t));
                }
            };
            const bool room = heroes < kHeroes || (s.own && s.away < 6.0f);
            if (s.away < kHeroOut && room) {
                ++heroes;
                blend(0, kHeroIn, kHeroOut);
            } else if (s.away < kMiddleOut) {
                blend(1, kMiddleIn, kMiddleOut);
            } else {
                drawShape(s, 2, young ? s.appear : 0.0f);
            }
        }
        renderer_->far(s.type->far, s.base, s.color, seen && !ours, s.away < 60.0f, s.lights);
    }
}

void Fleet::sounds(Audio& audio, const View& view)
{
    heard_.clear();
    if (mine_ >= 0 && state_ == State::Drive) {
        const Vehicle& c = cars_[static_cast<std::size_t>(mine_)];
        Audio::Engine e;
        e.id = 1;
        e.place = c.position;
        e.rpm = c.rpm;
        e.redline = c.type->redline;
        e.load = c.load;
        e.skid = c.skid;
        e.speed = std::fabs(c.speed);
        e.cylinders = c.type->cylinders;
        e.truck = c.type->truck;
        e.race = c.type->race || c.type->power > 400.0f;
        e.mine = true;
        e.inside = cockpit_;
        heard_.push_back(e);
        audio.horn(horn_, c.position, c.type->truck);
    } else {
        audio.horn(false, view.position, false);
    }
    if (life_) {
        std::vector<std::pair<float, const CityLife::Traffic*>> near;
        for (const CityLife::Traffic& car : life_->traffic()) {
            const float away = glm::length(car.place - view.position);
            if (away < 45.0f)
                near.emplace_back(away, &car);
        }
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (std::size_t i = 0; i < std::min<std::size_t>(near.size(), 3); ++i) {
            const CityLife::Traffic& car = *near[i].second;
            const VehicleType& t = set_.type(set_.pick(VehicleSet::mix(car.id), car.police));
            Audio::Engine e;
            e.id = car.id + 16u;
            e.place = car.place;
            e.redline = t.redline;
            e.rpm = t.idle + (t.redline - t.idle) * (0.10f + 0.45f * std::fmod(std::fabs(car.speed) / 6.5f, 1.0f)) * std::min(std::fabs(car.speed) / 2.0f, 1.0f);
            e.load = car.speed > 1.0f ? 0.35f : 0.05f;
            e.speed = car.speed;
            e.cylinders = t.cylinders;
            e.truck = t.truck;
            e.race = t.race;
            heard_.push_back(e);
        }
    }
    // Les voitures percutees qui glissent encore : moteur au ralenti, pneus qui crient.
    {
        int voices = 0;
        for (const Wreck& w : wrecks_) {
            if (!w.wheels || w.type < 0 || voices >= 2 || glm::length(w.speed) < 1.5f || glm::length(glm::vec3(w.pose[3]) - view.position) > 45.0f)
                continue;
            const VehicleType& t = set_.type(w.type);
            Audio::Engine e;
            e.id = 4000u + static_cast<unsigned>(w.body);
            e.place = glm::vec3(w.pose[3]);
            e.redline = t.redline;
            e.rpm = w.driver == kDriven && w.health > 20.0f ? t.idle * 1.1f : 0.0f;
            e.load = 0.0f;
            e.skid = w.skid;
            e.speed = glm::length(w.speed);
            e.cylinders = t.cylinders;
            e.truck = t.truck;
            e.race = t.race;
            heard_.push_back(e);
            ++voices;
        }
    }
    audio.engines(heard_);
    audio.fire(flames_, flamesAt_);
    for (const auto& sound : sounds_)
        audio.play(sound.first, sound.second);
    sounds_.clear();
}

void Fleet::smoke(Particles& particles, float seconds)
{
    const auto random = [this] {
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<float>(seed_ >> 16) / 65536.0f;
    };
    puff_ += seconds;
    const bool beat = puff_ > 0.045f;
    if (mine_ >= 0 && state_ == State::Drive) {
        const Vehicle& c = cars_[static_cast<std::size_t>(mine_)];
        const VehicleType& t = *c.type;
        if (beat) {
            // Echappement : petit voile a l'arret, plus epais quand on accelere ; noir sur un camion.
            for (const glm::vec3& at : t.exhausts) {
                const float strength = 0.10f + 0.30f * c.load * (1.0f - std::min(std::fabs(c.speed) / 22.0f, 1.0f)) + (t.truck ? 0.25f * c.load : 0.0f);
                if (random() > 0.35f + strength)
                    continue;
                Particles::Puff p;
                p.place = c.world(at);
                p.speed = (t.truck ? glm::vec3(0, 1.6f, 0) : -c.forward() * 0.9f + glm::vec3(0, 0.15f, 0)) + c.forward() * c.speed * 0.35f;
                p.color = t.truck ? glm::vec3(0.20f, 0.19f, 0.18f) : glm::vec3(0.62f, 0.61f, 0.60f);
                p.size = 0.07f;
                p.grow = t.truck ? 0.9f : 0.45f;
                p.alpha = strength * 0.55f;
                p.life = 0.7f + 0.6f * random();
                p.turn = random() * 6.28f;
                particles.add(p);
            }
        }
        // Pneus : fumee blanche et traces noires.
        for (std::size_t i = 0; i < t.wheels.size(); ++i) {
            const VehicleType::Wheel& w = t.wheels[i];
            const bool driven = t.drive == 2 || (t.drive == 0) == w.front;
            const float slip = driven ? c.skid : !w.front ? c.skid * 0.9f : c.skid * 0.3f;
            const glm::vec3 ground = glm::vec3(c.ground() * glm::vec4(w.at.x, 0.0f, w.at.z, 1.0f));
            const int key = static_cast<int>(i);
            if (slip > 0.30f) {
                const auto last = trails_.find(key);
                if (last == trails_.end()) {
                    trails_[key] = ground;
                } else if (glm::length(last->second - ground) > 0.35f) {
                    particles.mark(last->second, ground, t.wheelWidth * 0.95f, std::min(slip, 0.85f));
                    trails_[key] = ground;
                }
                if (beat && slip > 0.42f && random() < slip) {
                    Particles::Puff p;
                    p.place = ground + glm::vec3(random() - 0.5f, 0.15f, random() - 0.5f) * 0.25f + glm::vec3(0, 0.12f, 0);
                    p.speed = c.forward() * c.speed * 0.22f + glm::vec3(random() - 0.5f, 0.5f, random() - 0.5f) * 0.9f;
                    p.color = glm::vec3(0.86f, 0.85f, 0.83f);
                    p.size = 0.32f;
                    p.grow = 1.5f;
                    p.alpha = 0.40f * slip;
                    p.life = 1.3f + 0.9f * random();
                    p.turn = random() * 6.28f;
                    particles.add(p);
                }
            } else {
                trails_.erase(key);
            }
        }
        if (crash_ > 5.0f) { // poussiere du choc
            for (int i = 0; i < 12; ++i) {
                Particles::Puff p;
                p.place = c.position + c.forward() * t.half().x + glm::vec3(random() - 0.5f, 0.5f + random() * 0.5f, random() - 0.5f);
                p.speed = glm::vec3(random() - 0.5f, random() * 0.8f, random() - 0.5f) * 3.0f;
                p.color = glm::vec3(0.55f, 0.52f, 0.48f);
                p.size = 0.25f;
                p.grow = 1.4f;
                p.alpha = 0.35f;
                p.life = 0.9f + random() * 0.5f;
                particles.add(p);
            }
        }
    }
    // Fumee noire des voitures abimees, flammes de celles qui brulent.
    const auto burn = [&](const glm::vec3& at, const glm::vec3& size, float health, bool flames, bool burnt) {
        if (!beat || glm::length(at - lucaPlace_) > 140.0f)
            return;
        if (health < 38.0f || burnt) {
            if (random() < (burnt ? 0.35f : 0.55f)) {
                Particles::Puff p;
                p.place = at + glm::vec3(random() - 0.5f, 0.5f, random() - 0.5f) * size;
                p.speed = {random() - 0.5f, 1.3f + random(), random() - 0.5f};
                p.color = glm::vec3(0.16f, 0.15f, 0.14f);
                p.size = 0.30f;
                p.grow = 1.1f;
                p.alpha = 0.45f;
                p.life = 2.0f + random();
                p.turn = random() * 6.28f;
                particles.add(p);
            }
        }
        for (int i = 0; flames && i < 3; ++i) {
            Particles::Puff p;
            p.place = at + glm::vec3((random() - 0.5f) * size.x, random() * 0.4f, (random() - 0.5f) * size.z);
            p.speed = {(random() - 0.5f) * 0.8f, 1.6f + random() * 1.4f, (random() - 0.5f) * 0.8f};
            p.color = glm::vec3(1.75f, 0.85f + random() * 0.35f, 0.28f);
            p.size = 0.22f + random() * 0.2f;
            p.grow = 0.35f;
            p.alpha = 0.8f;
            p.life = 0.45f + random() * 0.35f;
            p.turn = random() * 6.28f;
            particles.add(p);
        }
    };
    for (const Wreck& w : wrecks_) {
        if (w.type >= 0 || w.burning >= 0.0f || w.burnt)
            burn(glm::vec3(w.pose[3]), glm::vec3(w.half.x * 1.2f, 0.6f, w.half.z * 1.2f), w.type >= 0 ? w.health : 100.0f, w.burning >= 0.0f || (w.burnt && w.age < 9.0f), w.burnt && w.age < 25.0f);
    }
    for (const Vehicle& c : cars_)
        burn(c.position + c.forward() * c.type->half().x * 0.7f + glm::vec3(0, 0.9f, 0), glm::vec3(1.0f, 0.4f, 1.0f), c.health, c.burning >= 0.0f, false);
    for (const glm::vec3& at : sparks_) { // etincelles et poussiere du choc
        for (int i = 0; i < 7; ++i) {
            Particles::Puff p;
            p.place = at;
            p.speed = glm::vec3(random() - 0.5f, random() * 0.7f, random() - 0.5f) * 7.0f;
            p.color = i < 4 ? glm::vec3(1.8f, 1.2f, 0.5f) : glm::vec3(0.5f, 0.48f, 0.45f);
            p.size = i < 4 ? 0.05f : 0.25f;
            p.grow = i < 4 ? 0.0f : 1.0f;
            p.alpha = i < 4 ? 0.9f : 0.3f;
            p.life = i < 4 ? 0.25f + random() * 0.2f : 0.8f;
            particles.add(p);
        }
    }
    sparks_.clear();
    for (const Blast& b : blasts_) {
        for (int i = 0; i < 46; ++i) {
            const glm::vec3 dir(random() - 0.5f, random() * 0.9f, random() - 0.5f);
            Particles::Puff p;
            p.place = b.place + dir * 0.8f * b.power;
            p.speed = dir * (i < 22 ? 13.0f : 8.0f) * b.power;
            p.color = i < 22 ? glm::vec3(1.9f, 1.0f + random() * 0.4f, 0.35f) : glm::vec3(0.14f, 0.13f, 0.12f);
            p.size = (i < 22 ? 0.6f : 0.9f) * b.power;
            p.grow = (i < 22 ? 2.6f : 2.2f) * b.power;
            p.alpha = i < 22 ? 0.9f : 0.55f;
            p.life = i < 22 ? 0.5f + random() * 0.5f : 2.2f + random() * 1.8f;
            p.turn = random() * 6.28f;
            particles.add(p);
        }
    }
    if (beat && life_) { // le trafic tout proche, au ralenti
        for (const CityLife::Traffic& car : life_->traffic()) {
            const VehicleType& t = set_.type(set_.pick(VehicleSet::mix(car.id), car.police));
            if (t.exhausts.empty() || random() > 0.10f || glm::length(car.place - lucaPlace_) > 30.0f)
                continue;
            const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), car.place), car.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
            Particles::Puff p;
            p.place = glm::vec3(m * glm::vec4(t.exhausts.front(), 1.0f));
            p.speed = glm::vec3(0, t.truck ? 1.2f : 0.25f, 0);
            p.color = t.truck ? glm::vec3(0.25f) : glm::vec3(0.62f);
            p.size = 0.08f;
            p.grow = 0.5f;
            p.alpha = t.truck ? 0.22f : 0.12f;
            p.life = 0.9f;
            p.turn = random() * 6.28f;
            particles.add(p);
        }
    }
    if (beat)
        puff_ = 0.0f;
    crash_ = 0.0f;
}

}
