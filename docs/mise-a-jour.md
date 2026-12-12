# Mise à jour automatique

Quand on lance `milara.nro` et que la Switch est connectée à Internet, Milara regarde la dernière version publiée sur GitHub. Il télécharge **seulement les fichiers qui ont changé**, les vérifie, les installe, puis **se relance tout seul** dans la nouvelle version. Hors ligne, le jeu démarre directement.

- Une barre de progression montre les Mo et les fichiers. **B** permet de jouer sans mettre à jour.
- Si la connexion coupe, rien n'est cassé : l'ancienne version reste, et le téléchargement reprend là où il en était au lancement suivant.
- Chaque fichier est vérifié par son empreinte SHA-256 avant de remplacer l'ancien.
- Seul le dossier `switch/Milara` de la carte est touché. Les fichiers de données retirés d'une version sont effacés, comme avec `tools/installer.py`.
- Ça ne marche que pour le `.nro`. Dans un futur `.nsp`, les données sont dans le jeu et la mise à jour est coupée.
- Pour la couper : `"actif": false` dans `assets/config/mise-a-jour.json`.

## Première installation (une seule fois)

Le dépôt GitHub est **public** : la Switch télécharge sans clé.

1. Télécharge `Milara-0.11.1-Switch.zip` (ou plus récent) et dézippe-le.
2. Copie le dossier `switch` à la racine de la carte SD avec **DBI**, comme d'habitude (accepte de remplacer).

C'est tout. Ensuite, plus besoin de toucher la carte SD.

### Si le dépôt redevient privé

Il faudra alors une **clé GitHub en lecture seule** sur la carte :
1. Sur github.com : photo de profil → **Settings** → **Developer settings** → **Personal access tokens** → **Fine-grained tokens** → **Generate new token**. Dépôt `Milara` seulement, **Contents** : *Read-only*. Copie la clé (`github_pat_…`).
2. `python3 tools/cle_github.py --vers DOSSIER` : DOSSIER est le dossier dézippé qui contient `switch`. Colle la clé quand c'est demandé.
3. Copie le dossier `switch` avec DBI.

La clé ne va jamais dans le dépôt ni dans une version publiée. Quand elle expire, le jeu affiche « La clé GitHub est refusée ».

## Publier une nouvelle version

Depuis la tour (ou le Mac, si les données y sont) :

1. `tools/switch.sh` : compile le `.nro` sur GitHub et le télécharge dans `build/switch-pack`.
2. `python tools/installer.py --dossier` : prépare `build/carte-sd` (le `.nro` et toutes les données).
3. `python tools/publier.py 0.12.0 --titre "Milara 0.12.0 : ..." --notes notes.md`

`publier.py` crée la pré-version `v0.12.0` et y envoie :
- les fichiers nouveaux, collés bout à bout dans un ou plusieurs paquets `p-<empreinte>`, de 1,5 Go au plus. GitHub limite une version à 1 000 fichiers, et le jeu en a plus de 8 000. Les fichiers inchangés sont repris des paquets des anciennes versions, donc une petite mise à jour s'envoie vite ;
- le zip habituel `Milara-0.12.0-Switch.zip`, pour une installation à la main ;
- en dernier, `milara-maj.json` : la liste lue par la Switch. Tant qu'elle n'est pas là, la Switch ignore cette version.

Si l'envoi est coupé, relance la même commande : elle reprend. **Ne supprime pas les anciennes versions sur GitHub** : elles gardent les fichiers inchangés. Si tu en supprimes une, republie une version pour que les fichiers soient renvoyés.

## Essayer sans Switch

```
tools/essai-maj/essai.sh
```

Compile le vrai code de mise à jour (`src/platform/Updater.cpp`) sur Mac ou Linux, et le fait tourner contre un faux GitHub (`tools/essai-maj/faux_github.py`). Huit situations sont testées : carte vide, déjà à jour, mauvaise clé, mise à jour partielle, connexion coupée, serveur sans reprise, fichier abîmé, installation à la main. Il faut avoir compilé le jeu une fois (pour nlohmann/json).

## Comment ça marche (pour Claude)

- `src/platform/Updater.cpp` : tout se passe dans un fil à part.
  1. `nifm` vérifie que la console est en ligne.
  2. `GET /repos/{depot}/releases` (avec la clé) donne la version la plus récente, hors brouillons, qui contient `milara-maj.json`.
  3. La liste est téléchargée par l'API (`Accept: application/octet-stream`), et elle est comparée au `manifest.json` de la carte, le même que celui de `installer.py`. Quand la taille correspond mais que l'empreinte notée diffère, le fichier est recalculé.
  4. Les fichiers sont téléchargés en `.part`, avec des demandes HTTP Range dans les paquets. Les fichiers qui se suivent arrivent par blocs de 64 Mo. Chaque fichier est vérifié, et le jeu réessaie tant qu'il avance (4 échecs de suite sans progrès, il abandonne).
     Quand la liste est la même qu'au lancement précédent (`maj-installee.txt`), rien n'est revérifié : le démarrage reste rapide.
  5. Tout est remplacé à la fin, puis `manifest.json` et `version.txt` sont écrits.
- curl utilise le HTTPS de la console (paquet `switch-curl`, moteur `libnx`), qui vérifie les certificats. curl n'envoie pas la clé au stockage de fichiers de GitHub après la redirection.
- `src/platform/UpdateScreen.cpp` : l'écran (ImGui, police Inter), affiché seulement si la réponse dépasse 0,4 s. La relance passe par `envSetNextLoad` : hbloader relance `sdmc:/switch/Milara/milara.nro` dès que Milara se ferme.
- Format de `milara-maj.json` : `{"version", "date", "fichiers": [{"chemin": "switch/Milara/...", "sha256", "taille", "url", "debut"}]}`. Chaque `url` est l'adresse API du paquet, et `debut` la place du fichier dedans.
