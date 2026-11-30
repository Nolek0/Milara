#pragma once

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <string>

namespace milara {

// Shaders communs au PC et a la Switch, lus dans assets/shaders.
class Shader {
public:
    bool load(const std::string& vertexFile, const std::string& fragmentFile, const std::string& defines = std::string());
    void destroy();
    void use() const { glUseProgram(program_); }
    void set(const char* name, const glm::mat4& value) const;
    void set(const char* name, const glm::vec3& value) const;
    void set(const char* name, const glm::vec2& value) const;
    void set(const char* name, float value) const;
    void set(const char* name, int value) const;

private:
    GLuint program_ = 0;
};

}
