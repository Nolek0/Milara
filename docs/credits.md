# Crédits et licences

| Élément | Version | Licence | Source |
| --- | --- | --- | --- |
| SDL2 | 2.28.5 | zlib | https://github.com/libsdl-org/SDL |
| glad | 0.1.36 | MIT | https://github.com/Dav1dde/glad |
| Dear ImGui | 1.91.5 | MIT | https://github.com/ocornut/imgui |
| nlohmann/json | 3.11.3 | MIT | https://github.com/nlohmann/json |
| Jolt Physics | 5.7.0 | MIT | https://github.com/jrouwe/JoltPhysics |
| GLM | 1.0.1 | MIT | https://github.com/g-truc/glm |
| Photo de matière painted_plaster_wall | 1k | CC0 | https://polyhaven.com/a/painted_plaster_wall |
| Photo de matière sandstone_blocks_08 | 1k | CC0 | https://polyhaven.com/a/sandstone_blocks_08 |
| Photo de matière clay_roof_tiles_02 | 1k | CC0 | https://polyhaven.com/a/clay_roof_tiles_02 |
| Photo de matière asphalt_02 | 1k | CC0 | https://polyhaven.com/a/asphalt_02 |
| Photo de matière asphalt_04 | 1k | CC0 | https://polyhaven.com/a/asphalt_04 |
| Photo de matière concrete_pavement | 1k | CC0 | https://polyhaven.com/a/concrete_pavement |
| Photo de matière wood_cabinet_worn_long | 1k | CC0 | https://polyhaven.com/a/wood_cabinet_worn_long |
| Photo de matière beige_wall_001 | 1k | CC0 | https://polyhaven.com/a/beige_wall_001 |
| Photo de matière grass_ground | 1k | CC0 | https://polyhaven.com/a/grass_ground |
| Photo de matière bark_platanus | 1k | CC0 | https://polyhaven.com/a/bark_platanus |
| Photo de matière brick_wall_006 | 1k | CC0 | https://polyhaven.com/a/brick_wall_006 |
| Photo de matière marble_01 | 1k | CC0 | https://polyhaven.com/a/marble_01 |
| Photo de matière cobblestone_floor_08 | 1k | CC0 | https://polyhaven.com/a/cobblestone_floor_08 |
| Photo de matière concrete_wall_007 | 1k | CC0 | https://polyhaven.com/a/concrete_wall_007 |
| Photo de matière corrugated_iron_02 | 1k | CC0 | https://polyhaven.com/a/corrugated_iron_02 |
| Photo de matière cotton_jersey | 1k | CC0 | https://polyhaven.com/a/cotton_jersey |
| Photo de matière weathered_brown_planks | 1k | CC0 | https://polyhaven.com/a/weathered_brown_planks |
| Photo de matière roof_slates_02 | 1k | CC0 | https://polyhaven.com/a/roof_slates_02 |
| Photo de matière plastered_wall_04 | 1k | CC0 | https://polyhaven.com/a/plastered_wall_04 |
| Photo de matière clay_plaster | 1k | CC0 | https://polyhaven.com/a/clay_plaster |
| Photo de matière painted_metal_shutter | 1k | CC0 | https://polyhaven.com/a/painted_metal_shutter |
| Photo de matière gravel_floor_02 | 1k | CC0 | https://polyhaven.com/a/gravel_floor_02 |
| Photo de matière metal_plate_02 | 1k | CC0 | https://polyhaven.com/a/metal_plate_02 |
| Photo de matière brown_leather | 1k | CC0 | https://polyhaven.com/a/brown_leather |
| Tracé de la ville (modifié) | 30/11/2026 | ODbL, © OpenStreetMap contributors | https://www.openstreetmap.org/copyright |

## Personnages

- **MakeHuman 1.3** (maillage de base, morphologies, squelette, vêtements de base) : données CC0, https://static.makehumancommunity.org/. Luca est généré par `tools/make_perso.py` ; ses cheveux et leurs textures sont créés par le script.

## Animations

- **Mixamo (Adobe)** : mouvements convertis par `tools/make_anims.py` pour notre squelette. Les fichiers d'origine ne sont pas dans le dépôt. Conditions à relire avant toute publication : https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html

## Voix et musiques

