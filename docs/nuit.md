# Nuit du 30 novembre au 1er décembre 2026

Travail fait sans poser de question, comme demandé. Voici ce qui est fait, mes choix, et ce qui reste à vérifier.

## Fait
1. **Animations** : 81 animations Mixamo converties dans un fichier du jeu (`mixamo.anm`, 3,4 Mo). Luca attend, marche, trotte, court, sprinte, saute, s'accroupit et frappe.
2. **Personnages** : Luca remplace la capsule. Sofia, Don Aurelio, Enzo, Marco, Dante et Giulia sont près du départ. Ils clignent des yeux et ont leurs expressions.
3. **IA du Mac** : passants, voitures et police vivent dans la ville (branche `mac/ia-pnj` fusionnée).
4. **Optimisation** :
   - les immeubles cachés derrière d'autres ne sont plus dessinés (sur l'image de mesure : 29 morceaux dessinés au lieu de 78, 161 000 triangles au lieu de 214 000) ;
   - les vrais immeubles ne se chargent que jusqu'à 480 m, plus loin c'est la ville simplifiée ;
   - ombres en trois niveaux (10, 36 et 104 m) qui se fondent l'un dans l'autre ;
   - les petits objets grandissent doucement au lieu d'apparaître d'un coup.
5. **Couleurs** : ombres neutres, ciel crème puis bleu doux, brume chaude. Le bleu-violet est parti.
6. **Ville plus remplie** : 5 131 petits îlots sur les places vides (arbres, bancs, jardinières, terrasses, étals), plus d'arbres, de haies, de terrasses et de voitures garées.

## Mesures sur PC (portable, 60 s de trajet dans le centre)
29,84 FPS en moyenne, 0 image lente sur 1 791, pire image 34,2 ms, processeur 2,03 ms, carte graphique 1,13 ms.
55 vérifications automatiques réussies (au passage : 5 points du trajet sur 110 restent difficiles à atteindre, comme un coin bouché).
**Ces chiffres viennent de la tour : ils ne prouvent pas les 30 FPS sur la Switch Lite.**

