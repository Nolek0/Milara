# Milara — Scénario

Nov 30, 2026 · @Yrn

## Pitch et personnages

Luca Moretti, 24 ans, chauffeur de la famille Ferrante, est accusé du meurtre de son patron. Pour s'en sortir, il doit trouver le traître, mais chaque réponse cache un mensonge plus gros. Ton sérieux de film de mafia, environ 2h30, un prologue et 5 chapitres.

**La ville : Milara**, inspirée du tracé de Milan, avec 4 zones qui s'ouvrent au fil de l'histoire :

- **Centro** : la cathédrale, les galeries, les beaux quartiers des Ferrante.
- **I Canali** : les canaux, les bars et les ateliers (le garage de Marco).
- **Porto Varrone** : la zone industrielle et le port du clan rival.
- **Le Colline** : les villas sur les hauteurs, pour le final.

| Personnage | Rôle | Ce qu'on croit | Ce qui est vrai |
| --- | --- | --- | --- |
| Luca Moretti | Héros, chauffeur | Simple chauffeur loyal | Choisi exprès par le Don, à cause de son père |
| Don Aurelio Ferrante | Patron de la famille | Mort dans le prologue | Vivant, il a monté sa propre mort |
| Sofia Ferrante | Fille du Don, amie d'enfance de Luca | L'alliée de Luca | Elle veut prendre la place de son père |
| Enzo Carvelli | Bras droit du Don, mentor de Luca | Protège Luca en secret | Le bras armé de la trahison |
| Marco Rinaldi | Meilleur ami, mécano | Innocent | A vendu l'itinéraire, sous la menace |
| Dante Varrone | Chef du clan rival | Le commanditaire | Piégé lui aussi |
| Commissaire Giulia Sarti | Flic qui traque Luca | Ennemie | La seule honnête de l'histoire |

## Jour, nuit et météo

Milara vit en continu : une journée de jeu dure 48 minutes réelles, et la météo change toute seule selon la saison. Certaines missions de l'histoire imposent leur heure et leur météo, comme le prologue sous la pluie de nuit.

| Météo | Quand | Effet en jeu | Effet visuel |
| --- | --- | --- | --- |
| Soleil | Toute l'année, surtout l'été | Normal | Ombres nettes, lumière dorée le soir |
| Nuageux | Toute l'année | Normal | Lumière douce, ciel gris |
| Pluie | Automne, printemps | Routes glissantes, moins de passants | Gouttes, routes mouillées qui reflètent les néons |
| Orage | Fin d'été | Routes très glissantes, coupures de courant dans un quartier | Éclairs, tonnerre, ciel violet |
| Brouillard | Hiver, tôt le matin | Vue réduite, plus facile de semer la police | Brume épaisse sur les canaux |
| Neige | Hiver | Très glissant, voitures plus lentes | Flocons, toits et trottoirs blancs |

**Jour et nuit** : le soir, les lampadaires et les enseignes s'allument. La nuit, il y a moins de trafic, plus de dealers dans les ruelles et des patrouilles de police plus agressives. Certaines annexes n'existent que la nuit (courses de rue) ou le jour (livraisons).

**Sur Switch** : la pluie, la neige et le brouillard sont des effets légers (particules et brouillard en shader). Les reflets des routes mouillées sont simulés, et on réduit les effets si les FPS tombent sous 30.

## Interface en mission

Le jeu n'a aucun tutoriel séparé : chaque mission guide le joueur avec des objectifs courts.

- **Objectif en bas de l'écran** : une phrase courte qui change à chaque étape (« Monte dans la voiture », « Va chez Marco », « Élimine les gardes »), avec les mots-clés en couleur.
- **Point sur la carte** : un marqueur sur la minicarte et la grande carte, avec un tracé GPS en voiture.
- **Marqueurs dans le monde** : un cercle au sol pour les lieux à atteindre, une icône au-dessus des voitures et des persos à rejoindre.
- **Sous-titres** : les dialogues s'affichent au-dessus de l'objectif, pour suivre même en conduisant.
- **Aides aux touches** : une petite bulle en haut à gauche, seulement la première fois qu'une action apparaît (« Maintiens ZL pour viser »).

## Le téléphone de Luca

