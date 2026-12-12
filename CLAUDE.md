# Milara — Instructions pour Claude Code

Tu développes **Milara**, un jeu en monde ouvert 3D en vue à la troisième personne, dans l'esprit des grands jeux de crime en ville ouverte. C'est un **homebrew original pour Nintendo Switch** (console modée avec Atmosphère). On le teste aussi sur PC Windows pour aller plus vite.
Tout est original : personnages, ville, marques de voitures, apps du téléphone. Ne reprends jamais de nom, d'asset ou de contenu d'un jeu existant.

Le scénario complet et le game design sont dans `docs/scenario.md`. Lis-le avant toute décision de design : c'est la référence pour l'histoire, les missions, le téléphone, la météo et l'interface.

## Règles de travail
- **On planifie avant de coder.** Pour chaque nouvelle étape, propose d'abord un plan court (fichiers, choix techniques, risques), attends mon accord, puis code.
- Réponds-moi en **français**, simplement : je ne suis pas développeur.
- Vise la **meilleure qualité visuelle possible tout en tenant 30 FPS stables sur Switch**. Le framerate passe avant les effets : chaque effet coûteux doit pouvoir se baisser ou se couper.
- Après chaque étape, explique-moi comment tester (sur PC, puis sur la Switch).
- Vérifie les commandes d'installation et les noms de paquets avant de me les donner (par exemple avec `dkp-pacman -Ss switch-`). N'invente pas.

## Cible technique
- **Langage** : C++17, build avec **CMake**, deux cibles :
  - `switch` : devkitPro + libnx → `.nro` (puis `.nsp` avec une icône, en fin de projet) ;
  - `pc` : Windows (MSVC ou MinGW), pour itérer vite avec le même code.
- **Rendu** : OpenGL (OpenGL 4.3 via mesa/EGL sur Switch, chargé avec glad), shaders GLSL communs aux deux cibles. deko3d reste une option plus tard, si les perfs l'exigent.
- **Fenêtre, entrées et audio** : SDL2 (paquets switch-sdl2 côté Switch). Gère les Joy-Con et la manette Pro, et la manette Xbox sur PC.
- **Physique** : Jolt Physics (ou Bullet si Jolt pose problème sur Switch) pour les voitures, les collisions et les ragdolls simples.
- **Maths** : GLM. **Modèles** : glTF 2.0 via cgltf ou tinygltf. **Textures** : compressées (ASTC ou BC selon la cible), avec mipmaps.
- **Données** : missions, dialogues, contacts, voitures et météo dans des fichiers JSON ou Lua, jamais en dur dans le code, pour ajouter beaucoup de missions annexes facilement.
- **Résolution** : 720p en portable, 900p à 1080p dynamique en dock.

## Qualité graphique visée (budget Switch)
- Matériaux PBR (albedo, normal, roughness/metal), éclairage du soleil, puis lumière pré-calculée (lightmaps) sur les bâtiments.
- Ombres en cascade près du joueur seulement, ombres pré-calculées au loin.
- Cycle jour/nuit (48 minutes réelles par jour), lampadaires et néons la nuit.
- Météo : soleil, nuageux, pluie, orage, brouillard, neige, avec routes mouillées (reflets simulés) et neige au sol en shader.
- Post-process léger : bloom, étalonnage des couleurs, brouillard de distance.
- LOD, frustum culling et streaming de la ville par secteurs.
- Un menu de debug avec compteur de FPS et bascule de chaque effet.

## Logiciels à installer sur mon PC Windows (guide-moi pas à pas)
Code et build :
1. **Git**
2. **Visual Studio Code**, avec les extensions C/C++ et CMake Tools
3. **CMake**
4. **Visual Studio Build Tools** (C++), pour la version PC
5. **devkitPro** (installeur Windows), avec switch-dev, switch-sdl2, switch-mesa, switch-glad et switch-glm. Vérifie les noms exacts.
6. **Python 3**, pour les outils de génération de la carte

Création :
7. **Blender**, avec l'add-on **Blosm** pour importer Milan depuis OpenStreetMap
8. **MakeHuman**, pour créer les personnages
9. Un compte **Mixamo** (gratuit), pour les squelettes et les animations
10. **Material Maker** et **Krita**, pour les textures et les logos
11. **Audacity**, pour le son. Les voix viendront d'ElevenLabs.

Sources d'assets gratuits (licence à vérifier, à noter dans `docs/credits.md`) : Poly Haven, ambientCG, Freesound, Kenney.

## Envoyer le jeu sur la Switch
- Pendant le développement : envoi du `.nro` par wifi avec **nxlink**, depuis l'hbmenu.
- **Mise à jour automatique** : le `.nro` s'installe tout seul depuis GitHub au lancement. Chaque version se publie avec `tools/publier.py` (voir `docs/mise-a-jour.md`). Ne supprime pas d'anciennes versions sur GitHub.
- En fin de projet : génération d'un `.nsp` avec sa propre icône et son nom « Milara ».

## Phases du projet
1. **Prototype** : le projet CMake compile pour PC et Switch. Luca (une capsule au début) marche dans une rue de test. Caméra à la troisième personne, compteur de FPS, 30 FPS stables sur Switch.
2. **Ville** : pipeline OpenStreetMap → Blender → jeu, pour un premier quartier (Centro), avec streaming et LOD.
3. **Voitures** : conduite, entrée et sortie des véhicules, trafic simple.
4. **Systèmes** : missions pilotées par les données, objectifs en bas de l'écran, points sur la carte, minicarte et GPS, téléphone (flèche du haut, apps toutes fonctionnelles), contacts, police, argent, sauvegarde.
5. **Monde vivant** : jour/nuit, météo, passants.
6. **Contenu** : prologue, 5 chapitres, cinématiques en temps réel (maintenir B pour passer, avec un cercle qui se remplit), missions annexes, 3 fins, jeu libre après la fin.
7. **Finitions** : son, menus, optimisation, `.nsp`.

**Pour commencer** : fais-moi d'abord le plan de la phase 1 (arborescence du projet, dépendances, étapes) et la liste d'installation, sans coder. On valide ensemble, puis tu codes.
