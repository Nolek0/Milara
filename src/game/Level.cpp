#include "game/Level.h"

#include "core/Log.h"
#include "physics/PhysicsWorld.h"
#include "platform/Paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace milara {

namespace {

glm::vec3 vector(const nlohmann::json& item, const char* name)
{
    const nlohmann::json& v = item.at(name);
    return {v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>()};
}

Material material(const std::string& name)
{
    if (name == "road")
        return Material::Road;
    if (name == "windows")
        return Material::Windows;
    if (name == "paving")
        return Material::Paving;
    if (name == "light")
        return Material::Light;
    if (name == "hidden")
        return Material::Hidden;
    return Material::Plain;
}

Solidity solidity(const std::string& name)
{
    if (name == "none")
        return Solidity::None;
    if (name == "thin")
        return Solidity::Thin;
    return Solidity::Solid;
}

}

namespace {

// Triangles de collision fabriques par tools/make_centro.py : pleins, puis fins.
bool loadCollision(const std::string& path, PhysicsWorld& world)
{
    std::ifstream stream(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t head[2] = {}; // version, nombre de groupes
    if (!stream.read(magic, 4) || !stream.read(reinterpret_cast<char*>(head), sizeof(head))
        || std::memcmp(magic, "MILC", 4) != 0 || head[0] != 1 || head[1] > 8) {
        log::error("Collisions illisibles : %s", path.c_str());
        return false;
    }
    for (std::uint32_t i = 0; i < head[1]; ++i) {
        std::uint32_t count[2] = {}; // sommets, index
        if (!stream.read(reinterpret_cast<char*>(count), sizeof(count)) || count[0] > 4000000u || count[1] > 12000000u)
            return false;
        std::vector<glm::vec3> points(count[0]);
        std::vector<std::uint32_t> indices(count[1]);
        stream.read(reinterpret_cast<char*>(points.data()), static_cast<std::streamsize>(points.size() * sizeof(glm::vec3)));
        stream.read(reinterpret_cast<char*>(indices.data()), static_cast<std::streamsize>(indices.size() * sizeof(std::uint32_t)));
        const bool good = stream && std::all_of(indices.begin(), indices.end(), [&](std::uint32_t k) { return k < count[0]; });
        if (!good || !world.addMesh(points, indices, i == 1 ? Solidity::Thin : Solidity::Solid)) {
            log::error("Collisions abimees : %s", path.c_str());
            return false;
        }
    }
    world.addStatic({0, -0.5f, 0}, {2000, 0.5f, 2000}, {0, 0, 0}, Material::Hidden);
    return true;
}

}

bool Level::load(const std::string& path, PhysicsWorld& world)
{
    std::ifstream stream(path);
    if (!stream) {
        log::error("Decor introuvable : %s", path.c_str());
        return false;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(stream);
        spawn_ = vector(root, "spawn");
        spawnYaw_ = root.value("spawn_yaw", 0.0f);
        for (const nlohmann::json& item : root.at("boxes")) {
            world.addStatic(vector(item, "center"), vector(item, "size") * 0.5f, vector(item, "color"),
                material(item.value("material", "plain")), solidity(item.value("solid", "solid")));
            ++boxCount_;
        }
        for (const nlohmann::json& item : root.value("models", nlohmann::json::array()))
            props_.push_back({item.at("file").get<std::string>(), vector(item, "position"), item.value("yaw", 0.0f),
                item.value("range", 0.0f)});
        ground_ = root.value("ground", std::string());
        const std::string collision = root.value("collision", std::string());
        if (!collision.empty() && !loadCollision(paths::asset(collision), world))
            return false;
        for (const nlohmann::json& item : root.at("crates"))
            crates_.push_back({vector(item, "center"), vector(item, "size") * 0.5f, vector(item, "color")});
        for (const nlohmann::json& point : root.value("path", nlohmann::json::array()))
            path_.emplace_back(point.at(0).get<float>(), point.at(1).get<float>(), point.at(2).get<float>());
    } catch (const nlohmann::json::exception& e) {
        log::error("Decor illisible (%s) : %s", path.c_str(), e.what());
        return false;
    }
    resetCrates(world);
    log::info("Decor : %d boites, %d caisses", boxCount_, crateCount());
    return true;
}

void Level::resetCrates(PhysicsWorld& world) const
{
    world.removeBoxes();
    for (const Crate& crate : crates_)
        world.addBox(crate.center, crate.halfSize, crate.color);
}

}
