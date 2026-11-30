# Milara — Plan de la phase 2 (ville)

Statut : **validé par Yrn le 30/11/2026**. Étape 1 écrite : un immeuble (9 286 triangles) s'affiche dans la rue, 46 vérifications réussies sur PC, **pas encore essayée sur Switch Lite**. À la demande de Yrn, les textures sont de vraies photos (Poly Haven, CC0) : `tools/make_materials.py` les assemble dans `assets/textures/materials.mta` (34 Mo, couleur + relief + poli). Qualité d'image revue à la demande de Yrn : FXAA (menu de debug), anisotrope x8, exposition, occlusion pré-calculée, biseaux, vitrines, route. **30 FPS sur Switch Lite à mesurer.** Pour refaire le modèle : `tools/make_building.py` puis `tools/convert_model.py` dans Blender.

## But

Un premier quartier, Centro, inspiré du tracé de Milan. Luca le traverse à pied, sans écran de chargement, à 30 FPS stables sur Switch Lite (720p).

Hors phase 2 : voitures, trafic, passants, missions, météo, cycle jour/nuit, intérieurs, vrai personnage pour Luca.

## Forme de la carte (demande de Yrn)

- **Pas de grille ni de carte carrée** : rues courbes, carrefours en biais, ronds-points, ruelles, places.
- De vraies **routes et autoroutes** : boulevards, voie rapide autour de la ville, bretelles, ponts et tunnels entre les 4 zones.
- **Contour irrégulier** : mer et port, canaux, collines, plutôt qu'un bord droit.
- Du **relief** : Le Colline en hauteur, pentes et virages.
- Le tracé réel (OpenStreetMap) est déjà irrégulier, on le garde et on le déforme. La carte reste originale : aucun tracé repris d'un jeu existant.
- Les secteurs de 100 m ne servent qu'au chargement : le joueur ne les voit pas. Le premier Centro suit des rues, pas un carré net.
- L'autoroute et les autres zones viennent après Centro, mais les routes de Centro sont prévues pour s'y raccorder.

## Taille de la ville (demande de Yrn, 30/11/2026)

Le premier Centro de 600 m était beaucoup trop petit. Milara fait maintenant 15 km2, environ 4,5 km de large : `tools/make_city.py` écrit `data/ville.json`.

- Plan actuel : 9 656 bâtiments, 355 km de rues dont 90 km de ruelles, 38 km d'autoroutes (7 tracés), 10 échangeurs, 14 sorties, 316 passages de rue sous une autoroute, 87 ponts sur les canaux.
- Zones : Centro au milieu, I Canali au sud-est, Porto Varrone et son île à l'est, Le Colline au nord-ouest.
- On construit la 3D par quartiers : le streaming par secteurs devient obligatoire. Tous les bâtiments ne seront pas détaillés : façades modulaires et LOD.
- À régler en 3D : rues presque parallèles aux canaux, bretelles qui touchent des rues, fin de la carte.

## Ordre de travail (décision de Yrn, 30/11/2026)

1. **Maquettes d'abord** : toute la ville en formes simples (volumes, tailles, emplacements), jouable et à 30 FPS.
2. **Textures ensuite, toutes d'un coup** : matières, marbre et vitraux de la cathédrale, façades. Une maquette unie n'est pas la version finale.

## Passages piétons (demande de Yrn, 30/11/2026)

Jamais au hasard : un passage relie deux trottoirs, hors du carrefour, un seul par branche, surtout sur les avenues et les rues qui y débouchent, jamais deux qui se touchent. Berne centrale : un passage par chaussée, alignés, avec un chemin dallé entre les deux. `tools/make_ville.py` s'arrête si une règle n'est pas respectée et dessine des plans de contrôle dans `build/`.

## Chemin des données

```
OpenStreetMap -> Blender + Blosm -> script Python Blender -> secteurs glTF -> convertisseur -> fichiers du jeu
```

