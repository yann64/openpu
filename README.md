# OpenPU

Client libre et natif pour télécharger les mises à jour des autoradios Peugeot
(firmware NAC / RCC / AIO / Crony, et cartographie) et préparer la clé USB d'installation.
C'est une alternative à l'application officielle « Peugeot Update » (Windows/macOS uniquement), pour
**Linux** (GTK4) et **Haiku** (Interface Kit).

> Projet indépendant, sans lien avec Stellantis ni Peugeot. Les noms cités sont des marques
> de leurs propriétaires respectifs.

- Dépôt : https://github.com/yann64/openpu (miroir : https://git.barbel.synology.me/yann64/opu)
- Licence : [MIT](LICENSE)
- Historique des versions : [CHANGELOG.md](CHANGELOG.md)

## État
- [x] Analyse de l'application existante : voir [`docs/analysis/`](docs/analysis/)
- [x] Cœur C++ : VIN, API Majestic, téléchargement avec reprise, licence, tar, réglages, véhicules
- [x] USB Linux (UDisks2 : liste, MBR + FAT32, montage, éjection) et écriture de la mise à jour
- [x] CLI `openpu-cli`
- [x] UI GTK4 (Linux) : parcours complet, préférences, recherche de nouvelle version
- [x] Versions (`--version`, À propos, étiquettes `vX.Y.Z`, releases GitHub)
- [x] Traductions gettext (anglais, français)
- [ ] USB Haiku (Storage Kit)
- [ ] UI Haiku
- [x] Intégration continue GitHub Actions (Linux x86_64 + arm64)
- [ ] Paquets Linux : `.deb`, Flatpak et AppImage ; Haiku : `.hpkg`
- [ ] Binaires x86_64 + arm64 joints à chaque release (à partir de 1.0.0)

## Architecture
```
src/core      libopenpu : API Majestic, téléchargement avec reprise, tar, USB (UDisks2 / Haiku Storage Kit)
src/cli       openpu-cli
src/ui-gtk    interface gtkmm-4
src/ui-haiku  interface BeAPI
po/           traductions (gettext)
```

## Compiler (Linux / WSL)
```sh
sudo apt install build-essential cmake ninja-build pkg-config libcurl4-openssl-dev \
    libarchive-dev nlohmann-json3-dev doctest-dev libglib2.0-dev libgtkmm-4.0-dev gettext \
    valgrind clang-tidy cppcheck
cmake --preset debug -DOPENPU_UI_GTK=ON && cmake --build --preset debug && ctest --preset debug
../build-openpu/debug/src/ui-gtk/openpu            # interface graphique
../build-openpu/debug/src/cli/openpu-cli --version
tools/check.sh      # tests + ASan/UBSan + valgrind + clang-tidy + cppcheck

# test USB de bout en bout sur une image loop (paquets udisks2 dosfstools mtools)
sudo tools/dev-polkit.sh install   # WSL/CI uniquement : polkit sans agent
tools/e2e-usb.sh ../build-openpu/debug/src/cli/openpu-cli --license X.key update.tar
```
Depuis l'arborescence de compilation, `OPENPU_LOCALEDIR=../build-openpu/debug/locale` permet à
l'interface de trouver ses traductions.

## Versions
- La version de référence est `project(openpu VERSION x.y.z)` dans `CMakeLists.txt`. À chaque
  compilation, `git describe` produit la description affichée (par exemple `0.2.0+3.g1a2b3c4.dirty`).
- Une version publiée est une étiquette annotée `vX.Y.Z` accompagnée d'une release GitHub, que
  l'application consulte pour proposer les nouvelles versions. Le script
  `tools/release.sh X.Y.Z` monte la version, date le CHANGELOG, commite, étiquette, pousse vers
  tous les remotes et crée la release.

## Traductions
Les textes sources sont en anglais et la traduction passe par gettext (`po/<langue>.po`). Pour
ajouter une langue :
1. mettre à jour le modèle avec `cmake --build <build> --target pot`, ou
   `python3 tools/extract_strings.py po/openpu.pot src/ui-gtk/main_window.cpp` si gettext n'est
   pas installé ;
2. copier `po/openpu.pot` en `po/<langue>.po` et le traduire ;
3. ajouter la langue dans `po/LINGUAS` et dans la liste du dialogue Préférences.

## Outils
- `tools/asar_extract.py` : extracteur asar minimal, en lecture seule, pour étudier l'app de référence.
  Les sources extraites restent **hors du dépôt**.
