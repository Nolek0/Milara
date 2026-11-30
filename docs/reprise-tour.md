# Reprise du projet sur la tour (Ryzen 7 9800X3D, RTX 5070)

Pour le Claude de la tour : lis d'abord `CLAUDE.md`, `docs/plan-phase-1.md` et ce fichier.

## Où on en est
- Étapes 1 à 4 : essayées par Yrn sur sa Switch, tout marche.
- Console de Yrn : **Switch Lite**, donc pas de dock. On ne teste qu'en portable (720p), le dock reste non testé.
- Mesure de 10 minutes en portable reçue le 30/11/2026 : 30,00 FPS, 0 image lente sur 18 001, carte graphique 7,84 ms (pire 19,30), résolution 100 %. Verdict À AMÉLIORER à cause du processeur à 33,14 ms, sans doute l'attente de l'écran comptée comme du calcul (pas encore prouvé). Mesure corrigée sur la branche `fix/mesure-processeur` (attente affichée à part), **à refaire sur Switch** avant de déclarer la phase 1 finie.
- NSP : pas fabriqué. Il faut `prod.keys`, extrait par Yrn de sa propre console et posé dans `%USERPROFILE%\.switch\prod.keys` (jamais dans le chat ni sur GitHub), l'accord de Yrn pour hacBrewPack (copie `ITotalJustice/hacBrewPack`), et l'identifiant `01004d494c410000` à écrire dans `control.nacp`.
- Points du scénario à trancher : fin de `docs/plan-phase-1.md`.

## Comment on travaille
- Plan court avant chaque étape, accord de Yrn, puis code. Yrn ne code pas : réponses simples, en français.
- Yrn essaie les `.nro` lui-même sur la Switch, il faut les lui envoyer.
- PC : `cmake --preset pc`, `cmake --build --preset pc`. Vérifications : `milara.exe --self-test`. Image : `milara.exe --capture image.bmp --size 1280 720`.
- Switch : `bash tools/switch.sh`. GitHub compile avec l'image devkitPro, le serveur de paquets devkitPro refuse les téléchargements automatiques.
- Décor de test : `python tools/make_street.py`.

## Pièges déjà rencontrés
- Jolt n'est pas prévu pour la Switch : voir `cmake/patch_jolt.cmake` et `platform/switch/jolt_compat.h`.
- Les threads de Jolt auraient une pile trop petite sur Switch : d'où `src/physics/WorkerPool`.
- SDL nomme les touches par position : A/B et X/Y sont inversés sur Switch, corrigé dans `src/platform/Input.cpp`.

## Suite
Phase 2 (ville) : proposer un plan à Yrn avant d'installer Blender et Blosm.
