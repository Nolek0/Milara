# Jolt refuse les plateformes inconnues uniquement parce qu'il n'y definit pas
# JPH_BREAKPOINT. On lui donne l'instruction qu'il utilise deja sur ARM.
set(file Jolt/Core/Core.h)
file(READ ${file} text)
string(REPLACE "#error Unknown platform" "#define JPH_BREAKPOINT __builtin_trap()" patched "${text}")
if(NOT patched STREQUAL text)
    file(WRITE ${file} "${patched}")
elseif(NOT text MATCHES "#else[\r\n\t ]+#define JPH_BREAKPOINT __builtin_trap")
    message(FATAL_ERROR "Jolt a change : adaptation Switch a revoir")
endif()
