#include "game/Level.h"

#include "core/Log.h"
#include "game/CityCollisions.h"
#include "physics/PhysicsWorld.h"
#include "platform/Paths.h"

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

bool Level::load(const std::string& path, PhysicsWorld& world, CityCollisions* collisions)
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
            props_.push_back({item.at("file").get<std::string>(),
                item.contains("position") ? vector(item, "position") : glm::vec3(0.0f), item.value("yaw", 0.0f),
                item.value("range", 0.0f), item.value("ground", std::string()),
                item.contains("low") ? vector(item, "low") : glm::vec3(0.0f),
                item.contains("high") ? vector(item, "high") : glm::vec3(0.0f)});
        if (collisions) {
            for (const nlohmann::json& item : root.value("collisions", nlohmann::json::array()))
                collisions->add(paths::asset("models/" + item.at("file").get<std::string>()),
                    {item.at("center").at(0).get<float>(), item.at("center").at(1).get<float>()});
        }
        for (const nlohmann::json& item : root.value("prop_models", nlohmann::json::array()))
            propModels_.push_back(item.get<std::string>());
        for (const nlohmann::json& item : root.value("prop_ranges", nlohmann::json::array()))
            propRanges_.push_back(item.get<float>());
        for (const nlohmann::json& item : root.value("prop_near", nlohmann::json::array()))
            propNear_.push_back(item.get<std::string>());
        propFile_ = root.value("props", std::string());
        mapFile_ = root.value("map", std::string());
        for (const nlohmann::json& item : root.value("places", nlohmann::json::array()))
            places_.push_back({item.at("name").get<std::string>(), item.at("title").get<std::string>(), item.at("x").get<float>(), item.at("z").get<float>()});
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
