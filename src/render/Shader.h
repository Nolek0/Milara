#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>
#include <utility>

namespace milara {

// Shaders communs au PC et a la Switch, lus dans assets/shaders.
class Shader {
public:
    bool load(const std::string& vertexFile, const std::string& fragmentFile, const std::string& defines = std::string());
    void destroy();
    void use() const { glUseProgram(program_); }
    bool ready() const { return program_ != 0; }
    void set(const char* name, const glm::mat4& value) const;
    void set(const char* name, const glm::vec3& value) const;
    void set(const char* name, const glm::vec4& value) const;
    void set(const char* name, const glm::vec2& value) const;
    void set(const char* name, float value) const;
    void set(const char* name, int value) const;
    void set(const char* name, const glm::vec4* values, int count) const; // tableau

private:
    GLuint program_ = 0;
    int place(const char* name) const;
    mutable std::vector<std::pair<std::string, int>> places_; // chercher un nom a chaque appel coute cher sur Switch
};

}
