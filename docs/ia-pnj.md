# Milara — IA des PNJ

Branche `mac/ia-pnj`, faite sur le MacBook. Consigne : `docs/reprise-mac.md`.

## Où on en est

| Étape | État |
| --- | --- |
| 1. Socle | fait |
| 2. Graphe | fait |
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

## Le graphe de la ville (étape 2)

`ai_graph` lit `data/ville.json` et `assets/ai/graphe_regles.json`, puis écrit `assets/ai/graphe.bin` (2,3 Mo, chargé en une fois). **À relancer à chaque changement de `ville.json`** : le test `graphe_fichier_a_jour` échoue sinon.

Ce qu'il reconstitue à partir des lignes brutes :

- les croisements : sommets partagés, bouts de rue posés sur une autre rue (T), rues qui se croisent au même niveau (un pont ne se raccorde pas à la rue qu'il enjambe) ;
- les bretelles, accrochées à l'autoroute de même hauteur d'un côté et à une rue principale de l'autre ;
- les culs-de-sac à moins de 9 m d'une rue droit devant sont raccordés ;
- les tronçons sont coupés tous les 60 m au plus, rangés par secteurs de 100 m ;
- voies par sens, vitesse, priorité (autoroute > bretelle > secondaire > tertiaire > résidentielle > ruelle), trottoirs ;
- 590 carrefours à feux (deux groupes de feux, décalage pour l'onde verte), 5 740 passages piétons ;
- 14 069 lieux : maisons, magasins, cafés, restaurants, bars, bureaux, entrepôts, églises, clubs, hôtels, écoles, marchés, garages, parcs, bancs, places, arrêts de bus, taxis, places de parking, belvédères, quais ;
- 4 zones : Centro, I Canali, Porto Varrone, Le Colline (centres réglables dans le JSON).

Contrôle de connexité : 99,4 % du réseau routier et 96,7 % des trottoirs forment un seul bloc. Les petits morceaux coupés du reste (81 tronçons routiers, surtout des ruelles fermées et des bouts de rue au bord des autoroutes) sont **marqués « isolé »** : aucun trafic n'y apparaît, et le test `graphe_aucun_isole_cache` vérifie qu'aucun n'est oublié. Ils sont entourés en rose sur `ai/images/etape-2-ville.jpg`.

## Réglages

Tout est dans `assets/ai/` :

| Fichier | Ce qu'on y règle |
| --- | --- |
| `graphe_regles.json` | Zones, voies et vitesses par type de rue, feux, proportion de lieux par zone |

## Limites connues

- Pas de CMake sur le Mac : `ai/CMakeLists.txt` n'a pas encore été essayé. À lancer une fois sur la tour.
- Le faux monde du Mac (`DemoWorld`) ignore le relief et les ponts pour les rayons : seul le vrai jeu les aura.

## Demandes à la tour

1. Ajouter `add_subdirectory(ai)` dans le `CMakeLists.txt` de la racine (avec `MAI_BUILD_TOOLS OFF` pour la Switch) et relier `milara_ai` à `milara`, quand on branchera l'IA.