- **Voix** : générées avec ElevenLabs (https://elevenlabs.io), modèle Eleven v4, offre gratuite, usage non commercial. Voix de la bibliothèque : Adrien (Luca), Marie (Sofia), Eliott (Marco), Steeve (Don), Ilan (Enzo), Hugo (Dante), Emilie (télé), Aurore (téléphone). Découpage : `tools/decouper.py`.
- **Musiques et bruitages** : originaux, calculés par `tools/musique.py` et `src/audio/Audio.cpp`.
- **Villa Ferrante** : d'après le dossier de niveau fourni par Yrn.

## Sons des voitures

Enregistrements de [Freesound](https://freesound.org), tous sous licence **CC0** (domaine public : aucune obligation, cités par politesse). Découpés et mixés par `tools/sons/preparer.py` ; la liste exacte est dans `tools/sons/sources.tsv`. Aucune marque n'apparaît dans le jeu.

- **Chippy569** : « 19_500_D6.wav » (freesound.org/s/162506), « 19_2500_D6.wav » (freesound.org/s/162509), « 20_6500_D6.wav » (freesound.org/s/162512), « 21_500_D6.wav » (freesound.org/s/162515), « 21_2500_D6.wav » (freesound.org/s/162518), « 21_6500_D6.wav » (freesound.org/s/162521), « 19_500_4062.wav » (freesound.org/s/162507), « 19_2500_4062.wav » (freesound.org/s/162510), « 20_6500_4062.wav » (freesound.org/s/162513), « 21_500_4062.wav » (freesound.org/s/162516), « 21_2500_4062.wav » (freesound.org/s/162519), « 21_6500_4062.wav » (freesound.org/s/162522), « 23_StartISmall_D6.wav » (freesound.org/s/162528), « 58FrontDoorNT1a.wav » (freesound.org/s/162532), « 34EBrakeNT1a.wav » (freesound.org/s/162539), « 63HornNTG2.wav » (freesound.org/s/162540), « 17_ShortSweep_D6.wav » (freesound.org/s/162501), « 17_MedSweep_D6.wav » (freesound.org/s/162504), « Acceleration Sweep - 4062.wav » (freesound.org/s/162499), « 18_MedSweep_4062.wav » (freesound.org/s/162502), « 17_ShortSweep_Distant.wav » (freesound.org/s/162500), « 17_MedSweep_Distant.wav » (freesound.org/s/162503)
- **marcelweiss** : « S63 AMG V8 Engine Revs » (freesound.org/s/505321)
- **Henaway** : « Big Block V8 Rev.mp3 » (freesound.org/s/127980)
- **overmedium** : « v8 engine rev.wav » (freesound.org/s/651534)
- **ElGeorgia** : « diesel car engine in street.wav » (freesound.org/s/332850)
- **nomerodin1** : « Diesel engine operation » (freesound.org/s/723104)
- **audible-edge** : « Chrysler LHS tire squeal 01 » (freesound.org/s/71736), « Chrysler LHS tire squeal 02 » (freesound.org/s/71737), « Chrysler LHS tire squeal 03 » (freesound.org/s/71738), « Chrysler LHS tire squeal 04 » (freesound.org/s/71739), « AE0090 handbrake turn 01 » (freesound.org/s/76804)
- **OBXJohn** : « Tires on Gravel Road 1 » (freesound.org/s/251661)
- **squareal** : « Car Driving Interior » (freesound.org/s/237374), « Car Crash » (freesound.org/s/237375)
- **BlondPanda** : « Car_Door_Closing_Dull_04 » (freesound.org/s/778421)
- **NachtmahrTV** : « Car Door open and close 3.wav » (freesound.org/s/556690)
- **UnplugTheFridge** : « Gear Shift - Park Reverse Drive » (freesound.org/s/529222)
- **kougloff** : « Vitesses.aif » (freesound.org/s/117558)
- **harrisonlace** : « MTLimpt_Metal Impact Medium Bang Resonate x17 » (freesound.org/s/798843)
- **LPA134** : « Hood Impact » (freesound.org/s/329516)
- **magnuswaker** : « Car Crash (with Glass) » (freesound.org/s/592388)
- **ElevatorFan2020** : « Hard Glass Break 2 » (freesound.org/s/861043)
- **SoundDesignForYou** : « Metal Resonant Scrape Impact » (freesound.org/s/697758)
- **craigsmith** : « S41-25 Car backfires » (freesound.org/s/675723)

## Polices

- **Inter** (Rasmus Andersson et The Inter Project Authors), licence SIL Open Font License 1.1 : https://rsms.me/inter/ — tirée du dossier de polices de Blender 4.5, graisses SemiBold et Black extraites avec fontTools (`assets/fonts/`).
