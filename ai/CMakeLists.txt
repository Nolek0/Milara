# Milara — module IA des PNJ (bibliothèque C++17 sans graphismes).
# Se compile seul sur Mac, Windows et Switch :
#   cmake -S ai -B ai/build && cmake --build ai/build && ctest --test-dir ai/build
# Sur Mac sans CMake : ai/build.sh test
cmake_minimum_required(VERSION 3.16)
project(MilaraAI CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB MAI_LIB_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(milara_ai STATIC ${MAI_LIB_SRC})
target_include_directories(milara_ai PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Même règles que la boucle de jeu : ni exceptions ni RTTI.
if(MSVC)
    target_compile_options(milara_ai PRIVATE /W4 /GR- /wd4100)
    target_compile_definitions(milara_ai PRIVATE _HAS_EXCEPTIONS=0)
else()
    target_compile_options(milara_ai PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter -fno-exceptions -fno-rtti)
endif()

# Le reste (outils, tests, démos) ne sert pas sur Switch.
option(MAI_BUILD_TOOLS "Outils et tests de l'IA" ON)
if(MAI_BUILD_TOOLS AND NOT NINTENDO_SWITCH)
    file(GLOB MAI_TOOLS_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/*.cpp)
    list(FILTER MAI_TOOLS_SRC EXCLUDE REGEX "(ai_demo|ai_graph|demo_step[0-9]+)\\.cpp$")
    add_library(milara_ai_tools STATIC ${MAI_TOOLS_SRC})
    target_include_directories(milara_ai_tools PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tools)
    target_link_libraries(milara_ai_tools PUBLIC milara_ai)

    file(GLOB MAI_TEST_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
    add_executable(ai_tests ${MAI_TEST_SRC})
    target_link_libraries(ai_tests PRIVATE milara_ai_tools)

    file(GLOB MAI_DEMO_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/demo_step*.cpp)
    add_executable(ai_demo tools/ai_demo.cpp ${MAI_DEMO_SRC})
    target_link_libraries(ai_demo PRIVATE milara_ai_tools)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ai_graph.cpp)
        add_executable(ai_graph tools/ai_graph.cpp)
        target_link_libraries(ai_graph PRIVATE milara_ai_tools)
    endif()

    # Un test ctest par TEST(nom) trouvé dans tests/*.cpp.
    enable_testing()
    get_filename_component(MAI_REPO ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/out)
    foreach(f ${MAI_TEST_SRC})
        file(STRINGS ${f} lines REGEX "^TEST\\(")
        foreach(l ${lines})
            string(REGEX REPLACE "^TEST\\(([A-Za-z0-9_]+)\\).*" "\\1" name "${l}")
            add_test(NAME ${name} COMMAND ai_tests ${name} --root ${MAI_REPO} --out ${CMAKE_CURRENT_BINARY_DIR}/out)
        endforeach()
    endforeach()
endif()
