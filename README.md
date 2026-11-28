# OpenPU

Client libre et natif pour télécharger les mises à jour des autoradios Peugeot
(firmware NAC / RCC / AIO / Crony, et cartographie) et préparer la clé USB d'installation.
C'est une alternative à l'application officielle « Peugeot Update » (Windows/macOS uniquement), pour
**Linux** (GTK4) et **Haiku** (Interface Kit).

> Projet indépendant, sans lien avec Stellantis ni Peugeot. Les noms cités sont des marques
> de leurs propriétaires respectifs.

## État
- [x] Analyse de l'application existante : voir [`docs/analysis/`](docs/analysis/)
- [ ] Cœur C++ (`libopenpu`) et CLI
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
