# Milara — Plan de la phase 1 (prototype)

**Phase 1 terminée le 30/11/2026** : mesure RÉUSSI sur Switch Lite en portable (30,00 FPS, 0 image lente, processeur 1,05 ms, carte graphique 7,62 ms). Dock non testé.

Statut : **validé par Yrn**. Étape 1 terminée : écran de calibration essayé par Yrn sur sa Switch le 30/11/2026 (.nro), console et manette reconnues, aucun souci signalé. Les FPS exacts, le dock et le NSP restent à confirmer. Étape 2 écrite : Jolt compile pour PC et Switch, 12 vérifications réussies sur PC, essayée par Yrn sur Switch le 30/11/2026 : elle marche bien (chiffres FPS et ms non relevés). Étapes 3 et 4 écrites ensemble (rue, Luca, caméra), 33 vérifications réussies sur PC (`milara.exe --self-test`), essayées par Yrn sur Switch le 30/11/2026 avec les trois allures : tout marche très bien (FPS non relevés). Étape 5 écrite (ombres, bloom, couleurs, résolution automatique, menu de debug) avec la mesure de 10 minutes de l’étape 6 : 44 vérifications réussies sur PC, pas encore essayée sur Switch.

## But

Luca (une capsule) marche dans une rue de test, caméra à la troisième personne, compteur de FPS à l'écran. Le même code tourne sur PC et sur Switch, à 30 FPS stables sur Switch.

Hors phase 1 : voitures, ville, vrais personnages, missions, téléphone, météo, son.

## Arborescence

```
Milara/
├─ CLAUDE.md
├─ CMakeLists.txt           projet commun aux deux cibles
├─ CMakePresets.json        réglages "pc" et "switch"
├─ docs/                    scénario, plans, credits.md
├─ external/                bibliothèques, versions figées
├─ src/
│  ├─ main.cpp              démarrage et boucle de jeu
│  ├─ core/                 temps, journal, réglages JSON, menu de debug
│  ├─ platform/             fenêtre, entrées, fichiers (dossiers pc/ et switch/)
│  ├─ render/               OpenGL, shaders, meshes, ombres, texte
│  ├─ physics/              Jolt : monde et personnage
│  └─ game/                 Luca, caméra, rue de test
├─ assets/
│  ├─ config/               JSON : vitesses, caméra, qualité graphique
│  ├─ shaders/
│  └─ fonts/
└─ tools/                   scripts Python
```

Sur Switch, `assets/` est copié dans `switch/Milara/data` sur la carte SD par `tools/installer.py` (embarqué dans le NSP plus tard). Sur PC, il est lu depuis le dossier.

## Dépendances

| Besoin | PC | Switch |
| --- | --- | --- |
| Compilateur | Visual Studio Build Tools | devkitA64 + libnx |
| Fenêtre, manette | SDL2 2.28.5 (même version que la Switch) | `switch-sdl2` 2.28.5 |
| OpenGL | pilote graphique | `switch-mesa` 20.1.0 |
| Chargeur OpenGL | glad | `switch-glad` 0.1.27 |
| Maths | GLM | GLM (même copie que le PC) |
| Physique | Jolt 5.7.0 | Jolt compilé par nous |
| JSON | nlohmann/json | idem |
| Debug | Dear ImGui | idem |

## Étapes

Chaque étape se termine par un test.

1. **Squelette** : CMake, une fenêtre avec une couleur de fond, manette lue. Test : `.exe` sur PC, `.nro` sur Switch.
2. **Essai de Jolt sur Switch** : une boîte qui tombe. Si Jolt bloque, on passe à Bullet (`switch-bulletphysics` existe, 2.88).
3. **Rendu de base** : shaders communs, rue de test (route, trottoirs, blocs), soleil.
4. **Luca et caméra** : marche, course, collisions, caméra au stick droit qui ne traverse pas les murs.
5. **Ombres, FPS et menu de debug** : chaque effet peut être coupé ; résolution dynamique (720p en portable, 900p à 1080p en dock).
6. **Mesure sur Switch** : 10 minutes, en portable (Yrn a une Switch Lite, sans dock).

## Réussite

- 30 FPS stables pendant 10 minutes sur Switch, en portable. Le dock reste non testé (Switch Lite).
- Marge visée : 20 ms de calcul par image au lieu des 33 disponibles, car la vraie ville coûtera bien plus.
- Aucun plantage, retour au menu Homebrew propre.

## Passage sur la tour (RTX 5070)

Yrn veut être prévenu au bon moment : **au début de la phase 2 (ville)**, quand la phase 1 est validée, avant d'installer Blender. Tout envoyer sur GitHub avant.

## Risques

| Risque | Réponse |
| --- | --- |
| Jolt n'annonce pas la Switch parmi ses plateformes (il gère ARM64) | Compile avec `cmake/patch_jolt.cmake` et `platform/switch/jolt_compat.h`, à essayer sur console ; repli sur Bullet |
| OpenGL 4.3 sur Switch : utilisé par l'exemple officiel switchbrew, pas encore essayé par nous | Version affichée à l'écran à l'étape 1 |
| `switch-glad` : version d'OpenGL couverte non vérifiée | Vérifié à l'étape 1, sinon notre propre glad |
| Joy-Con : le SDL2 de devkitPro contient un profil « Switch Controller », pas encore essayé | Vérifié à l'étape 1, sinon lecture directe avec libnx |
| La version Switch refuse le CMake de Windows | Compiler depuis le terminal MSYS2 de devkitPro |
| Ouvrir un `.nro` depuis l'album limite la mémoire | Lancer hbmenu par-dessus un jeu (mode application) |

## Points du scénario à trancher (pas bloquants pour la phase 1)

- Le bilan annonce 13 missions, mais les chapitres en listent 14 (3 + 3 + 3 + 3 + 2), plus la mission 0 : 15.
- Les annexes annoncent « environ 60 », mais les lignes du tableau donnent 75 missions (sans compter 6 propriétés, 20 cascades et 50 cartes).
- La dernière scène est annoncée sur le port, mais la confrontation du chapitre 5 a lieu dans la villa Ferrante.