## Mes choix
- Je garde le plan de circulation fabriqué sur le Mac (`assets/ai/graphe.bin`). Refait sous Windows, il change un peu et 2 tests d'IA sur 52 échouent.
- Bandes et fusillades coupées pour l'instant : il n'y a pas encore de modèles d'armes.
- Au plus 36 passants dessinés (jusqu'à 85 m) et des voitures jusqu'à 190 m, pour tenir les FPS.
- Six passants différents, fabriqués avec le même outil que les personnages.
- Les voitures de l'IA utilisent les modèles simples des voitures garées.
- Les voitures garées ont deux roues sur le trottoir : sinon les voitures qui roulent passaient au travers.
- Arbres et mobilier écartés de la ligne où marchent les passants, et l'axe des rues reste libre.
- La grande place de la cathédrale reste dégagée au centre.
- Version 0.3.0.

## Défauts connus
- Les passants ne voient pas tout le décor : par endroits ils peuvent passer dans un mur ou un objet (environ 14 % des bords de rue ont un bâtiment trop près).
- Quelques personnes assises aux terrasses sont encore les anciennes silhouettes immobiles.
- Vitres des voitures avec un motif en damier, roues et arbres encore anguleux (maquette).
- Coutures visibles sur certains manteaux ; mélanges de vêtements peu testés.
- L'herbe se répète un peu de loin.

## Pas vérifié
- **Les FPS, la mémoire et la stabilité sur Switch Lite.** À faire en premier.
- Le saut, le coup et l'accroupi joués longtemps à la manette ; une longue partie ; les embouteillages de l'IA sous Windows.
- Les expressions des versions légères, sauf Luca et Don.

## Pas fait
- Magasins de vêtements dans le jeu (les vêtements et prix sont prêts dans `data/garde_robe.json`).
- Vidéos des animations sur GitHub.
- NSP : il faut les clés de Yrn sur la tour.
- Vérifier les conditions de Mixamo avant toute publication, puis supprimer la boîte `animations-mixamo` avec l'accord de Yrn.

## Si ça rame sur la Switch
Bouton « - » (menu), puis couper dans cet ordre : reflets des vitres, ombres. Dire à Claude quel réglage change quelque chose, et envoyer `mesure-portable.txt`.

## Commandes
Stick gauche : marcher / trotter. B : sprint. A : sauter. Clic du stick gauche : s'accroupir. ZR : coup de poing. Stick droit : caméra. Y : 30/60 FPS. - : menu. + et - ensemble : quitter.

# 1er décembre, suite : murs, modèles et textures

- **Passants** : `tools/make_ville.py` fabrique `obstacles.bin`, une carte des murs, de l'eau et des objets (une case de 50 cm). L'IA la suit (`ai/src/obstacles.cpp`) : trottoir décalé, contournements calculés, personne ne naît dans un endroit fermé. Test `personne_dans_les_murs` : 235 passants pendant 2 minutes, 0 position dans un mur. Luca est aussi arrêté par les bancs, scooters, vélos, poubelles, haies.
- **Modèles de près** (`tools/details.py`, à moins de 42 m) : voitures arrondies, roues rondes à jantes, arbres et buissons à feuilles découpées, scooters, vélos, gens assis. Plus loin, versions simples.
- **Textures** : 30 matières au lieu de 12 (15 nouvelles photos Poly Haven CC0, 3 dessinées par le script). Façades en crépi neuf, crépi ancien ou brique avec relief, rez-de-chaussée en marbre, pierre ou béton, rideaux de fer, toits en tuile, ardoise ou béton, herbe, dalles et pavés sur les places, carrosserie vernie, vitres lisses, tissu, bronze, terre cuite, tôle.
- `assets/textures/materials.mta` (84 Mo) n'est plus dans Git : le refaire avec `tools/make_materials.py`, ou le prendre dans la release.
- Compiler sur PC : effacer aussi `ai/milara_ai.dir` quand un en-tête de l'IA change, sinon le jeu plante (chemins trop longs).
- Reste simple : trams, bateaux, kiosques, lampadaires, objets vus de loin. Textures des personnages inchangées.
- Mèches noires sur le haut des oreilles de Luca : pas corrigé.

# 1er décembre, deuxième nuit : fin des textures, optimisation, maisons, début du jeu

## Fait
- **Textures** : trame des tissus et grain de la peau de près, tram et bateaux refaits, mèches retirées du haut des oreilles de Luca.
- **Optimisation** (mesures sur la tour, trajet du centre) : carte graphique 1,28 ms au début de la nuit, environ 0,85 ms ensuite. Places des objets envoyées en un seul tampon, ombres triées par distance et avec les personnages simplifiés, rien de calculé pour les personnages hors champ, IA une image sur deux, moins de tests d'occlusion, noms de réglages gardés en mémoire. **Qualité automatique** : si la console ne suit plus, les distances baissent par paliers puis remontent (affiché « qualité -n » dans le panneau de debug).
- **Dix lieux où l'on entre** (`tools/lieux.py`) : villa Ferrante, garage de Marco, appartement de Luca, boutique de vêtements, bar Gatto Nero, galerie d'Enzo, commissariat, fourrière, entrepôt Varrone, villa des collines. Placés tout seuls le long des rues, meublés, éclairés, avec collisions. `assets/levels/lieux.json` donne les points utiles aux missions.
- **Le jeu** : missions en JSON (`assets/story/histoire.json`), objectifs, dialogues avec plans de caméra, maintien de B pour passer, marqueurs au sol, minicarte avec tracé, argent, contacts, santé, bagarres aux poings, reprise au combat perdu, sauvegarde automatique après chaque mission.
- **Conduite** : X pour monter dans une voiture de mission ou prendre une voiture arrêtée dans la circulation, ZR accélérer, ZL freiner, B frein à main.
- **Contenu** : le prologue et les 3 missions du chapitre 1.

## Vérifié
- Vérifications automatiques : tous les points des lieux s'atteignent à pied, une voiture roule sans entrer dans les murs, le reste comme avant.
- Essai automatique (`milara.exe --mission nom --pilot`) : les 4 missions vont au bout. Cet essai téléporte Luca et met les adversaires à terre : **personne n'a encore joué les missions à la manette.**

## Mesure finale impossible sur la tour
En fin de nuit, la tour bride tout affichage à 5,4 FPS (écran en veille), même la rue de test vide et même une ancienne version mesurée à 29,84 FPS plus tôt. La dernière mesure valable (29,84 FPS, 0 image lente) date d'avant les maisons et les missions ; les images de contrôle des missions affichaient encore 30 FPS. À refaire écran allumé.

## Mes choix
- Pas d'armes à feu pour l'instant (pas de modèles) : les combats sont aux poings.
- La nuit et la pluie du prologue ne sont pas faites : il se joue à la lumière du soir.
- X ouvre les voitures, X ne remet donc plus les caisses de test en place.
- Le grand panneau de debug est coupé au départ (menu, bouton -), il reste les FPS en petit.
- « EUR » à la place du signe euro : la police d'écran ne l'a pas.
- Pour recommencer à zéro : effacer `sauvegarde.json`.

## Pas fait
- Chapitres 2 à 5, fins, annexes, téléphone, grande carte, achats dans la boutique (le lieu existe), météo, nuit, voix et sons.
- Les façades des lieux n'ont pas de vitres (fenêtres ouvertes à petits bois).
- Les tireurs du prologue ne poursuivent pas en voiture.

# À vérifier en premier sur la Switch Lite
Les FPS en ville et dans la villa, la mémoire au chargement (84 Mo de matières), le temps de démarrage.

# 1er décembre, les véhicules

- **24 véhicules** dessinés par `tools/vehicules.py`, tous avec 3 ou 5 portes : citadines, berlines, break, SUV, 4x4, coupé, cabriolet, pick-up, fourgon, monospace, ancienne, taxi, police, ambulance, supercar, trois voitures de course (Fulmine GT, Rondine R, Vento LM) et quatre camions (caisse, benne, citerne, plateau). Marques et formes inventées.
- Chaque véhicule a quatre versions : complète (14 000 à 18 000 triangles, portes et vitres séparées, habitacle, moins de 12 m, trois à la fois), moyenne (environ 2 500), de loin (400 à 900). Roues et volant à part.
- **X** (le bouton du haut, le triangle des autres manettes) : monter, ouvrir une portière arrière ou le coffre, descendre. Toutes les voitures se prennent : garées, arrêtées dans la circulation, de mission.
- **Conduite** : puissance, poids, adhérence, boîte et régime propres à chaque modèle (`vehicules.json`), caisse sur ressorts, dérapage au frein à main.
- **Fumée** : échappement, pneus, chocs, échappement vertical noir des camions. Traces de pneus au sol.
- **Son** : moteur calculé en direct (cylindres, régime, charge), pneus, vent, démarreur, portières, chocs, klaxon (L). Aucun fichier son.
- **Vue intérieure** : clic du stick droit.
- Les collisions des voitures garées sont faites par le jeu (22 plus proches), plus par la ville : elles peuvent donc partir.
- Essais : `--garage` (toutes les voitures), `--garage saetta`, `--garage saetta:dedans`, `--garage saetta:fumee`, `--garage tour` (monte, roule et descend tout seul).
- Rareté : les voitures de course apparaissent très rarement dans les rues.

Pas fait : dégâts visibles, phares allumés, aiguilles qui bougent sur le compteur, passagers et conducteurs visibles dans les voitures du trafic, achat de voitures. Matières : 37, 103 Mo.

## Plan agrandi (1er décembre 2026)

- Demande : les rues étaient trop étroites. Tout le plan est agrandi **1,5 fois** (`tools/agrandir.py`), rues comprises : une petite rue passe de 8 à 12 m, une avenue de 14 à 21 m. Les personnages et les voitures gardent leur taille. Les immeubles montent un peu (×1,2).
- `data/ville.json` porte maintenant son échelle et a la cathédrale pour point zéro. Si `make_city.py` le refait, relancer `agrandir.py` ensuite.
- **Erreur corrigée** : le plan de circulation de l'IA était décalé de 445 m et 257 m par rapport aux rues. Les voitures et les passants suivaient donc des rues qui n'étaient pas là. Tout est dans le même repère.
- `assets/ai/graphe.bin` vient de l'ancien plan, agrandi avec `ai_graph --agrandir`. Ne pas le refaire avec `ai_graph` seul sous Windows (embouteillages).
- Un trottoir est garanti devant chaque façade, même quand la rue passe trop près. Les voitures se garent sur la chaussée dans les rues larges.
- Essais : 4 missions jouées seules jusqu'au bout, points des lieux tous accessibles, 135 points de trajet, 0 passant dans les murs.
- Reste : sur 10 minutes d'essai du trafic, encore des accrochages et des voitures bloquées (moins qu'avant). Pas essayé sur la Switch Lite, et la vitesse n'est pas mesurable quand l'écran de la tour dort.

