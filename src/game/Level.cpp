#include "game/Level.h"

#include "core/Log.h"
#include "physics/PhysicsWorld.h"

#include <nlohmann/json.hpp>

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
            props_.push_back({item.at("file").get<std::string>(), vector(item, "position"), item.value("yaw", 0.0f)});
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