Luca a un smartphone qu'on sort avec la **flèche du haut** : il apparaît en bas à droite de l'écran sans mettre le jeu en pause. On navigue avec les flèches, A pour ouvrir, B pour revenir. Il vibre et sonne quand quelqu'un appelle ou écrit, et on décroche avec la flèche du haut.

| App | À quoi elle sert |
| --- | --- |
| Contatti | Appeler les persos : Marco pour une voiture, Sofia pour l'histoire, un taxi, un mécano |
| Messaggi | SMS des persos, départ des missions et indices de l'histoire |
| Lavori | Liste des missions annexes disponibles, avec leur point sur la carte |
| Mappa | Grande carte, choix d'un point GPS |
| Foto | Appareil photo et mode selfie, plus une galerie |
| Banca | Argent, revenus des propriétés, achats |
| Autosalone | Acheter des voitures, livrées au garage |
| Garage | Les voitures de Luca, livrées sur demande |
| Meteo | Prévisions de la météo à Milara |
| Notizie | Le journal de la ville, qui réagit à ce que fait Luca |
| Impostazioni | Sonnerie, fond d'écran, mode silencieux |

**Pour l'histoire** : le téléphone sert aussi aux plot twists. Par exemple, le twist 1 se découvre en fouillant les messages du portable du Don. Le téléphone a sa propre marque inventée et son interface à nous, dans un style italien épuré.

**Toutes les apps sont utilisables** : aucune fausse app ni écran décoratif. Chaque app a une vraie action dans le jeu (appeler, acheter, se faire livrer une voiture, lancer une mission, changer la sonnerie…).

### Rencontres et nouveaux contacts

Le répertoire commence presque vide et se remplit en jouant. Après une mission ou une rencontre, une notification **« Nouveau contact : Marco »** s'affiche en bas à droite avec la photo du perso. Environ 25 contacts sont à débloquer : les persos de l'histoire, ceux des missions annexes, des mécanos, des vendeurs, des informateurs. Chaque contact propose ses propres services quand on l'appelle.

### Comment démarrent les missions

Les missions démarrent de façons variées pour ne pas lasser :

- **Marqueur sur la carte** : une lettre ou une icône indique où aller. On s'y rend quand on veut et la mission se lance en entrant dans le cercle. C'est le cas le plus courant.
- **Enchaînement direct** : la fin d'une mission enchaîne sur la suivante en cinématique, pour les moments intenses de l'histoire.
- **Rencontre dans la rue** : un perso interpelle Luca en passant, surtout pour les annexes et les « inconnus de Milara ».
- **Événement surprise** : une embuscade ou une poursuite se déclenche en traversant un quartier.
- **SMS** : un message donne un lieu et une heure.
- **Appel** : utilisé de temps en temps, quand un perso a besoin de Luca tout de suite.

Exemple de départ par appel :

1. Le téléphone sonne : **Marco appelle**.
2. Marco : « Salut, viens chez moi, j'ai besoin de toi. »
3. L'objectif s'affiche en bas : **« Va chez Marco »**, avec un point sur la carte et le tracé GPS.
4. Arrivé sur place, la cinématique de la mission se lance.

Certains persos écrivent par SMS au lieu d'appeler, et un appel ignoré se transforme en message vocal.

### Acheter des voitures

L'app **Autosalone** permet d'acheter des voitures, livrées ensuite au garage de Luca. Les modèles et les marques sont inventés. Les prix montent avec la progression, et les plus chères se débloquent tard dans l'histoire.

| Gamme | Exemples (inventés) | Prix en jeu | Déblocage |
| --- | --- | --- | --- |
| Citadines | Petite italienne, scooter | 5 000 à 15 000 € | Chapitre 1 |
| Berlines | Berline familiale, break | 20 000 à 45 000 € | Chapitre 2 |
| Sportives | Coupé sport, cabriolet | 60 000 à 150 000 € | Chapitre 3 |
| Luxe | Grande berline de mafieux, SUV blindé | 200 000 à 500 000 € | Chapitre 4 |
| Supercars | Supercar italienne, édition limitée | 800 000 à 2 000 000 € | Après la fin |

## Prologue — « La dernière course » (15 min)

