# Installation et test — étape 1

Noms vérifiés sur winget et dans les dépôts devkitPro. Les commandes ci-dessous n'ont pas encore été exécutées sur ce PC.

## 1. Version PC

À taper dans PowerShell, l'une après l'autre. Windows demandera de cliquer « Oui ».

```powershell
winget install --id Kitware.CMake -e
```

```powershell
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

```powershell
winget install --id Microsoft.VisualStudioCode -e
```

Ferme PowerShell, rouvre-le, puis :

```powershell
cd $HOME\Documents\Milara
cmake --preset pc
cmake --build --preset pc
.\build\pc\Release\milara.exe
```

Le premier `cmake --preset pc` télécharge SDL2, glad, ImGui et nlohmann/json depuis GitHub.

**Réussi si** : l'écran de calibration s'affiche avec environ 30 FPS, et les sticks et touches de la manette réagissent. ZQSD marche aussi. F2 passe de 30 à 60 FPS, F1 cache le texte, Échap quitte.

## 2. Version Switch

1. Télécharger `devkitProUpdater-3.0.3.exe` : https://github.com/devkitPro/installer/releases
2. L'installer dans `C:\devkitPro`, en cochant Switch Development.
3. Ouvrir le terminal **MSYS2 de devkitPro** (menu Démarrer) et taper :

```bash
pacman -S --needed switch-dev switch-sdl2 switch-mesa switch-glad switch-glm switch-pkg-config cmake make git
cd /c/Users/$USER/Documents/Milara
cmake --preset switch
cmake --build --preset switch
```

Le CMake installé dans Windows ne marche pas pour la Switch : devkitPro le refuse exprès. Il faut celui de MSYS2, installé par la commande ci-dessus.

Le jeu est créé dans `build/switch/milara.nro`.

## 3. Installer sur la Switch, sans limite de taille

Le `.nro` est petit ; les données du jeu (textures, ville, sons) vont dans `switch/Milara/data` sur la carte SD. Seuls les fichiers changés sont recopiés.

- **Carte SD dans le lecteur du PC** (le plus rapide) : `python tools/installer.py`
- **Câble USB** : `python tools/installer.py --dossier`, puis, sur la Switch, hbmenu (en lançant un jeu avec R) et « USB File Transfer » (haze, fourni avec Atmosphère). La Switch apparaît dans l'Explorateur : glisser le dossier `switch` de `build/carte-sd` à la racine de la carte.

Seule limite : 4 Go par fichier (carte FAT32). Les données seront coupées en morceaux plus petits.

## 4. Envoyer seulement le .nro par wifi

Le PC et la Switch doivent être sur le même réseau (pas eduroam, que la Switch ne sait pas rejoindre : utiliser le mode wifi de PlayLink).

1. Sur la Switch, lancer un jeu en gardant **R** appuyé pour ouvrir hbmenu avec toute la mémoire.
2. Dans hbmenu, appuyer sur **Y** (NetLoader).
3. Dans le terminal MSYS2 :

```bash
/opt/devkitpro/tools/bin/nxlink build/switch/milara.nro
```

Sans réseau : copier `milara.nro` dans le dossier `switch` de la carte SD.

**Réussi si** : même écran que sur PC, en 1280 x 720, environ 30 FPS, les Joy-Con répondent avec les bons noms de touches. **-** cache le texte, **+ et -** ensemble quittent vers hbmenu.

En cas de problème, le journal est dans `sdmc:/switch/Milara/milara.log` (Switch) ou à côté de `milara.exe` (PC).
