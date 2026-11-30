# Consigne pour le Claude du MacBook : l'IA des PNJ

Lis d'abord `CLAUDE.md`, `docs/scenario.md` et `docs/plan-phase-2.md`, puis ce fichier.
Branche : **`mac/ia-pnj`**. Le Claude de la tour (Windows, RTX 5070) fait la ville en 3D, le rendu et les personnages.

Yrn demande que tu avances seul sur ce qui est décrit ici : le plan ci-dessous vaut accord, pas besoin de redemander à chaque étape. Réponds en français, simplement. Demande seulement avant de sortir de ce cadre, d'installer un logiciel, de supprimer quelque chose hors de tes dossiers, ou si une étape bloque.

## Règles pour ne pas se marcher dessus

- Tu écris seulement dans : `ai/`, `assets/ai/`, `docs/ia-pnj.md`.
- Tu ne modifies pas : `src/`, `tools/`, `data/`, `assets/shaders`, `assets/levels`, `assets/textures`, `CMakeLists.txt`, `CLAUDE.md`, `.github/`. S'il faut un changement là, écris-le dans `docs/ia-pnj.md`, section « Demandes à la tour ».
- Un commit par étape terminée et testée, poussé sur `mac/ia-pnj`. Jamais de poussée sur `main` ni sur une autre branche, jamais de `--force`.
- Pas de nom, de personnage ni de contenu repris d'un jeu existant.
- Pas d'IA en ligne ni de modèle de langage dans le jeu : tout tourne sur la Switch, sans réseau.

## Important : le jeu ne tourne pas sur ton Mac

Le rendu demande OpenGL 4.3, macOS s'arrête à 4.1. Le module IA est donc une **bibliothèque C++17 sans graphismes**, dans un projet CMake séparé (`ai/CMakeLists.txt`), qui se compile seul sur Mac, Windows et Switch :

- aucune dépendance à OpenGL, SDL, Jolt ou libnx ; seulement la bibliothèque standard, GLM et nlohmann/json (mêmes versions que `CMakeLists.txt` à la racine) ;
- ni exceptions ni RTTI nécessaires dans la boucle de jeu, aucune allocation par image une fois lancé ;
- **déterministe** : même graine et mêmes entrées donnent le même résultat (générateur aléatoire à nous).

Compare et vérifie par des tests automatiques, et dessine la simulation vue du dessus (images PPM/PNG ou page HTML) pour la montrer à Yrn.

## Données

`data/ville.json` (© OpenStreetMap contributors, ODbL) : mètres, x vers la droite, y vers le haut. Dans le jeu : X = x, Z = -y, Y = hauteur.
Clés utiles : `roads` (`kind`, `width`, `points`, `level` : 1 pont, -1 tunnel), `highways` et `ramps` (hauteurs), `buildings` (`outline`, `holes`, `height`), `parks`, `canals`, `quays`.
Attention : les rues sont des lignes brutes, les croisements sont à reconstituer, et quelques rues touchent un canal ou une bretelle.

## Budget sur Switch (Cortex-A57)

| | Objectif |
| --- | --- |
| Temps IA par image | 3 ms maximum sur un cœur, 1,5 ms en moyenne |
| Mémoire | 24 Mo maximum |
| PNJ simulés en détail autour de Luca | 40 piétons, 25 voitures |
| Au-delà | simulation allégée (déplacement sur le graphe, sans perception) |

Travail étalé sur plusieurs images (chacun réfléchit 4 à 10 fois par seconde), avec un compteur de temps par système. Le Mac est bien plus rapide que la Switch : mesure en nombre d'opérations, et garde une grosse marge.

## Étapes

1. **Socle** : `ai/` compile, tests lancés par `ctest`, générateur aléatoire, horloge du monde (48 minutes par jour), interface `WorldView` par laquelle le jeu fournit rayons, sol, joueur et bruits.
2. **Graphe** : outil hors ligne qui transforme `data/ville.json` en fichiers binaires compacts, par secteurs : voies de circulation avec sens et croisements, priorités, trottoirs, passages piétons, places, points d'intérêt. Contrôle : connexité, aucun tronçon isolé caché.
3. **Déplacement** : chemin hiérarchique (A* par secteurs), suivi de trajectoire, évitement entre piétons, files et distance entre voitures, arrêt aux feux et priorités, dépassement simple, sans collision en 10 minutes simulées.
4. **Perception** : vue (cône, distance, lumière, obstacles), ouïe (tirs, moteurs, cris), mémoire qui s'efface. Les PNJ ne savent que ce qu'ils ont perçu.
5. **Décision** : IA par utilité (besoins, personnalité, émotions : peur, colère, curiosité), réglée par des fichiers JSON dans `assets/ai`, avec hystérésis pour éviter les hésitations.
6. **Vie en ville** : emplois du temps selon l'heure, le quartier et la météo (travail, café, promenade, terrasse, livraison), groupes, couples, vendeurs ; densité par zone et par heure. Apparition et disparition jamais dans le champ de vue.
7. **Réactions** : fuir, se cacher, appeler la police, filmer, aider un blessé, insulter, klaxonner. Les témoins se souviennent du signalement de Luca.
8. **Police et clans** : niveaux de recherche, dernière position connue, recherche en zone, barrages, renforts, perte de vue. Combat : se couvrir, contourner, se replier, coordination d'équipe, précision équitable. Alliés et poursuivants pour les missions.
9. **Conduite avancée** : poursuite, fuite, styles de conduite (prudent, pressé, taxi, police), rester bloqué et se dégager.
10. **Outils** : rejeu d'une simulation, explication d'une décision (« pourquoi ce PNJ a fait ça »), test de charge, rapport de performances.

## Réussite

- Tests automatiques verts à chaque commit, dont une simulation d'une journée de jeu sans blocage ni plantage.
- Un visuel vu du dessus à chaque étape.
- `docs/ia-pnj.md` tenu à jour : où on en est, interface pour brancher l'IA dans le jeu, réglages, limites connues, « Demandes à la tour ».

## Fin de session

Pousse, puis écris à Yrn : ce qui marche, ce qui ne marche pas, la prochaine étape.
