#pragma once

#include "physics/PhysicsWorld.h"

#include <glad/glad.h>

#include <vector>

namespace milara {

// Une forme dessinee autant de fois que voulu en un seul appel.
class InstancedMesh {
public:
    // Triangles : position (3) puis normale (3) par sommet.
    void init(const std::vector<float>& vertices);
    void shutdown();
    void draw(const std::vector<BoxInstance>& instances);
    void load(const std::vector<BoxInstance>& instances); // puis drawOne() pour chacune
    void drawOne(int index) const;

    static std::vector<float> cube(); // de -1 a 1
    static std::vector<float> capsule(float radius, float height); // pieds en y = 0

private:
    GLuint vertexArray_ = 0;
    GLuint vertices_ = 0;
    GLuint instances_ = 0;
    GLsizei count_ = 0;
};

}
