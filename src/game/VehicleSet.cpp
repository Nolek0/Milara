#include "game/VehicleSet.h"

#include "core/Log.h"
#include "platform/Paths.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

int VehicleType::part(const std::string& name) const
{
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].name == name)
            return static_cast<int>(i);
    }
    return -1;
}

glm::mat4 VehicleType::partPlace(const Part& p, float amount) const
{
    glm::mat4 m(1.0f);
    if (!p.hinged || amount <= 0.0f)
        return m;
    if (p.axis == 0) { // d'abord vers l'exterieur, puis le long de la caisse
        const float out = std::min(amount * 4.0f, 1.0f);
        const float along = std::max((amount - 0.15f) / 0.85f, 0.0f);
        return glm::translate(m, {p.slide.x * along, 0.0f, p.slide.y * out});
    }
    m = glm::translate(m, p.at);
    // Le travers du dessin (vers la gauche) est -z ici.
    m = p.axis == 1 ? glm::rotate(m, p.angle * amount, glm::vec3(0, 1, 0)) : glm::rotate(m, -p.angle * amount, glm::vec3(0, 0, 1));
    return glm::translate(m, -p.at);
}

bool VehicleSet::load(const std::vector<std::string>& objects, unsigned instances)
{
    std::ifstream file(paths::asset("models/vehicules/vehicules.json"));
    if (!file) {
        log::error("Vehicules absents : tools/vehicules.py");
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(file);
        const auto vec = [](const nlohmann::json& v) { return glm::vec3(v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>()); };
        for (const nlohmann::json& item : root.at("vehicles")) {
            auto type = std::make_unique<VehicleType>();
            type->id = item.at("id").get<std::string>();
            type->title = item.at("title").get<std::string>();
            type->seat = vec(item.at("seat"));
            type->steering = vec(item.at("volant"));
            type->low = vec(item.at("low"));
            type->high = vec(item.at("high"));
            for (const nlohmann::json& w : item.at("wheels"))
                type->wheels.push_back({vec(w.at("at")), w.at("front").get<bool>(), w.at("dual").get<bool>()});
            for (const nlohmann::json& e : item.at("exhaust"))
                type->exhausts.push_back(vec(e));
            type->wheelRadius = item.at("wheel_r").get<float>();
            type->wheelWidth = item.at("wheel_w").get<float>();
            type->mass = item.at("mass").get<float>();
            type->power = item.at("power").get<float>();
            type->top = item.at("top").get<float>();
            type->grip = item.at("grip").get<float>();
            const std::string drive = item.at("drive").get<std::string>();
            type->drive = drive == "av" ? 0 : drive == "ar" ? 1 : 2;
            type->cylinders = item.at("cyl").get<int>();
            type->idle = item.at("idle").get<float>();
            type->redline = item.at("redline").get<float>();
            type->rare = item.at("rare").get<float>();
            type->race = item.at("race").get<bool>();
            type->truck = item.at("truck").get<bool>();
            type->open = item.at("open").get<bool>();
            if (item.at("color").is_array()) {
                type->ownColor = true;
                type->color = vec(item.at("color"));
            }
            std::ifstream data(paths::asset("models/vehicules/" + type->id + ".veh"), std::ios::binary);
            char magic[4] = {};
            std::uint32_t head[2] = {};
            if (!data.read(magic, 4) || !data.read(reinterpret_cast<char*>(head), sizeof(head)) || std::memcmp(magic, "MILV", 4) != 0 || head[0] != 1 || head[1] > 64u) {
                log::error("Vehicule illisible : %s", type->id.c_str());
                continue;
            }
            bool good = true;
            const nlohmann::json& doors = item.at("doors");
            for (std::uint32_t i = 0; i < head[1] && good; ++i) {
                std::uint32_t length = 0;
                data.read(reinterpret_cast<char*>(&length), 4);
                if (!data || length > 64u) {
                    good = false;
                    break;
                }
                VehicleType::Part part;
                part.name.resize(length);
                data.read(part.name.data(), static_cast<std::streamsize>(length));
                std::uint32_t sizes[2] = {};
                data.read(reinterpret_cast<char*>(sizes), sizeof(sizes));
                for (int k = 0; k < 2 && data && good; ++k) {
                    if (sizes[k] == 0)
                        continue;
                    ModelData model;
                    good = model.read(data);
                    if (!good)
                        break;
                    StaticModel& target = k == 0 ? part.solid : part.glass;
                    target.init(model);
                    target.share(instances);
                }
                if (doors.contains(part.name)) {
                    const nlohmann::json& d = doors.at(part.name);
                    part.hinged = true;
                    part.at = vec(d.at("at"));
                    if (d.contains("slide")) {
                        part.axis = 0;
                        part.slide = {d.at("slide").at(0).get<float>(), d.at("slide").at(1).get<float>()};
                    } else {
                        part.axis = d.at("axis").get<std::string>() == "z" ? 1 : 2;
                        part.angle = d.at("angle").get<float>();
                    }
                }
                type->parts.push_back(part);
            }
            if (!good) {
                log::error("Vehicule abime : %s", type->id.c_str());
                continue;
            }
            const auto found = std::find(objects.begin(), objects.end(), "ville/objet_v_" + type->id + ".mdl");
            type->far = found == objects.end() ? -1 : static_cast<int>(found - objects.begin());
            types_.push_back(std::move(type));
        }
    } catch (const nlohmann::json::exception& e) {
        log::error("Fiches des vehicules illisibles : %s", e.what());
        return false;
    }
    objects_.assign(objects.size(), -1);
    for (int i = 0; i < count(); ++i) {
        if (type(i).far >= 0)
            objects_[static_cast<std::size_t>(type(i).far)] = i;
    }
    log::info("Vehicules : %d", count());
    return count() > 0;
}

