#include "milara_ai/profiler.h"

namespace mai {

const char* systemName(AiSystem s) {
    switch (s) {
        case AiSystem::Events: return "evenements";
        case AiSystem::Perception: return "perception";
        case AiSystem::Decision: return "decision";
        case AiSystem::Pathfinding: return "chemins";
        case AiSystem::PedMovement: return "pietons";
        case AiSystem::CarMovement: return "voitures";
        case AiSystem::Traffic: return "carrefours";
        case AiSystem::Population: return "population";
        case AiSystem::Police: return "police";
        case AiSystem::Combat: return "combat";
        case AiSystem::Total: return "total";
        default: return "?";
    }
}

} // namespace mai