## Retours de Yrn sur Switch Lite (1er décembre 2026)

- **Voiture en double** : la voiture prise revenait dans le décor à l'image suivante. Corrigé (essai `--garage tour`).
- **Voitures l'une dans l'autre** : 1164 paires garées se chevauchaient, il n'y en a plus. Une voiture de mission retire les garées qui gênent. Le trafic s'arrête devant Luca et ses voitures.
- **Taxi dans la maison** : venait du plan de l'IA décalé (corrigé plus haut). Aucune rue ne passe dans un lieu.
- **Bruit en tournant** : le crissement des pneus grésillait. Remplacé par un frottement sourd, seulement en vraie glissade. Le son se calcule avec des tables, sur le cœur 1.
- **Marche** : stick = marche, B = trot puis sprint. **Escalade** : A devant un muret, une voiture ou un mur jusqu'à 2,25 m. Essai `--garage grimpe`.
- **Téléphone** en main pour qui appelle ou écrit. **Villa** : escalier du jardin devant la porte, colonne du milieu retirée.
- **Images par seconde** : passants cachés derrière un mur non dessinés, moins de morceaux au loin, ombres lointaines moins chères, réglage graphique portable officiel à 460 MHz, Y ne change plus le nombre d'images visé, et une image en retard ne fait plus tomber à 20.
- **Distance** : arbres 460 m, voitures 330 m (silhouettes au loin), trafic 280 m, passants 120 m. La qualité automatique ne baisse plus la distance que de 22 % au pire.
- En haut à gauche : FPS, calcul (processeur), image (puce graphique), résolution, niveau de qualité. Une photo suffit pour savoir quoi optimiser.

