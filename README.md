# OpenPU

Client libre et natif pour télécharger les mises à jour des autoradios Peugeot
(firmware NAC / RCC / AIO / Crony, et cartographie) et préparer la clé USB d'installation.
C'est une alternative à l'application officielle « Peugeot Update » (Windows/macOS uniquement), pour
**Linux** (GTK4) et **Haiku** (Interface Kit).

> Projet indépendant, sans lien avec Stellantis ni Peugeot. Les noms cités sont des marques
> de leurs propriétaires respectifs.

## État
- [x] Analyse de l'application existante : voir [`docs/analysis/`](docs/analysis/)
- [x] Cœur C++ : VIN, API Majestic, modèles, CLI `check`
- [x] Cœur C++ : téléchargement avec reprise, licence, tar (vérif + extraction), réglages et véhicules
- [x] USB Linux (UDisks2 : liste, MBR + FAT32, montage, éjection) + écriture de la mise à jour
- [ ] USB Haiku (Storage Kit)
- [ ] UI GTK4 (Linux)
- [ ] UI Haiku
- [ ] Paquets `.deb`, Flatpak et `.hpkg`

## Architecture
```
src/core      libopenpu : API Majestic, téléchargement avec reprise, tar, USB (UDisks2 / Haiku Storage Kit)
src/cli       openpu-cli
src/ui-gtk    interface gtkmm-4
src/ui-haiku  interface BeAPI
```

## Outils
- `tools/asar_extract.py` : extracteur asar minimal, en lecture seule, pour étudier l'app de référence.
  Les sources extraites restent **hors du dépôt**.

## Compiler (Linux / WSL)
```sh
sudo apt install build-essential cmake ninja-build pkg-config libcurl4-openssl-dev \
    libarchive-dev nlohmann-json3-dev doctest-dev libglib2.0-dev valgrind clang-tidy cppcheck
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
../build-openpu/debug/src/cli/openpu-cli check VF3XXXXXXXXXXXXXX
tools/check.sh      # tests + ASan/UBSan + valgrind + clang-tidy + cppcheck

# test USB de bout en bout sur une image loop (paquets udisks2 dosfstools mtools)
sudo tools/dev-polkit.sh install   # WSL/CI uniquement : polkit sans agent
tools/e2e-usb.sh ../build-openpu/debug/src/cli/openpu-cli --license X.key update.tar
```