Pas de tutoriel : le joueur apprend en jouant, guidé par les objectifs affichés en bas de l'écran. Le prologue se termine sur l'accusation de Luca.

- **Cinématique d'ouverture** : nuit de pluie sur la villa Ferrante, dans Centro. Grand dîner de paix : le Don reçoit Dante Varrone « pour enterrer la guerre ». Luca, en costume de chauffeur, observe depuis la cuisine.
- **Mission 0, « La maison »** : objectifs successifs « Apporte le plateau au salon », « Descends à la cave », « Sors la voiture du garage ». Les dialogues présentent Sofia, Enzo et Marco. Enzo s'éclipse « pour passer un coup de fil ».
- **Le guet-apens** : coupure de courant, des tireurs cagoulés entrent dans la villa. Objectifs « Mets-toi à couvert », puis « Rejoins le jardin ». Fusillade de pièce en pièce. Le Don s'effondre, touché, et les Varrone s'enfuient.
- **Fuite** : « Monte dans la voiture », puis « Sème les tireurs » dans les rues sous la pluie.
- **Cinématique de fin** : le lendemain, la télé annonce la mort du Don et montre la photo de Luca, retrouvé sur l'arme du crime. Il est recherché par la police **et** par sa propre famille.

## Les 5 chapitres

Chaque chapitre dure 25 à 30 min, compte 2 à 3 missions et se termine sur un plot twist en cinématique.

### Chapitre 1 — « Sans famille » (I Canali)

1. **Planque** : semer la police jusqu'au garage de Marco, qui le cache.
2. **Le téléphone** : récupérer le portable du Don dans la voiture saisie par la police, à la fourrière.
3. **Le message** : Sofia le contacte en secret. Elle croit à son innocence et lui donne rendez-vous.

**Twist 1** : le portable du Don montre que l'itinéraire du rendez-vous a fuité depuis le téléphone de **Marco**. Son meilleur ami l'a vendu. Marco avoue : les Varrone menaçaient sa sœur.

### Chapitre 2 — « Le port » (Porto Varrone)

1. **Infiltration** : entrer de nuit dans les entrepôts Varrone en camion de livraison.
2. **L'interrogatoire** : capturer un des tireurs du guet-apens et le faire parler.
3. **La course-poursuite** : fuir le port avec les Varrone et la police aux trousses.

**Twist 2** : le tireur n'est pas un Varrone. C'est un homme d'**Enzo**, déguisé. Dante Varrone a lui aussi été piégé : on voulait déclencher une guerre entre les deux clans.

### Chapitre 3 — « Le mentor » (Centro)

1. **Filature** : suivre Enzo dans Centro sans se faire repérer.
2. **Le coffre** : cambrioler son bureau pendant une soirée à la galerie.
3. **Face-à-face** : Enzo coince Luca sur les toits de la cathédrale. Combat, puis Enzo s'enfuit.

**Twist 3** : dans le coffre, une vidéo récente montre le **Don vivant**. Il a monté sa propre mort pour démasquer le traître et s'est servi de Luca comme appât.

### Chapitre 4 — « Le sang des Ferrante » (Le Colline)

1. **L'alliance** : la commissaire Sarti propose un deal à Luca : des preuves contre sa protection.
2. **La planque du Don** : retrouver la villa cachée dans les collines.
3. **Le siège** : les hommes d'Enzo attaquent la villa. Luca doit défendre le Don.

**Twist 4** : Enzo, mourant, révèle qu'il n'était qu'un exécutant. La tête de la trahison, c'est **Sofia** : elle voulait éliminer son père et prendre la famille.

### Chapitre 5 — « La dernière course » (toute la ville)

1. **La chasse** : Sofia s'enfuit avec l'argent de la famille. Grande poursuite à travers les 4 zones.
2. **La confrontation** : dans la villa Ferrante, là où tout a commencé, Luca retrouve Sofia et le Don.

**Twist final** : le Don avoue pourquoi il a choisi Luca comme appât. Il y a 15 ans, le père de Luca l'a trahi, et c'est le Don qui l'a fait disparaître. Luca n'a jamais été un membre de la famille : il a toujours été jetable.

## Durée de jeu

