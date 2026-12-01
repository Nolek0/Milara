# Reprise du projet sur la tour (Ryzen 7 9800X3D, RTX 5070)

Pour le Claude de la tour : lis d'abord `CLAUDE.md`, `docs/plan-phase-1.md` et ce fichier.

## Où on en est
- Étapes 1 à 4 : essayées par Yrn sur sa Switch, tout marche.
- Console de Yrn : **Switch Lite**, donc pas de dock. On ne teste qu'en portable (720p), le dock reste non testé.
- **Phase 1 validée** le 30/11/2026 sur Switch Lite (portable, 10 minutes, RÉUSSI) : 30,00 FPS, 0 image lente sur 18 001, pire image 34,1 ms, processeur 1,05 ms, attente écran 32,03 ms, carte graphique 7,62 ms (pire 9,67), résolution 100 %. Le premier essai disait À AMÉLIORER car l'attente de l'écran était comptée comme du calcul (corrigé). À surveiller : l'affichage du jeu indiquait « calcul 8,3 ms » sur l'écran de bilan, pas expliqué.
- **Toute la ville en maquette 3D** (15 km2) : `blender -b --factory-startup -P tools/make_ville.py` refabrique en 45 s `assets/models/ville/` et `assets/levels/ville.json` (181 Mo, pas sur GitHub). Morceaux, cartes du sol (`.gnd`) et collisions (`CityCollisions`) se chargent autour de Luca ; 290 000 objets repetes (`tools/streetprops.py`, `ville.prp`) : voitures garees, scooters, balcons, stores, buissons, trams, passants immobiles en attendant l'IA du Mac. Sans la ville, le jeu ouvre la rue de test. 55 verifications sur PC. **Pas encore mesure sur Switch Lite.** Sur PC, `FramePacer` remplace SDL_Delay. Compiler avec un dossier court hors de Temp et recompiler `milara` en entier (chemin trop long).
- **Travail à deux** : le Claude du MacBook fait l'IA des PNJ sur la branche `mac/ia-pnj` (consigne : `docs/reprise-mac.md`), dans `ai/`, `assets/ai/` et `docs/ia-pnj.md` seulement. La tour n'écrit pas dans ces dossiers ; elle lit les « Demandes à la tour » et fusionne quand Yrn le dit.
- **Décision de Yrn (30/11/2026)** : `.nro` pendant le développement ; le NSP final sera fabriqué directement sur la tour, puis installé en USB avec DBI. Les fichiers de plus de 30 Mo ne passent pas par la conversation.
- NSP : pas fabriqué. Il faut `prod.keys`, extrait par Yrn de sa propre console et posé dans `%USERPROFILE%\.switch\prod.keys` (jamais dans le chat ni sur GitHub), l'accord de Yrn pour hacBrewPack (copie `ITotalJustice/hacBrewPack`), et l'identifiant `01004d494c410000` à écrire dans `control.nacp`.
- Points du scénario à trancher : fin de `docs/plan-phase-1.md`.

## Comment on travaille
- Plan court avant chaque étape, accord de Yrn, puis code. Yrn ne code pas : réponses simples, en français.
- Yrn essaie le jeu lui-même sur la Switch Lite. Installation : `tools/installer.py` (carte SD dans le PC, ou `--dossier` pour l'USB). Le `.nro` seul ne suffit plus : les données sont sur la carte.
- PC : `cmake --preset pc`, `cmake --build --preset pc`. Vérifications : `milara.exe --self-test`. Image : `milara.exe --capture image.bmp --size 1280 720`.
- Switch : `bash tools/switch.sh`. GitHub compile avec l'image devkitPro, le serveur de paquets devkitPro refuse les téléchargements automatiques.
- Décor de test : `python tools/make_street.py`.

## Pièges déjà rencontrés
- Jolt n'est pas prévu pour la Switch : voir `cmake/patch_jolt.cmake` et `platform/switch/jolt_compat.h`.
- Les threads de Jolt auraient une pile trop petite sur Switch : d'où `src/physics/WorkerPool`.
- SDL nomme les touches par position : A/B et X/Y sont inversés sur Switch, corrigé dans `src/platform/Input.cpp`.

## Suite
Phase 2 (ville) : proposer un plan à Yrn avant d'installer Blender et Blosm.

## Personnages (à ne pas oublier)

- Têtes validées : Luca, Sofia (en talons), Don Aurelio (version 2). Suivants : Enzo, Marco, Dante, Giulia Sarti.
- **Visages animés, demandé par Yrn** : clignement des yeux, bouche qui s'ouvre (parole), dents et langue, expressions (peur, choc, colère, tristesse, joie, dégoût…). Barbe, moustache, sourcils et cils doivent suivre.
- Cheveux à alléger pour la Switch, mouvement des cheveux par leurs os.
- Les costumes actuels sont provisoires : chaque personnage aura sa tenue.
- **Magasins de vêtements, demandé par Yrn** : Luca doit pouvoir acheter et changer d'habits (pièces séparées sur le même squelette, listes et prix en JSON, garde-robe sauvegardée). Tissus mats, pas d'effet brillant.
- **Animations : Mixamo** (demandé par Yrn, beaucoup) : attente, marche, trot, course, sprint, demi-tours, saut et réception, accroupi, escalade, chute, coups, tir, recharge, monter en voiture, conduire, téléphone, parler, s'asseoir, mourir. À faire après la garde-robe et la version légère.

## Nuit du 30/11 au 01/12/2026

Personnages, animations, IA du Mac, optimisation, couleurs et remplissage : tout est dans `docs/nuit.md` (choix, mesures, défauts, pas vérifié). Fichiers fabriqués (pas sur GitHub) : `tools/persos.sh`, `tools/foule.sh`, `tools/make_anims.py`, `tools/make_ville.py`. Ne pas refabriquer `assets/ai/graphe.bin` sous Windows.
Suite : essai de Yrn sur Switch Lite, puis magasins de vêtements, voitures à conduire.
