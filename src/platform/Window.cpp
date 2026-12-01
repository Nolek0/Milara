#include "platform/Window.h"

#include "core/Log.h"
#include "core/Settings.h"

#include <glad/glad.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include <algorithm>

namespace milara {

namespace {

std::string glText(GLenum name)
{
    const GLubyte* text = glGetString(name);
    return text ? reinterpret_cast<const char*>(text) : "?";
}

}

bool Window::init(const Settings& settings)
{
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);

    // Sur Switch, SDL passe seul de 1280x720 (portable) a 1920x1080 (dock)
    // quand la fenetre est redimensionnable.
    int width = settings.windowWidth;
    int height = settings.windowHeight;
#ifdef __SWITCH__
    const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    width = docked ? 1920 : 1280;
    height = docked ? 1080 : 720;
#endif
    window_ = SDL_CreateWindow("Milara", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!window_) {
        log::error("Fenetre impossible : %s", SDL_GetError());
        return false;
    }
    context_ = SDL_GL_CreateContext(window_);
    if (!context_) {
        log::error("OpenGL 4.3 impossible : %s", SDL_GetError());
        return false;
    }
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress))) {
        log::error("Chargement des fonctions OpenGL impossible");
        return false;
    }
    glVersion_ = glText(GL_VERSION);
    glRenderer_ = glText(GL_RENDERER);

    GLint major = 0;
    GLint minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    log::info("OpenGL %s (%s)", glVersion_.c_str(), glRenderer_.c_str());
    if (major < 4 || (major == 4 && minor < 3)) {
        log::error("OpenGL 4.3 demande, %d.%d obtenu", major, minor);
        return false;
    }

    updateSize();
    setTargetFps(settings.targetFps);
    return true;
}

void Window::setTargetFps(int fps)
{
    loose_ = false;
    smooth_ = 33.0f;
    // Ecran a 60 Hz : 2 = une image sur deux, soit 30 FPS.
    if (SDL_GL_SetSwapInterval(fps >= 60 ? 1 : 2) != 0)
        log::error("Synchronisation ecran refusee : %s", SDL_GetError());
}

void Window::steady(float totalMs, float workMs)
{
    smooth_ += (std::min(totalMs, 100.0f) - smooth_) * 0.06f;
    work_ += (std::min(workMs, 100.0f) - work_) * 0.06f;
    if (!loose_ && smooth_ > 36.5f) { // trop lent pour une image sur deux : on attend un seul balayage
        loose_ = SDL_GL_SetSwapInterval(1) == 0;
        calm_ = 0;
    } else if (loose_) {
        calm_ = smooth_ < 34.5f && work_ < 24.0f ? calm_ + 1 : 0;
        if (calm_ > 240) { // 8 secondes tranquilles
            SDL_GL_SetSwapInterval(2);
            loose_ = false;
        }
    }
}

void Window::updateSize()
{
    SDL_GL_GetDrawableSize(window_, &width_, &height_);
}

void Window::acquire()
{
    // Mesa reserve l'image de l'ecran au premier dessin, et attend l'ecran a
    // ce moment-la. On le provoque ici pour ne pas compter l'attente.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glFlush();
}

void Window::present()
{
    SDL_GL_SwapWindow(window_);
}

void Window::shutdown()
{
    if (context_)
        SDL_GL_DeleteContext(context_);
    if (window_)
        SDL_DestroyWindow(window_);
    context_ = nullptr;
    window_ = nullptr;
}

}
