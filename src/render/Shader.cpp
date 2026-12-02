#include "render/Shader.h"

#include "core/Log.h"
#include "platform/Paths.h"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <sstream>

namespace milara {

namespace {

GLuint compile(GLenum type, const std::string& file, const std::string& defines)
{
    std::ifstream stream(paths::asset("shaders/" + file));
    if (!stream) {
        log::error("Shader introuvable : %s", file.c_str());
        return 0;
    }
    std::stringstream text;
    text << "#version 430 core\n" << defines << stream.rdbuf();
    const std::string source = text.str();
    const char* pointer = source.c_str();

    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &pointer, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char message[1024] = {};
        glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
        log::error("Shader %s : %s", file.c_str(), message);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

}

bool Shader::load(const std::string& vertexFile, const std::string& fragmentFile, const std::string& defines)
{
    const GLuint vertex = compile(GL_VERTEX_SHADER, vertexFile, defines);
    const GLuint fragment = compile(GL_FRAGMENT_SHADER, fragmentFile, defines);
    GLint ok = 0;
    if (vertex && fragment) {
        program_ = glCreateProgram();
        glAttachShader(program_, vertex);
        glAttachShader(program_, fragment);
        glLinkProgram(program_);
        glGetProgramiv(program_, GL_LINK_STATUS, &ok);
        if (!ok) {
            char message[1024] = {};
            glGetProgramInfoLog(program_, sizeof(message), nullptr, message);
            log::error("Assemblage %s : %s", fragmentFile.c_str(), message);
            destroy();
        }
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return ok != 0;
}

void Shader::destroy()
{
    glDeleteProgram(program_);
    program_ = 0;
    places_.clear();
}

int Shader::place(const char* name) const
{
    for (const auto& item : places_) {
        if (item.first == name)
            return item.second;
    }
    places_.emplace_back(name, glGetUniformLocation(program_, name));
    return places_.back().second;
}

void Shader::set(const char* name, const glm::mat4& value) const
{
    glUniformMatrix4fv(place(name), 1, GL_FALSE, glm::value_ptr(value));
}

void Shader::set(const char* name, const glm::vec3& value) const
{
    glUniform3fv(place(name), 1, glm::value_ptr(value));
}

void Shader::set(const char* name, const glm::vec4& value) const
{
    glUniform4fv(place(name), 1, glm::value_ptr(value));
}

void Shader::set(const char* name, const glm::vec4* values, int count) const
{
    glUniform4fv(place(name), count, glm::value_ptr(values[0]));
}

void Shader::set(const char* name, const glm::vec2& value) const
{
    glUniform2fv(place(name), 1, glm::value_ptr(value));
}

void Shader::set(const char* name, float value) const
{
    glUniform1f(place(name), value);
}

void Shader::set(const char* name, int value) const
{
    glUniform1i(place(name), value);
}

}
