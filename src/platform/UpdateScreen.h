#pragma once

namespace milara {

class Console;
class DebugMenu;
class Input;
class Window;

enum class UpdateOutcome { Play, Restart, Quit };

// Au lancement du .nro : cherche une mise a jour sur Internet, l'installe,
// puis demande a relancer la nouvelle version (Restart). Hors ligne, rend
// Play tout de suite. Sans effet sur PC et dans un NSP.
UpdateOutcome runUpdateScreen(Window& window, Input& input, DebugMenu& menu, Console& console);

}
