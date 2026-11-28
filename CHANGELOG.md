# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/). Versions follow
[Semantic Versioning](https://semver.org/lang/fr/): `0.x` until the Linux and Haiku applications are
complete; every release is an annotated git tag `vX.Y.Z` (see `tools/release.sh`).

## [Unreleased]

## [0.2.0] - 2026-11-28

### Ajouté
- Interface graphique GTK4 (gtkmm) : véhicules, ajout par VIN, mises à jour disponibles, choix du
  dossier, téléchargement avec reprise, choix de la clé USB, écriture, guide d'installation.
- Versionnage : version CMake + `git describe` à chaque compilation, `openpu-cli --version`,
  boîte « À propos », User-Agent `OpenPU/<version>`, script `tools/release.sh`.
- Infrastructure de traduction gettext (textes sources en anglais, français fourni).
- Liens vers les guides d'installation officiels (PDF) en français et en anglais.
- Préférences : dossier de téléchargement, langue (langue du système par défaut), recherche
  automatique d'une nouvelle version d'OpenPU au démarrage.
- Recherche d'une nouvelle version d'OpenPU (releases GitHub) : proposition d'ouvrir la page de
  téléchargement dans le navigateur ; `openpu-cli app-update`.
- Licence MIT (`LICENSE`, en-têtes SPDX).
- Intégration continue GitHub Actions : compilation et tests sur Linux x86_64 et arm64, ASan/UBSan.

### Prévu
- Paquets Linux `.deb`, Flatpak et AppImage ; paquet Haiku `.hpkg`.
- À partir de 1.0.0, binaires joints à chaque release, x86_64 et arm64.

### Modifié
- Le dépôt principal est désormais https://github.com/yann64/openpu (Gitea reste un miroir).
- `vehicles.json` garde l'ordre d'ajout des véhicules.

## [0.1.0] - 2026-11-28

### Ajouté
- Analyse de « Peugeot Update » 1.6.1 (`docs/analysis/`).
- `libopenpu` : client de l'API Majestic (VIN, calculateurs, mises à jour), téléchargement avec
  reprise (Range), licence (placeholder vide de Majestic géré), archives tar (vérification,
  extraction sécurisée sans `UpdateInfo.xml`), réglages et véhicules compatibles avec l'app
  officielle, USB Linux via UDisks2 (MBR + FAT32, montage, éjection).
- `openpu-cli` : `check`, `download`, `verify`, `extract`, `usb-list`, `write-usb`, `write-dir`.
- Qualité : tests doctest, ASan/UBSan, valgrind, clang-tidy, cppcheck (`tools/check.sh`), test USB
  de bout en bout sur image loop (`tools/e2e-usb.sh`).

[Unreleased]: https://github.com/yann64/openpu/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/yann64/openpu/releases/tag/v0.2.0
[0.1.0]: https://github.com/yann64/openpu/releases/tag/v0.1.0