void VehicleSet::shutdown()
{
    for (const auto& type : types_) {
        for (VehicleType::Part& part : type->parts) {
            part.solid.shutdown();
            part.glass.shutdown();
        }
    }
    types_.clear();
}

int VehicleSet::find(const std::string& id) const
{
    const std::string name = id.rfind("v_", 0) == 0 ? id.substr(2) : id;
    for (int i = 0; i < count(); ++i) {
        if (type(i).id == name)
            return i;
    }
    return -1;
}

int VehicleSet::fromObject(int object) const
{
    return object < 0 || object >= static_cast<int>(objects_.size()) ? -1 : objects_[static_cast<std::size_t>(object)];
}

int VehicleSet::pick(unsigned seed, bool police) const
{
    if (police)
        return std::max(find("polizia"), 0);
    float total = 0.0f;
    for (const auto& type : types_)
        total += type->rare;
    float want = static_cast<float>(seed % 10007u) / 10007.0f * total;
    for (int i = 0; i < count(); ++i) {
        want -= type(i).rare;
        if (want <= 0.0f)
            return i;
    }
    return 0;
}

unsigned VehicleSet::mix(unsigned x)
{
    x ^= x >> 16;
    x *= 0x45d9f3bu;
    x ^= x >> 13;
    return x;
}

glm::vec3 VehicleSet::paint(unsigned seed, const VehicleType& type)
{
    if (type.ownColor)
        return type.color;
    static const glm::vec3 usual[] = {{0.82f, 0.82f, 0.81f}, {0.62f, 0.63f, 0.65f}, {0.10f, 0.10f, 0.11f}, {0.26f, 0.27f, 0.29f}, {0.52f, 0.07f, 0.06f}, {0.08f, 0.15f, 0.36f},
        {0.36f, 0.46f, 0.56f}, {0.10f, 0.25f, 0.18f}, {0.60f, 0.54f, 0.44f}, {0.30f, 0.16f, 0.10f}, {0.80f, 0.74f, 0.60f}, {0.16f, 0.34f, 0.40f}};
    static const glm::vec3 bright[] = {{0.80f, 0.06f, 0.05f}, {0.92f, 0.66f, 0.05f}, {0.05f, 0.28f, 0.72f}, {0.90f, 0.36f, 0.04f}, {0.90f, 0.90f, 0.90f}, {0.06f, 0.06f, 0.07f}, {0.20f, 0.62f, 0.16f}};
    return type.race || type.grip > 10.5f ? bright[seed % 7u] : usual[seed % 12u];
}

}
