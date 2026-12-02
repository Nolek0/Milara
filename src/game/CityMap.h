#pragma once

#include "game/Level.h"

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

struct ImDrawList;

namespace milara {

class Input;
class Window;

// La carte de la ville, en plein ecran (bouton -) : image faite par tools/carte.py.
class CityMap {
public:
    bool load(const std::string& path, const std::vector<Level::Place>& places);
    void shutdown();
    bool ready() const { return texture_ != 0; }

    void open(const glm::vec3& luca); // centre la carte sur Luca
    void update(const Input& input, float seconds, const glm::vec3& luca);
    void draw(const Window& window, const glm::vec3& luca, float yaw) const;

    // Minicarte ronde : l'image de la ville tournee avec la camera (devant = en haut).
    void radar(ImDrawList* list, glm::vec2 middle, float radius, glm::vec2 luca, float cameraYaw, float pixelsPerMetre) const;

    bool hasWaypoint() const { return waypoint_; }
    glm::vec2 waypoint() const { return mark_; }

private:
    GLuint texture_ = 0;
    int width_ = 0, height_ = 0;
    glm::vec2 corner_{0.0f}; // coin haut gauche (x, z)
    float step_ = 4.0f;      // metres par pixel de l'image
    std::vector<Level::Place> places_;
    glm::vec2 center_{0.0f};
    float zoom_ = 2.0f; // metres par point d'ecran (720p)
    bool waypoint_ = false;
    glm::vec2 mark_{0.0f};
};

}
