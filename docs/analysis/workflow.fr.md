# Fonctionnement de « Peugeot Update »

*[English](workflow.md)*

## Écrans (Angular)
1. **Accueil** (`welcome`), peut être masqué (`hideWelcome`).
2. **Véhicules** (`vehicles`, `vehicle-editor`) : liste, ajout (VIN + nom), suppression, lien vers
   le guide PDF (`wave` → clé i18n → URL de PDF localisée).
3. **Mises à jour** (`available-updates`) : firmware et/ou carte, cases à cocher.
4. **Dossier de téléchargement** (`path-selector`) : refusé s'il est sur une clé USB, ou si l'espace
   libre est inférieur à (taille restante × 1,1).
5. **Téléchargement** (`download-file`) : barre de progression, pause/reprise/annulation, temps
   estimé.
6. **Clé USB** (`usb-selector`) : seules les clés USB montées plus grandes que nécessaire sont
   listées ; le formatage doit être confirmé.
7. **Copie** (`copy-progress`), puis **Fin**, avec les instructions d'installation pour le
   véhicule.

## Machine à états (download-manager)

```
SelectUpdates
  └─ noms résolus séquentiellement : fw → licence (si fw) → carte
     → lastDownload = {state: download, vin, fw/cartoUpdateSelected, versions, names}
ChooseFolder
  └─ vérifications : dossier pas sur une clé USB, espace libre > nécessaire × 1,1
Download
  ├─ si fw : licence (simple) → firmware (Range)
  └─ puis carte (Range)
  → lastDownload.state = usb
PrepareUsb
  ├─ taille = Σ(tailles fw + licence + carte) × 1,1 ; clé minimale = 2 Go × 2^n ≥ nécessaire (base 10^9)
  ├─ confirmation → formatage FAT32 (étiquette = celle actuelle de la clé, nettoyée, par défaut NEW)
  ├─ si fw : copie de la licence → <usb>/license/<nomLicence>
  ├─ extraction du tar du firmware → <usb>/   (en ignorant tout fichier nommé UpdateInfo.xml)
  ├─ extraction du tar de la carte → <usb>/
  ├─ suppression des fichiers téléchargés ; lastDownload réinitialisé
  └─ éjection (Windows)
Finish
```

En cas de tar invalide (`Invalid tar header` / `unsupported type`), le tar est supprimé et
l'utilisateur revient à la liste des véhicules (le fichier doit être retéléchargé).

## Persistance (`%APPDATA%\Peugeot Update`)
- `config.json` : `language`, `hideWelcome`, `downloadPath`,
  `lastDownload{state(0=none,…), vin, fwUpdateSelected, cartoUpdateSelected, fwLastVersion,
  cartoLastVersion, fwFileName, cartoFileName, licenseFileName}`
- `vehicles.json` : `{ "<VIN>": {name, type, wave, undeletedFiles?{fw,carto,license}} }`
- `downloadPath.txt`, `log.log` (electron-log)

Au démarrage, quand `lastDownload.state != none`, l'application propose de reprendre le
téléchargement ou de supprimer les fichiers.

## Bizarreries et défauts observés (à ne pas reproduire)
- `wmic` est utilisé pour lire l'étiquette de la clé, mais il a été retiré de Windows 11.
- `xcopy` échoue quand la cible est la racine d'un lecteur ; l'application se rabat alors sur
  `robocopy`.
- Un nom de licence déjà vu puis supprimé est réutilisé : ENOENT jusqu'au redémarrage de
  l'application.
- Le dossier temporaire `toUsbContent` n'est pas toujours supprimé (ENOTEMPTY).
- Trier les mises à jour par date n'a aucun effet (voir API.md).
