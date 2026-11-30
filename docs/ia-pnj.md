# Milara — IA des PNJ

Branche `mac/ia-pnj`, faite sur le MacBook. Consigne : `docs/reprise-mac.md`.

## Où on en est

| Étape | État |
| --- | --- |
| 1. Socle | fait |
| 2. Graphe | fait |
| 3. Déplacement | fait |
| 4. Perception | fait |
| 5. Décision | fait |
| 6. Vie en ville | fait |
| 7. Réactions | fait |
| 8. Police et clans | fait |
| 9. Conduite avancée | fait |
| 10. Outils | fait |

Les images vues du dessus de chaque étape sont dans `ai/images/`. **52 tests automatiques**, tous verts sur le Mac.

## Ce que l'IA sait faire (résumé)

- **Se déplacer** : piétons sur les trottoirs, traversées aux passages piétons et aux feux, évitement ; voitures sur leurs voies avec distance de sécurité, feux, priorités, changements de voie, dépassements, sens uniques ; aucune collision en 10 minutes de simulation dense.
- **Percevoir** : vue (cône, distance, nuit, brouillard, murs), ouïe (tirs, explosions, cris, klaxons, coups), mémoire qui s'efface, témoins qui retiennent la tenue de Luca.
- **Décider** : 14 réactions de passant choisies selon la peur, la colère, la curiosité, le caractère et ce qu'il a perçu ; pas d'hésitation ; panique contagieuse.
- **Réagir comme dans les grands jeux du genre** : fuir un coup de feu, se cacher, se recroqueviller, lever les mains si on le braque, insulter puis pousser puis se battre si on le bouscule, riposter ou fuir si on le frappe, filmer, regarder, aller voir, appeler la police, aider un blessé, plonger devant une voiture, s'excuser ou protester, klaxonner, sortir de sa voiture après un accrochage, abandonner sa voiture sous les balles, reconnaître Luca plus tard.
- **Vivre en ville** : 10 types de passants, emplois du temps (travail, cafés, terrasses, bars, fêtes, jogging, livraisons, vendeurs, dealers la nuit), groupes et couples, météo, densité par heure et par quartier, apparition et disparition hors caméra.
- **Police** : 1 à 5 étoiles, témoins qui appellent, signalement, zone de recherche, renforts, barrages, poursuite en voiture, arrestation sans tirer sur un homme désarmé, police qu'on peut semer (et qu'on trompe en changeant de tenue).
- **Combat et clans** : couvertures (murs et voitures), se pencher pour tirer, contourner, se replier, se rendre, tirs équitables, radio d'équipe, clans avec territoires et relations, guerres de clans, alliés.
- **Conduite avancée** : 7 styles, sirènes, poursuite avec percussion, fuite, dégagement.
- **Outils** : rejeu exact, explication de chaque décision, test de charge, rapport de performances.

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

**Dans le jeu, chaque image :**

```cpp
// Au chargement
mai::NavGraph graph;  graph.load("assets/ai/graphe.bin");
mai::AiConfig cfg;    // puis lire les JSON de assets/ai : loadPerceptionSettings, loadDecisionSettings,
                      // loadPopulationSettings, loadCombatSettings, loadDrivingSettings
cfg.population.enabled = true;  cfg.gangsEnabled = true;
mai::AiWorld ai;      ai.init(&graph, &monWorldView, cfg);

// Chaque image
ai.setTimeOfDay(heure, jour);
ai.update(dt);                                   // dt en secondes réelles
for (const mai::PedAgent& p : ai.peds())  if (p.active) { /* placer le modèle : p.pos, p.height, p.heading, jouer p.anim,
                                                            tourner la tête vers p.lookAt, dire p.bark */ }
for (const mai::CarAgent& c : ai.cars())  if (c.active) { /* c.pos, c.heading, c.speed, c.brakeLights, c.indicator,
                                                            c.horn, c.siren */ }
mai::GameEvent out[64];  int n = ai.drainOutgoing(out, 64); // coups, tirs (custom=1 : touché), arrestation (Custom n° 1)
const mai::WantedState& w = ai.wanted();         // étoiles, zone de recherche pour la minicarte
```

