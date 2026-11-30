# Préparation de la clé USB

*[English](usb-layout.md)*

## Formatage
- Système de fichiers : **FAT32**, table de partitions MBR (macOS : `diskutil eraseDisk FAT32
  <LABEL> MBR`).
- Étiquette : l'étiquette actuelle de la clé, nettoyée avec `replace(/[^a-zA-Z0-9_]+/g,'')`,
  tronquée à 11 caractères et mise en majuscules. Par défaut : `NEW`.
- Windows :
  - jusqu'à 32 Gio : `format X: /q /fs:FAT32 /v:LABEL` ;
  - au-delà, ou en cas d'échec : `chkdsk X: & timeout 20 & echo y | fat32format X: & label X:
    LABEL`, avec des privilèges élevés.
- Linux (code présent dans l'application mais jamais livré) : `umount <mnt> && mkfs.vfat -n LABEL
  /dev/disk/by-uuid/<uuid>`. Seul le volume est reformaté, pas la table de partitions.

Équivalents OpenPU :
- Linux : UDisks2 `org.freedesktop.UDisks2.Block.Format("dos")` sur le périphérique bloc entier,
  puis `PartitionTable.CreatePartitionAndFormat` (type `0x0c` à 1 Mio, `vfat` avec l'étiquette), via
  polkit, sans root.
- Haiku : l'API disque du Storage Kit (`BDiskDevice` / `BPartition`, comme DriveSetup), MBR
  (« intel ») avec une partition « FAT 32 bits, mappée LBA » à 1 Mio, formatée avec le système de
  disque « fat ». Sur Haiku R1/beta6, chaque étape doit être sa propre transaction (effacer le
  contenu étranger, supprimer les anciennes partitions, créer la partition, formater) : des
  transactions combinées échouent ou bloquent, et `Uninitialize()` sur un MBR existant bloque le
  gestionnaire de périphériques disque.

## Taille minimale
```
nécessaire  = (taille firmware + taille licence + taille carte) × 1,1
cléMin      = 2 Go ; tant que cléMin × 10^9 < nécessaire : cléMin ×= 2
choix       = clés USB montées plus grandes que nécessaire
```

## Arborescence résultante
```
<USB>/
├── license/
│   └── <nom de la licence>    # license_<UIN>.key ou licenses_<id>_<ts>.tar, copié tel quel
├── rcc_update/…               # contenu du tar du firmware RCC (le nom dépend du calculateur)
└── …                          # contenu du tar de la carte, extrait à la racine
```

### Archive réelle de firmware RCC (6_0432_23-2I44-1, 8 391 587 840 octets)
- Format **ustar** standard (magique `ustar\000`), 16 entrées, seulement des fichiers réguliers et
  des répertoires.
- Premier membre : `UpdateInfo.xml` (racine), puis `rcc_update/…`.
- Fichiers les plus gros : `rcc_update/stc.A2.bsh.tar.bin` (2,70 Go), `stc.A1…` (2,68 Go) et
  `rfs.A2.wml.fp.tar.bin` (1,0 Go). Tout reste sous la limite FAT32 de 4 Gio par fichier. À
  vérifier pour les cartes NAC (10,5 Go).

- Tout fichier dont le *nom de base* est `UpdateInfo.xml` est ignoré pendant l'extraction.
- Le tar peut ne pas avoir de « nombre magique » (`allowUnknownFormat` dans l'application
  d'origine), il faut donc un lecteur de tar tolérant (le lecteur tar de libarchive accepte les
  archives V7 sans nombre magique).
- Une extraction préalable « à blanc » (dry-run) vérifie l'intégrité du tar.
