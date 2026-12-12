cmake_minimum_required(VERSION 3.21)
project(Milara VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON) # libnx utilise des extensions GNU

# glad 0.1 et SDL 2.28 demandent une version de CMake que CMake 4 refuse sans ceci.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

include(FetchContent)

# --- Bibliotheques communes (versions figees) ---
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5 GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1 GIT_SHALLOW TRUE)
FetchContent_Declare(jolt
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.7.0 GIT_SHALLOW TRUE
    PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_jolt.cmake
    SOURCE_SUBDIR Build)
set(OVERRIDE_CXX_FLAGS OFF CACHE INTERNAL "")
set(ENABLE_ALL_WARNINGS OFF CACHE INTERNAL "")
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE INTERNAL "")
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE INTERNAL "")
set(CPP_EXCEPTIONS_ENABLED ON CACHE INTERNAL "")
set(CPP_RTTI_ENABLED ON CACHE INTERNAL "")
set(GENERATE_DEBUG_SYMBOLS OFF CACHE INTERNAL "")
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE INTERNAL "")
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE INTERNAL "")
set(ENABLE_OBJECT_STREAM OFF CACHE INTERNAL "")
set(ENABLE_INSTALL OFF CACHE INTERNAL "")
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE INTERNAL "")
foreach(option JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
    set(${option} OFF CACHE INTERNAL "")
endforeach()
FetchContent_MakeAvailable(json imgui glm jolt)
if(NINTENDO_SWITCH)
    target_compile_options(Jolt PUBLIC "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/platform/switch/jolt_compat.h\"")
endif()

# --- SDL2 et glad selon la cible : MilaraPlatform les regroupe ---
add_library(MilaraPlatform INTERFACE)
if(NINTENDO_SWITCH)
    include(FindPkgConfig)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    # Meme ordre de bibliotheques que les exemples OpenGL de switchbrew.
    target_link_libraries(MilaraPlatform INTERFACE
        PkgConfig::SDL2 glad EGL glapi drm_nouveau)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(GLAD_PROFILE "core" CACHE STRING "" FORCE)
    set(GLAD_API "gl=4.3" CACHE STRING "" FORCE)
    FetchContent_Declare(SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-2.28.5 GIT_SHALLOW TRUE)
    FetchContent_Declare(glad
        GIT_REPOSITORY https://github.com/Dav1dde/glad.git
        GIT_TAG v0.1.36 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL2 glad)
    target_link_libraries(MilaraPlatform INTERFACE SDL2::SDL2-static glad)
endif()

# --- Dear ImGui (texte a l'ecran et menu de debug) ---
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(imgui_lib PUBLIC
    IMGUI_USER_CONFIG="core/ImGuiConfig.h"
    IMGUI_IMPL_OPENGL_LOADER_CUSTOM)
target_link_libraries(imgui_lib PUBLIC MilaraPlatform)

# --- L'IA des passants, des voitures et de la police (dossier ai/) ---
set(MAI_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
add_subdirectory(ai)

# --- Le jeu ---
add_executable(milara
    src/main.cpp
    src/core/Log.cpp
    src/core/SelfTest.cpp
    src/core/Settings.cpp
    src/core/Benchmark.cpp
    src/core/FrameStats.cpp
    src/core/OptionsMenu.cpp
    src/core/DebugMenu.cpp
    src/game/Animator.cpp
    src/game/Calibration.cpp
    src/game/CityCollisions.cpp
    src/game/CityLife.cpp
    src/game/FollowCamera.cpp
    src/game/Gameplay.cpp
    src/game/Level.cpp
    src/game/Player.cpp
    src/game/Story.cpp
    src/game/Fleet.cpp
    src/game/VehicleSet.cpp
    src/game/Weather.cpp
    src/audio/Audio.cpp
    src/render/Particles.cpp
    src/game/StreetScene.cpp
    src/game/CityMap.cpp
    src/game/Hud.cpp
    src/game/Vehicle.cpp
    src/physics/PhysicsWorld.cpp
    src/physics/WorkerPool.cpp
    src/render/Character.cpp
    src/render/Graphics.cpp
    src/render/GpuTimer.cpp
    src/render/InstancedMesh.cpp
    src/render/Materials.cpp
    src/render/Model.cpp
    src/render/ModelStreamer.cpp
    src/render/PostProcess.cpp
    src/render/SceneRenderer.cpp
    src/render/Shader.cpp
    src/render/ShadowMap.cpp
    src/platform/Console.cpp
    src/platform/Crash.cpp
    src/platform/FramePacer.cpp
    src/platform/Paths.cpp
    src/platform/UpdateScreen.cpp
    src/platform/Window.cpp
    src/platform/Input.cpp)
target_include_directories(milara PRIVATE src)
target_link_libraries(milara PRIVATE milara_ai imgui_lib MilaraPlatform nlohmann_json::nlohmann_json glm::glm Jolt)
target_compile_definitions(milara PRIVATE
    SDL_MAIN_HANDLED
    JSON_HAS_FILESYSTEM=0
    JSON_HAS_EXPERIMENTAL_FILESYSTEM=0)

if(MSVC)
    target_compile_options(milara PRIVATE /W4 /utf-8)
    target_compile_definitions(milara PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(milara PRIVATE -Wall -Wextra)
endif()

if(NINTENDO_SWITCH)
    # Mise a jour par Internet (curl utilise le HTTPS de la console).
    pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl)
    target_sources(milara PRIVATE src/platform/Updater.cpp)
    target_link_libraries(milara PRIVATE PkgConfig::CURL z)
    nx_generate_nacp(OUTPUT milara.nacp NAME "Milara" AUTHOR "Yrn" VERSION "${PROJECT_VERSION}")
    # Le .nro reste petit : les donnees vont sur la carte SD avec tools/installer.py.
    option(MILARA_ROMFS "Mettre les donnees dans le .nro" OFF)
    if(MILARA_ROMFS)
        set(MILARA_ROMFS_ARGS ROMFS ${CMAKE_CURRENT_SOURCE_DIR}/assets)
    endif()
    nx_create_nro(milara NACP milara.nacp ICON ${CMAKE_CURRENT_SOURCE_DIR}/platform/switch/icon.jpg
        ${MILARA_ROMFS_ARGS})
    # main et main.npdm, a partir desquels tools/make_nsp.sh fabrique le NSP.
    nx_create_exefs(milara CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/platform/switch/milara.json
        OUTPUT milara.exefs)
else()
    add_custom_command(TARGET milara POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:milara>/assets)
endif()
