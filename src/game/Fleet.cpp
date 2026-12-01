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
constexpr float kHero = 18.0f;   // metres : en deca, la version complete
constexpr int kHeroes = 4;
constexpr float kMiddle = 48.0f;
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

void Fleet::shutdown()
{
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
    for (int x = cx - 1; x <= cx + 1; ++x) {
        for (int z = cz - 1; z <= cz + 1; ++z) {
            const auto found = cells_.find({x, z});
            if (found == cells_.end())
                continue;
            for (const std::size_t i : found->second) {
                const glm::vec3 to = parked_[i].place - place;
                if (!parked_[i].gone && to.x * to.x + to.z * to.z < 60.0f * 60.0f)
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
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        if (static_cast<int>(i) != mine_ || state_ != State::Drive)
            cars_[i].rest(*world_, seconds);
    }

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
    car.update(*world_, controls, seconds);
    if (car.crash > 4.0f) {
        crash_ = std::max(crash_, car.crash);
        sounds_.emplace_back(Audio::Sound::Crash, car.position);
    }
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

void Fleet::drawShape(const Shape& s, int level)
{
    const VehicleType& t = *s.type;
    const bool moved = s.own && std::any_of(s.own->doors.begin(), s.own->doors.end(), [](float d) { return d > 0.002f; });
    const std::string wheelName = level == 0 ? "roue" : "roue1";
    if (level == 0 && s.own && moved) {
        for (std::size_t i = 0; i < t.parts.size(); ++i) {
            const VehicleType::Part& p = t.parts[i];
            if (p.name == "complet" || p.name == "roue" || p.name == "roue1" || p.name == "corps1" || p.name == "volant")
                continue;
            const glm::mat4 m = s.body * t.partPlace(p, s.own->doors[i]);
            renderer_->hero(p.solid, m, s.color, false);
            renderer_->hero(p.glass, m, s.color, true);
        }
    } else if (level == 0) {
        const VehicleType::Part& whole = t.parts[static_cast<std::size_t>(t.part("complet"))];
        renderer_->hero(whole.solid, s.body, s.color, false);
        renderer_->hero(whole.glass, s.body, s.color, true);
    } else {
        renderer_->hero(t.parts[static_cast<std::size_t>(t.part("corps1"))].solid, s.body, s.color, false);
    }
    if (level == 0) {
        const int v = t.part("volant");
        if (v >= 0) {
            glm::mat4 m = glm::translate(s.body, t.steering);
            m = glm::rotate(m, 0.42f, glm::vec3(0, 0, 1));
            m = glm::rotate(m, s.steer * 3.4f, glm::vec3(1, 0, 0));
            renderer_->hero(t.parts[static_cast<std::size_t>(v)].solid, m, s.color, false);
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
            renderer_->hero(wheel, m, s.color, false);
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
    // Les garees toutes proches passent en version complete.
    for (std::size_t k = 0; k < std::min<std::size_t>(close_.size(), 30); ++k) {
        const Parked& p = parked_[close_[k]];
        if (p.gone)
            continue;
        const VehicleType& t = set_.type(p.type);
        Shape s;
        s.away = glm::length(p.place - view.position) - t.half().x;
        if (s.away > kMiddle * 0.7f)
            continue;
        s.type = &t;
        s.base = glm::rotate(glm::translate(glm::mat4(1.0f), p.place), p.yaw - kPi * 0.5f, glm::vec3(0, 1, 0));
        s.body = s.base;
        s.color = p.color;
        s.parked = true;
        s.who = close_[k];
        shapes_.push_back(s);
    }
    std::sort(shapes_.begin(), shapes_.end(), [](const Shape& a, const Shape& b) { return a.away < b.away; });
    int heroes = 0;
    for (const Shape& s : shapes_) {
        const glm::vec3 middle(s.base * glm::vec4(s.type->middle(), 1.0f));
        const bool seen = renderer_->sees(middle, glm::length(s.type->half()) + 1.0f);
        const bool hero = s.away < kHero && (heroes < kHeroes || (s.own && s.away < 6.0f));
        if (s.parked) {
            if (!seen)
                continue; // le decor s'en charge
            renderer_->hideParked(parked_[s.who].ref, true);
            hidden_.push_back(s.who);
        }
        if (hero && seen) {
            ++heroes;
            drawShape(s, 0);
        } else if (s.away < kMiddle && seen) {
            drawShape(s, 1);
        }
        renderer_->far(s.type->far, s.base, s.color, seen && s.away >= kMiddle, s.away < 60.0f);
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
    audio.engines(heard_);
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