- La carte téléchargée est gardée en local, pour refaire la ville sans réseau.
- Tout est refait par script (Blender sans fenêtre), jamais à la main : changer un réglage et relancer suffit.
- Les noms réels (rues, magasins, monuments) ne sont pas repris : Milara a ses propres noms.
- Les formes sont reprises du tracé, pas les façades exactes : les façades viennent de pièces modulaires à nous.

## Choix techniques

| Sujet | Choix |
| --- | --- |
| Taille de la ville | 15 km2, contour irrégulier |
| Secteurs | 100 m x 100 m, chargés et déchargés autour de Luca dans un fil séparé |
| LOD | 3 niveaux : détaillé, simple, boîte avec couleur de façade au loin |
| Modèles | glTF lu par `tools/convert_model.py`, format binaire compact `.mdl` côté jeu |
| Textures | Photos de matières répétées en mètres, dans un tableau commun : BC3 et BC5 sur PC et Switch (à confirmer sur console), mipmaps |
| Collisions | Formes simples par secteur, préparées à l'avance pour Jolt |
| Lumière | Soleil + ombres existantes ; occlusion pré-calculée par sommet dans Blender, lightmaps plus tard |

## Budget par image sur Switch Lite (à vérifier par la mesure)

| | Phase 1 mesurée | Limite phase 2 |
| --- | --- | --- |
| Carte graphique | 7,62 ms | 20 ms |
| Processeur | 1,05 ms | 12 ms |
| Triangles visibles | non mesuré | 250 000 |
| Appels de dessin | non mesuré | 300 |
| Mémoire de la ville | non mesurée | 600 Mo |

Les trois dernières limites sont des estimations de départ.

## Étapes

Chaque étape se termine par un test, PC puis Switch Lite.

1. **Lire un modèle** : charger un bâtiment glTF avec texture dans la rue de test.
2. **Carte** (plan 2D fait par `tools/make_city.py` dans `data/ville.json` : OpenStreetMap lu directement, sans Blosm, car c'est refaisable par script ; reste à passer en 3D) : télécharger Centro, l'importer dans Blender par script, sortir routes, trottoirs et volumes.
3. **Secteurs** : découpage, collisions, marche dans tout le quartier (tout chargé).
4. **Streaming et LOD** : chargement autour de Luca, sans saccade visible.
5. **Façades et rues** : pièces modulaires, textures, lampadaires, bancs, vitrines, enseignes inventées.
6. **Lieux de l'histoire** : la cathédrale, une galerie, la villa Ferrante (extérieurs, formes originales).
7. **Mesure** : 10 minutes en traversant Centro, plus triangles, appels de dessin et mémoire dans le bilan.

## Réussite

- 30 FPS stables 10 minutes en portable, moins de 0,5 % d'images lentes, aucun trou visible dans la ville.
- Aucun plantage, mémoire stable du début à la fin.

## Risques

| Risque | Réponse |
| --- | --- |
| Trop de bâtiments pour la Switch | LOD, regroupement par secteur, distance d'affichage réglable |
| Saccades au chargement | Fil séparé, envoi à la carte graphique limité par image |
| Hauteurs de bâtiments absentes d'OpenStreetMap | Hauteur tirée au hasard dans une fourchette, toujours la même pour un bâtiment |
| Licence OpenStreetMap (ODbL) | Crédit « © OpenStreetMap contributors » dans `docs/credits.md` et dans le jeu ; conditions à relire avant toute diffusion |
| Monuments modernes protégés par le droit d'auteur | Formes originales, sans copier de bâtiment récent |

## Répartition PC / MacBook

- **PC (RTX 5070)** : toutes les étapes ci-dessus.
- **MacBook** : branches séparées, sans toucher à `src/render`, `src/game`, `tools` ni `assets/levels` : données JSON (contacts, dialogues, missions), points du scénario à trancher, documentation.
