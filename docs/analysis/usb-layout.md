# Préparation de la clé USB

## Formatage
- Système de fichiers : **FAT32**, table de partitions MBR (macOS : `diskutil eraseDisk FAT32 <LABEL> MBR`).
- Label : le label actuel de la clé, assaini avec `replace(/[^a-zA-Z0-9_]+/g,'')`, tronqué à 11 caractères
  et mis en majuscules. Valeur par défaut : `NEW`.
- Windows :
  - ≤ 32 GiB : `format X: /q /fs:FAT32 /v:LABEL` ;
  - au-delà, ou en cas d'échec : `chkdsk X: & timeout 20 & echo y | fat32format X: & label X: LABEL`,
    avec élévation de privilèges.
- Linux (code présent dans l'app mais jamais livré) : `umount <mnt> && mkfs.vfat -n LABEL /dev/disk/by-uuid/<uuid>`.
  Seul le volume est reformaté, pas la table de partitions.

Équivalents OpenPU :
- Linux : UDisks2 `org.freedesktop.UDisks2.Block.Format("vfat", {label, erase?})` sur le
  périphérique bloc entier (création d'une table MBR et d'une partition FAT32), via polkit, sans root.
- Haiku : `BDiskDevice` → `BPartition::Initialize("fat", label, "fat 32")` (add-on DriveSetup FAT).

## Taille minimale
```
besoin  = (taille fw + taille licence + taille carto) × 1.1
usbMin  = 2 Go ; tant que usbMin × 10^9 < besoin : usbMin ×= 2
liste   = disques USB montés dont la taille > besoin
```

## Arborescence produite
```
<USB>/
├── license/
│   └── <nom licence>          # license_<UIN>.key ou licenses_<id>_<ts>.tar, copié tel quel
├── rcc_update/…               # contenu du tar firmware RCC (le nom dépend du calculateur)
└── …                          # contenu du tar cartographie, extrait à la racine
```
### Archive firmware RCC réelle (6_0432_23-2I44-1, 8 391 587 840 octets)
- Format **ustar** standard (magic `ustar\000`), 16 entrées, uniquement des fichiers réguliers et des dossiers.
- Premier membre : `UpdateInfo.xml` (racine), puis `rcc_update/…`.
- Plus gros fichiers : `rcc_update/stc.A2.bsh.tar.bin` (2,70 Go), `stc.A1…` (2,68 Go) et `rfs.A2.wml.fp.tar.bin` (1,0 Go).
  Tout tient sous la limite FAT32 de 4 Gio par fichier. Pour les cartes NAC (10,5 Go), c'est à vérifier.

- Tout fichier dont le *basename* est `UpdateInfo.xml` est ignoré lors de l'extraction.
- Le tar peut être sans « magic number » (`allowUnknownFormat`), donc il faut un lecteur tar tolérant
  (libarchive : `archive_read_support_format_tar` + `archive_read_support_format_raw` désactivé).
- Une extraction « à blanc » (dry-run) préalable vérifie l'intégrité du tar.
