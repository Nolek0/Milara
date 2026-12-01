#pragma once

#include <glad/glad.h>

#include <string>

namespace milara {

class Shader;

// Les photos de matieres (tools/make_materials.py), en deux tableaux de textures.
class Materials {
public:
    bool init(const std::string& path); // faux : le jeu garde ses couleurs unies
    void shutdown();
    void bind(const Shader& shader) const;

private:
    GLuint noise_ = 0; // bruit doux, pret a lire
    GLuint albedo_ = 0; // couleur et poli
    GLuint relief_ = 0;
    bool ready_ = false;
};

}