Pour les missions : `spawnCombatant`, `createSquad`, `setRelation`, `setWantedLevel`, `clearWanted`, `addCrime`, `carChase`, `carFlee`, `setDriveStyle`, `pedGoTo`, `forceAction`.

Repère : celui du jeu (X = x de la carte, Z = -y, Y = hauteur). Une journée dure 48 minutes réelles (`mai::WorldClock`).

## Le graphe de la ville (étape 2)

`ai_graph` lit `data/ville.json` et `assets/ai/graphe_regles.json`, puis écrit `assets/ai/graphe.bin` (2,8 Mo, chargé en une fois). **À relancer à chaque changement de `ville.json`** : le test `graphe_fichier_a_jour` échoue sinon.

Ce qu'il reconstitue à partir des lignes brutes :

- les croisements : sommets partagés, bouts de rue posés sur une autre rue (T), rues qui se croisent au même niveau (un pont ne se raccorde pas à la rue qu'il enjambe) ;
- les bretelles, accrochées à l'autoroute de même hauteur d'un côté et à une rue principale de l'autre ;
- les culs-de-sac à moins de 9 m d'une rue droit devant sont raccordés ;
- les tronçons sont coupés tous les 60 m au plus, rangés par secteurs de 100 m ;
- voies par sens, vitesse, priorité (autoroute > bretelle > secondaire > tertiaire > résidentielle > ruelle), trottoirs ;
- 590 carrefours à feux (deux groupes de feux, décalage pour l'onde verte), 4 621 passages piétons (reculés aux carrefours en biais) ;
- 43 075 points de couverture pour les fusillades ;
- les doubles chaussées (deux voies parallèles collées) passées en sens unique, et les « pièges » à sens unique marqués isolés ;
- 14 069 lieux : maisons, magasins, cafés, restaurants, bars, bureaux, entrepôts, églises, clubs, hôtels, écoles, marchés, garages, parcs, bancs, places, arrêts de bus, taxis, places de parking, belvédères, quais ;
- 4 zones : Centro, I Canali, Porto Varrone, Le Colline (centres réglables dans le JSON).

Contrôle de connexité : 99,4 % du réseau routier et 96,7 % des trottoirs forment un seul bloc. Les petits morceaux coupés du reste (81 tronçons routiers, surtout des ruelles fermées et des bouts de rue au bord des autoroutes) sont **marqués « isolé »** : aucun trafic n'y apparaît, et le test `graphe_aucun_isole_cache` vérifie qu'aucun n'est oublié. Ils sont entourés en rose sur `ai/images/etape-2-ville.jpg`.

## Déplacement (étape 3)

**Chemins** (`pathfinder.h`) : A* en deux niveaux. D'abord sur des régions de 400 m (un « couloir »), puis A* fin limité à ce couloir, et A* complet en secours. Les recherches sont étalées sur plusieurs images (budget de nœuds par image, 2 500 par défaut) : 40 longs trajets en 25 images. Les voitures ne font demi-tour qu'au bout d'une impasse.

**Piétons** : ils marchent sur le trottoir de droite ou de gauche (chacun avec un petit écart personnel), tournent aux coins, et traversent **aux passages piétons** : bonhomme vert aux feux, sinon ils attendent un trou dans la circulation (et deviennent moins patients après 20 s). Ils traversent au bon endroit pour arriver du bon côté de la rue, s'évitent entre eux (en gardant leur droite), contournent les voitures et ne se retrouvent jamais dedans.

**Voitures** : suivi de voie, distance de sécurité (modèle IDM : accélération douce, freinage selon l'écart et la vitesse), ralentissement dans les virages, clignotants, feux stop. Aux carrefours : feux (vert, orange, rouge), priorité à droite et priorité des grandes rues sans feux, céder en tournant à gauche, ne jamais bloquer le carrefour (place à la sortie), réservation du carrefour au moment d'y entrer, arrêt pour les piétons. Changement de voie sur les rues à 2 voies et plus (pour tourner ou doubler une voiture lente).

**Doubles chaussées** : la carte ne dit pas le sens des rues. Les rues dessinées en deux chaussées parallèles collées sont détectées et passées en sens unique (circulation à droite), sans trottoir côté terre-plein.

**Interblocages** : très rares (carrefours aux tracés qui se chevauchent dans les données). Si un cycle « A attend B qui attend A » dure plus de 15 s, la voiture au plus petit numéro passe en « fantôme » quelques secondes. **Demande à la tour** : pendant ce temps, couper les collisions entre voitures de l'IA pour elle. Une voiture qui ne trouve plus de chemin est retirée par la population.

**Test** `circulation_10_minutes_sans_collision` : Centro, 140 piétons et 60 voitures, 10 minutes. Résultat : 0 choc voiture/voiture, 0 voiture/piéton, aucune voiture bloquée plus de 2 minutes (attente maximum 45 s), environ 3 sorties d'interblocage.

## Perception (étape 4)

Chaque piéton a un **esprit** (`mind.h`) : personnalité (courage, agressivité, curiosité, civisme, nervosité, sociabilité), émotions (peur, colère, curiosité, stress), **mémoire de 8 souvenirs** qui s'effacent, et le **signalement de Luca** s'il a été témoin.

- **Vue** : cône de 120° (net) et 200° (vision du coin de l'œil, moins bonne), portée 45 m réduite la nuit dans le noir (jusqu'à 35 %) et par le brouillard, murs (rayon du jeu). On remarque Luca plus vite s'il court, a une arme, vise, ou est en voiture ; moins vite s'il est accroupi. Quelqu'un collé derrière soi est senti.
- **Ouïe** : coup de feu 130 m, explosion 220 m, cri 35 m, klaxon 45 m, accident 40 m, coup de poing 12 m... Au-delà de la moitié de la portée, un mur étouffe le son. Un son entendu sans être vu donne une **position approximative**.
- **Mémoire** : un souvenir normal s'efface en 60 s, un danger en 3 min, le signalement de Luca en 10 min. Un PNJ garde la **dernière position où il a vu** Luca, pas la vraie.
- **Ressenti direct** : bousculade (la colère monte à chaque fois), coup, balle, voiture, arme pointée, voiture volée : réaction immédiate.
- **Témoins** : un PNJ qui voit Luca commettre un crime retient sa tenue (`outfitId`), sa voiture (`vehicleLookId`), le crime, le lieu et l'heure ; avec une cagoule (`masked`), le signalement ne vaut presque rien.
- Chaque PNJ réfléchit 4 fois par seconde au calme, 10 fois en alerte, 1 fois loin de Luca, à des moments décalés.

## Décision (étape 5)

IA **par utilité** (`decision.h`, réglée dans `assets/ai/decisions.json`). À chaque réflexion, le PNJ note 14 actions : vie normale, rester là, **fuir**, **se cacher** (porte la plus proche qui ne rapproche pas du danger), **se recroqueviller**, **lever les mains**, **appeler la police**, **filmer**, **aller voir**, **regarder**, **insulter**, **pousser**, **se battre**, **aider un blessé**.

Chaque action a des « considérations » : une entrée (peur, colère, courage, agressivité, civisme, menace proche, menace armée, braqué, attaqué, bousculé, témoin, blessé proche, événement intéressant, nuit, panique de la foule...) passée dans une courbe. Note = poids × produit des courbes. Tout se règle dans le JSON sans recompiler.

- **Pas d'hésitation** : l'action en cours a un bonus (inertie 0,15) et une durée minimale ; seule une action 1,6 fois meilleure l'interrompt, ou un coup reçu (réaction immédiate). Test : peur qui oscille autour du seuil pendant 20 s, au plus 4 changements.
- **Panique contagieuse** : voir ses voisins fuir fait monter la peur (selon la nervosité).
- **Le jeu reçoit** : l'animation (`PedAgent::anim`, 43 animations), où regarder (`lookAt`), une réplique à dire (`bark` : cri, insulte, menace, au secours, appel police, douleur, supplication...), et les coups que le PNJ donne (`drainOutgoing` : bousculades et coups de poing visant Luca ou un autre PNJ).
- **Appels à la police** : `policeReports()` (témoin, lieu, signalement) pour l'étape 8.
- **Explication** : `explainPed(i)` donne les émotions, le caractère, ce qu'il perçoit, ses souvenirs et les 5 meilleures notes (image `ai/images/etape-5-pourquoi.jpg`).

Tests : coup de feu (presque tous fuient ou se cachent), braquage (le peureux lève les mains, le courageux fuit), bousculades répétées (insulte puis pousse ou se bat, et le jeu reçoit les coups), coup de poing (le costaud riposte, le timide fuit), témoin (appelle la police), accident (un passant civique vient aider), hésitation.

## Vie en ville (étape 6)

La population (`population.h`, réglée dans `assets/ai/population.json`) s'active avec `AiConfig::population.enabled = true` : l'IA crée alors seule les passants et le trafic autour de Luca.

- **10 types de passants** : employé, étudiant, retraité, touriste, commerçant, livreur, joggeur, vendeur de rue, fêtard, dealer. Chacun a sa vitesse, son caractère, ses quartiers préférés et un **emploi du temps** par tranche horaire.
- **19 activités** : travail, école, maison, hôtel (il entre et disparaît quand personne ne regarde), café, déjeuner, terrasse (souvent assis), courses, bar, fête, balade, marche, banc, visite (il prend des photos), devant sa boutique, livraison, jogging, vente de rue, deal (dans les ruelles, la nuit).
- **Météo** : sous la pluie, moitié moins de monde, parapluies, moins de terrasses et de balades ; pas de joggeurs sous la pluie ou la neige.
- **Densité** heure par heure (piétons et voitures), multipliée par la zone (Centro animé, collines calmes) et la météo.
- **Groupes et couples** qui marchent côte à côte et discutent quand le meneur s'arrête.
- **Apparition** entre 55 et 140 m de Luca (voitures 80 à 200 m), **disparition** au-delà de 175 m (voitures 260 m), **jamais dans le champ de la caméra** (marge d'un pas autour du point d'apparition).
- **Niveau de détail** : les 40 piétons et 25 voitures les plus proches sont simulés en détail ; au-delà, ils réfléchissent une fois par seconde.

Test `une_journee_de_jeu_complete` : 48 minutes réelles (une journée de jeu), Luca qui se promène dans Centro. Résultat : environ 920 apparitions de piétons et 840 de voitures, **aucune vue par la caméra**, aucun blocage ni plantage, de 5 passants à 3h jusqu'à 68 à 18h, des fêtards et dealers la nuit, et moins de 0,25 ms par image sur le Mac.

## Réactions (étape 7)

En plus des réactions des passants de l'étape 5 (fuir, se cacher, appeler la police, filmer, aider, insulter, pousser, se battre) :

- **Klaxon** : une voiture bloquée (pas par un feu rouge) klaxonne, plus vite si le conducteur est agressif. Les piétons et conducteurs proches l'entendent.
- **Dépassement** : une voiture en double file ou abandonnée est doublée par la voie d'en face, seulement si celle-ci est libre.
- **Coups de feu au volant** : le conducteur a peur ; il fonce dans la direction opposée (vitesse +50 %, il grille les feux), ou, s'il est coincé tout près, il **abandonne sa voiture** et s'enfuit à pied.
- **Accrochage** (`VehicleHit` sur une voiture) : le conducteur agressif et courageux **sort de sa voiture** et vient se battre ou insulter ; le timide klaxonne et repart.
- **Vol de voiture** (`VehicleJacked`) : le conducteur est éjecté (animation de chute), il fuit ou se bat, et c'est un témoin qui retient la tenue de Luca. La voiture sort de l'IA : le jeu la prend.
- **Plongeon** : quand Luca fonce en voiture sur des piétons qui le voient venir, ils plongent sur le côté, puis ont peur ou s'énervent.
- **Bousculade** : le timide s'excuse, le râleur proteste, le passant trébuche.
- **Reconnaissance** : un témoin qui revoit Luca avec la **même tenue** (ou la même voiture) le reconnaît, a peur et rappelle la police avec la nouvelle position. Avec une autre tenue, il ne le reconnaît pas.

Nouvelles animations pour le jeu : `dive` (plongeon), `exit_car` (sortir de voiture). Sortie pour le jeu : `CarAgent::horn` (klaxon en cours), `parked` (voiture abandonnée), `driver` (id du conducteur sorti).

## Police et clans (étape 8)

**Niveau de recherche** (`wanted()`, réglé dans `assets/ai/police.json`) : chaque crime donne des points (coup de poing 1,5, voiture volée 2,5, coup de feu 3, blessé 4,5, mort 6, policier attaqué 4, policier tué 8), multipliés par 1,2 si un policier le voit et 0,7 si un témoin l'appelle. Seuils : 1, 3, 6, 10, 15 points pour 1 à 5 étoiles. **Un même crime ne compte qu'une fois**, même avec dix témoins.

- **Dernière position connue** et **zone de recherche** (cercle qui grandit de 2,5 m/s, pour la minicarte : `wanted().lkp` et `searchRadius`).
- **Voitures de police** : 1 à 5 selon le niveau, qui arrivent hors de la vue avec sirène, grillent les feux, recalculent leur trajet, puis **les agents descendent** près de Luca. Renforts quand des unités tombent.
- **Barrages** dès 3 étoiles : deux voitures en travers de la route et deux agents, sur les routes à 160 m autour de la dernière position (`roadblocks()`).
- **Reconnaissance** : la police connaît le signalement donné par les témoins. **Changer de tenue sans être vu** fait passer Luca inaperçu ; avec la même tenue (ou la même voiture), il est repéré.
- **Semer la police** : il faut rester hors de vue pendant que des agents fouillent la zone (25 s à 1 étoile, jusqu'à 80 s à 5). La nuit et le brouillard réduisent ce temps de 25 %.
- **Arrestation** à 1-2 étoiles si Luca est désarmé : les agents viennent jusqu'à lui en le braquant ; s'il reste immobile 1,5 s, le jeu reçoit l'événement `Custom` n° 1 (« Luca arrêté »). **À 1-2 étoiles, la police ne tire jamais sur un Luca désarmé.**

**Combat** (`combat.h`, réglé dans `assets/ai/combat.json`) :

- **Couvertures** : 43 000 points calculés dans le graphe (le long des faces de murs, près des coins) + les **voitures arrêtées**. Chaque abri est vérifié par un rayon : la menace ne doit pas le voir. On se **penche** (ou on se relève au-dessus du capot) pour tirer, puis on se recache.
- **Actions** : traîner, avertir, tenir, patrouiller, chercher, poursuivre, se mettre à couvert, tirer à couvert, tirer, avancer, **contourner**, **se replier** (santé basse), recharger, arrêter, suivre, frapper, se rendre.
- **Précision équitable** : au plus 2 tireurs à la fois pour les clans (+1 à 3 pour la police selon les étoiles), chacun son tour (3 s) ; la visée met 1,4 s à être précise ; moins de chances si Luca court (×0,55) ou s'accroupit (×0,6) ; **priorité aux tireurs visibles à l'écran**, et ceux qui sont hors écran touchent 4 fois moins (pas de balle dans le dos sans prévenir). Test : 1 touche hors écran sur 36.
- **Équipes** : radio (un équipier voit Luca, tous savent où il est), un équipier contourne pendant qu'un autre tire.
- **Le jeu reçoit** chaque tir : `Gunshot` avec `target` (Luca ou un PNJ), `custom` = 1 si touché, `strength` = dégâts.
- **Clans** : Ferrante (Centro, Colline), Varrone (Porto), hommes d'Enzo (Carvelli). Relations entre eux et avec Luca dans le JSON, modifiables par les missions (`setRelation`). Avec `gangsEnabled`, de petites bandes traînent devant les bars et entrepôts de leur quartier (plus la nuit) : si Luca s'approche alors qu'ils ne l'aiment pas, ils l'**avertissent** puis attaquent ; les clans ennemis se battent entre eux.
- **Alliés** (`CombatRole::Ally`) : suivent Luca et tirent sur ses ennemis. **Poursuivants** et **gardes** pour les missions.

Tests : témoin → étoile → police → arrestation ; barrages puis police semée ; changement de tenue ; fusillade (à couvert, 2 tireurs max, ni injouable ni inoffensif, abris vraiment cachés) ; pas de balle dans le dos ; guerre des clans ; allié.

## Conduite avancée (étape 9)

Réglée dans `assets/ai/conduite.json`.

- **7 styles de conduite** : prudent, normal, pressé, taxi, police, mafieux, fuite (vitesse, accélération, freinage, distance de sécurité, patience avant de klaxonner, feux grillés ou non, envie de changer de voie). Le trafic est un mélange : 22 % prudents, 55 % normaux, 15 % pressés, 8 % taxis. `setDriveStyle(voiture, "presse")`.
- **Sirène** : une voiture qui entend une sirène derrière elle se serre à droite et ralentit ; la police double par le milieu.
- **Poursuite** (`carChase`) : par les rues tant que la cible est loin ou cachée (trajet recalculé toutes les 1,2 s vers sa position prévue), puis **conduite libre** à moins de 40 m (braquage réaliste, freinage devant les murs, les voitures et les piétons), et **percussion** de l'arrière de la cible (manœuvre de blocage) si demandé. La police poursuit Luca ainsi quand il est en voiture et en vue (percussion dès 3 étoiles). Test : de 59 m à moins d'1 m.
- **Fuite** (`carFlee`) : style « fuite », nouveau trajet toujours à l'opposé du poursuivant. Test : l'écart passe de 34 m à 213 m.
- **Se dégager** : bloquée plus de 10 s derrière un obstacle qui ne bougera pas (rue barrée, voiture abandonnée), la voiture fait marche arrière et demi-tour en plusieurs manœuvres, puis repart par un autre chemin qui évite la rue bloquée. Si la manœuvre s'éternise et que personne ne regarde, la voiture est retournée d'un coup.

## Outils (étape 10)

- **Rejeu** (`replay.h`) : `RecordingView` s'intercale entre le WorldView du jeu et l'IA et enregistre, image par image, Luca, la météo, l'heure et les événements ; `Recording::save` écrit un fichier `.mair`. `ReplayView` rejoue ce fichier : avec la même graine, l'IA refait **exactement** la même partie (test : même empreinte `stateHash()` après 900 images). Idéal pour reproduire un bug vu sur la Switch.
- **Déterminisme** : même graine et mêmes entrées, même résultat (test sur 40 s avec population, clans, coup de poing et coup de feu).
- **Explication** : `explainPed(i)` (émotions, caractère, perception, souvenirs, combat, 5 meilleures notes) et `describeCar(i)` (mode, raison d'arrêt, style, émotions du conducteur). À brancher sur le menu de debug.
- **Test de charge** : 256 piétons, 140 voitures et une fusillade pendant 60 s.
- **Rapport de performances** : `ai_demo 10` écrit `ai/out/rapport-performances.txt` et l'image `ai/images/etape-10.jpg`.

**Mesures (Mac M5)** : 0,085 ms par image en moyenne, 0,13 ms au 99e centile, 0,17 ms au pire. Estimation Switch (×10, prudente) : **0,85 ms en moyenne, 1,3 ms au 99e centile, 1,7 ms au pire**, pour un budget de 1,5 ms et 3 ms. **Mémoire : 4,7 Mo** (graphe 3,1 Mo + IA 1,7 Mo) pour un budget de 24 Mo. Le coefficient ×10 doit être vérifié sur la vraie console.

## Réglages

Tout est dans `assets/ai/` :

| Fichier | Ce qu'on y règle |
| --- | --- |
| `graphe_regles.json` | Zones, voies et vitesses par type de rue, feux, proportion de lieux par zone |
| `population.json` | Types de passants, emplois du temps, activités, densité par heure, zone et météo, distances d'apparition |
| `police.json` | Points par crime, seuils d'étoiles, unités, barrages, temps pour semer, précision par niveau |
| `combat.json` | Clans, relations, territoires, armes, règles de tir équitable, couvertures |
| `conduite.json` | Styles de conduite, mélange du trafic, poursuite, sirène, dégagement |
| `decisions.json` | Les 14 actions des passants : poids, durée minimale, recharge, considérations |
| `perception.json` | Portée et angles de vue, portée de chaque bruit, durée des souvenirs, fréquence de réflexion |

## Limites connues

- **Jamais lancée dans le vrai jeu** : le rendu ne tourne pas sur le Mac. Tout est testé dans un faux monde (`DemoWorld`) qui ignore le relief, les ponts et les voitures pour les rayons. Les animations, les sons et les répliques sont des noms : le jeu doit les fournir.
- Pas de CMake sur le Mac : `ai/CMakeLists.txt` n'a pas encore été essayé. À lancer une fois sur la tour.
- Les temps Switch sont **estimés** (×10 par rapport au Mac) : à mesurer sur la Switch Lite.
- La carte ne dit pas le sens des rues : les doubles chaussées sont devinées. Quelques carrefours aux tracés qui se chevauchent peuvent encore bloquer deux voitures ; elles en sortent en « fantôme » (voir demandes à la tour).
- Pas de passagers dans les voitures du trafic, pas de bus ni de tram, pas de piétons qui montent dans une voiture (sauf les policiers).
- Pas d'hélicoptère de police. Les alliés ne montent pas encore en voiture avec Luca.
- La conduite libre (fin de poursuite, demi-tour) ne connaît que les murs et les autres agents : la physique Jolt du jeu doit gérer les vrais chocs.

## Demandes à la tour

1. **Compiler une fois** `ai/` avec CMake (`cmake -S ai -B ai/build`, puis `ctest`) : le Mac n'a pas CMake, ce fichier n'a jamais été lancé.
2. Écrire le vrai `WorldView` du jeu : rayons Jolt, hauteur du sol, lumière (soleil + lampadaires), caméra, météo, et pousser dans la file les événements (tirs de Luca, coups, bousculades, chocs de voiture, vols de voiture, arme pointée).
3. Pendant qu'une voiture de l'IA a `ghostTimer > 0`, couper ses collisions avec les autres voitures de l'IA.
4. Pour les tirs de l'IA (`Gunshot` dans `drainOutgoing`) : appliquer les dégâts à Luca si `custom == 1` (ou refaire le rayon côté physique), jouer le son et l'éclair.
5. Pour l'arrestation (`Custom` n° 1) : cinématique ou écran « Arrêté », puis `clearWanted()`.
6. Ajouter `add_subdirectory(ai)` dans le `CMakeLists.txt` de la racine (avec `MAI_BUILD_TOOLS OFF` pour la Switch) et relier `milara_ai` à `milara`, quand on branchera l'IA.
7. Animations à prévoir (noms dans `pedAnimName`) : marche, course, sprint, attente, assis, téléphone, discussion, cigarette, boire, manger, lire, achats, filmer, signe de la main, parapluie, porter, jogging, vendre, regarder autour, montrer du doigt, se disputer, insulter, pousser, coup de poing, parer, trébucher, tomber, se relever, se recroqueviller, mains en l'air, se cacher, appeler, viser, tirer, recharger, à couvert, blessé, mort, aider, encourager, plongeon, sortir de voiture.
8. Répliques de voix à prévoir (`barkName`) : cri, insulte, menace, au secours, appel police, douleur, surprise, excuse, supplication, plainte, encouragement, avertissement.
9. Mesurer sur la Switch Lite le temps de `AiWorld::update` (profileur intégré : `ai.profiler()`) pour remplacer l'estimation ×10.
