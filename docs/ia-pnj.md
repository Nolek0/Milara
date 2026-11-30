# Milara — IA des PNJ

Branche `mac/ia-pnj`, faite sur le MacBook. Consigne : `docs/reprise-mac.md`.

## Où on en est

| Étape | État |
| --- | --- |
| 1. Socle | fait |
| 2. Graphe | à faire |
| 3. Déplacement | à faire |
| 4. Perception | à faire |
| 5. Décision | à faire |
| 6. Vie en ville | à faire |
| 7. Réactions | à faire |
| 8. Police et clans | à faire |
| 9. Conduite avancée | à faire |
| 10. Outils | à faire |

Les images vues du dessus de chaque étape sont dans `ai/images/`.

## Compiler et tester

- **Tour / Windows** : `cmake -S ai -B ai/build`, puis `cmake --build ai/build --config Release`, puis `ctest --test-dir ai/build -C Release`.
- **Mac** (pas de CMake installé) : `ai/build.sh test`.
- **Images** : `ai/build-mac/ai_demo <n° d'étape> --root . --out ai/out` (ou `ai/build/ai_demo` sur la tour).

Le module n'a **aucune dépendance** : ni GLM, ni nlohmann/json, ni SDL. Il a ses petites maths (`Vec2`, `Vec3`) et un petit lecteur JSON qui ne sert qu'au chargement. Il se compile sans exceptions ni RTTI, comme le jeu sur Switch.

## Fichiers

| Dossier | Contenu |
| --- | --- |
| `ai/include/milara_ai/` | Ce que le jeu inclut |
| `ai/src/` | Le code de l'IA (compilé dans la bibliothèque `milara_ai`) |
| `ai/tools/` | Outils hors jeu : faux monde pour les tests, dessin des images, construction du graphe |
| `ai/tests/` | Tests automatiques (`ai_tests`, un test ctest par `TEST(...)`) |
| `assets/ai/` | Réglages en JSON et graphe de la ville |

## Brancher l'IA dans le jeu

Le jeu implémente `mai::WorldView` (`ai/include/milara_ai/world_view.h`) :

| Fonction | Ce que le jeu renvoie |
| --- | --- |
| `raycast(de, vers)` | Ligne de vue bloquée ou non (Jolt), et à quelle distance |
| `groundHeight(x, z)` | Hauteur du sol |
| `lightLevel(p)` | Lumière 0..1 (soleil + lampadaires) |
| `player()` | Position, vitesse, arme, visée, voiture, tenue de Luca |
| `visibleToCamera(p, rayon)` | Le point est-il à l'écran ? (pour faire apparaître et disparaître les PNJ sans être vu) |
| `weather()` | Météo actuelle |
| `drainEvents(...)` | Événements de l'image : tirs, bousculades, coups, chocs de voiture... |

`mai::EventQueue<N>` est une file prête à l'emploi pour ces événements.

Repère : celui du jeu (X = x de la carte, Z = -y, Y = hauteur). Une journée dure 48 minutes réelles (`mai::WorldClock`).

## Réglages

(à venir, dans `assets/ai/`)

## Limites connues

- Pas de CMake sur le Mac : `ai/CMakeLists.txt` n'a pas encore été essayé. À lancer une fois sur la tour.
- Le faux monde du Mac (`DemoWorld`) ignore le relief et les ponts pour les rayons : seul le vrai jeu les aura.

## Demandes à la tour

1. Ajouter `add_subdirectory(ai)` dans le `CMakeLists.txt` de la racine (avec `MAI_BUILD_TOOLS OFF` pour la Switch) et relier `milara_ai` à `milara`, quand on branchera l'IA.