L'histoire principale et les missions annexes sont séparées : on peut finir l'histoire sans faire une seule annexe.

| Objectif | Contenu | Durée estimée |
| --- | --- | --- |
| Histoire principale | Prologue + 5 chapitres (13 missions) | 2h30 |
| Histoire + quelques annexes | Histoire + annexes au choix | 4 h |
| 100 % | Tout : histoire, 60 annexes, 3 fins, 20 cascades, 50 cartes | 7 à 8 h |

Sur la carte et dans le menu, les missions principales ont une icône **rouge** et les annexes une icône **bleue**. Le menu pause affiche un compteur de progression en pourcentage.

## Missions annexes

Environ 60 activités annexes ajoutent 3 à 4 h de jeu, ce qui porte le total à 6-7 h pour tout finir. Elles se débloquent au fil des chapitres et réutilisent les mêmes systèmes que l'histoire (conduite, tir, dialogues), donc chaque nouvelle mission coûte peu à créer.

| Activité | Nombre | Déblocage | Principe | Récompense |
| --- | --- | --- | --- | --- |
| Courses VIP | 10 | Prologue | Luca reprend son job de chauffeur : clients pressés, chrono, conduite sans accroc | Argent, réputation |
| La liste de Marco | 12 voitures | Chapitre 1 | Voler des voitures précises dans la ville et les livrer intactes au garage | Garage débloqué, tuning |
| Courses de rue | 8 | Chapitre 1 | Courses de nuit le long des canaux et sur le port | Voitures rares |
| Les inconnus de Milara | 6 histoires (3 missions chacune) | Chapitres 1 à 4 | Persos bizarres avec leur mini-histoire : une vieille comtesse, un prêtre qui cache un tripot, un DJ endetté… | Bonus et fins cachées |
| Dettes du Gatto Nero | 8 | Chapitre 2 | Récupérer de l'argent pour le patron d'un bar des canaux | Argent |
| Informateur de Sarti | 5 | Chapitre 4 | Petits services pour la commissaire, qui baissent ton niveau de recherche | Moins de police |
| Petits casses | 4 | Chapitre 3 | Repérage, équipe et plan, comme des mini-braquages | Gros argent |
| Livraisons en scooter | 10 niveaux | Chapitre 1 | Livrer des pizzas dans les ruelles avant la fin du chrono | Scooter custom |
| Propriétés à acheter | 6 | Chapitre 2 | Pizzeria, garage, club, parking… qui rapportent de l'argent chaque jour du jeu | Revenus |
| Cascades | 20 sauts | Dès le début | Sauts spéciaux cachés dans la ville | Succès |
| Collectibles | 50 cartes de tarot | Dès le début | Cartes cachées partout à Milara | Tout trouver débloque un secret sur le père de Luca |

**Conseil de prod** : on code d'abord le système de missions générique pendant l'histoire principale, puis on ajoute les annexes par lots. On peut sortir une première version avec la moitié des annexes, puis compléter.

## Fins et prochaines étapes

Le joueur choisit la fin dans la dernière scène, sur le port, avec 3 options :

| Fin | Choix de Luca | Résultat |
| --- | --- | --- |
| « Le nouveau Don » | Il élimine le Don et Sofia | Luca prend la famille, mais finit seul |
| « La loi » | Il livre les deux à Sarti | Les Ferrante tombent, Luca quitte Milara libre |
| « Le sang » | Il laisse partir Sofia et affronte le Don | Il venge son père, Sofia disparaît avec l'argent |

**Après la fin** : un générique, puis l'écran « Fin — Milara reste ouverte ». Le joueur revient dans la ville en jeu libre, garde son argent, ses voitures et ses propriétés, et peut terminer toutes les annexes. Depuis le menu, il peut rejouer la dernière mission pour voir les autres fins.

**Bilan** : 13 missions, environ 15 cinématiques (dont 5 twists) et 3 fins, pour à peu près 2h30 de jeu.

**Prochaines étapes**

- [ ] Valider l'histoire et les noms
- [ ] Écrire les dialogues du prologue (script pour les doublages)
- [ ] Dessiner la carte de Milara à partir d'OpenStreetMap
- [ ] Lancer le prototype : un perso qui marche dans Centro, sur la Switch