## Optimisation 0.7.1

- Mesure de la puce graphique par étape (`GpuPasses`) : affichée en fin de `--capture`, et sur Switch écrite toutes les 10 s dans `vitesse.txt` (dossier du jeu) avec le détail du processeur.
- Villa, sur PC : 0,79 ms → 0,53 ms. Rue : environ 0,57 → 0,48 ms. Sur Switch les rapports peuvent différer.
- Profondeur des murs proches dessinée d'abord ; shader des modèles sans les calculs des boîtes ; ombres : une seule rotation par sommet, carte en 16 bits ; bruit pris dans une texture ; relief jusqu'à 54 m ; pierres et volets des façades seulement où on les voit ; halo plus léger ; filtrage x4 sur Switch.
- Occlusion : boîtes envoyées d'un coup, moins de tests. Carte (4 407 morceaux) : seuls les proches sont parcourus. Minicarte : seules les rues du cadre. Un seul gros morceau envoyé par image.
- Lointains : arbres et voitures gardent leurs matières et leur lumière (silhouettes) ; balcons à 240 m, petit mobilier à 125 m au moins.
- Essayé puis retiré : occlusion sur une petite copie de la profondeur (plus lent).

## 0.8.0 : voix, musique, météo, chocs, nouvelle villa

- **Voix** : `tools/voix.py` (ElevenLabs, offre gratuite). Clé dans `%USERPROFILE%/.milara/elevenlabs.txt`, jamais dans le projet. Choix des voix dans `data/voix.json`, feuille dans `docs/voix.md`. Sons dans `assets/audio/voix`. La bouche suit la voix, la phrase dure ce que dure la voix, la musique baisse pendant qu'on parle.
- **Musique** : six morceaux originaux calculés par `tools/musique.py` (`assets/audio/musique`). Danger : tension. Voiture : radio, flèche droite pour changer. Bruits : pluie, vent, tonnerre, ville, pas, feu.
- **Météo** : soleil, nuages, pluie, orage, brouillard, neige. Elle change seule, ou suit la mission (`"meteo"`). Menu de debug : ligne Météo. Les routes mouillées et la neige glissent.
- **Chocs** : voitures garées, trafic, motos, vélos, poubelles, bancs... deviennent des corps libres (Jolt). Motos et voitures peuvent brûler et exploser. Essais `--garage choc`, `chocvoiture`, `chocfort`.
- **Reflets** : vitres et vitrines gardent leurs reflets au loin, versions complètes des voitures jusqu'à 32 m (8 au plus).
- **Villa Ferrante** : refaite d'après le dossier 3D de Yrn (`tools/villa.py`) : hall à double hauteur, galerie, cave et chaufferie creusées dans le terrain, cour, jardin, fontaine, pergola. Le terrain se creuse avec `cellars`.
- Reste : nuit et jour, voix à générer (clé de Yrn), étage de la villa fermé sauf le palier.
