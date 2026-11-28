# Déroulé fonctionnel de « Peugeot Update »

## Écrans (Angular)
1. **Bienvenue** (`welcome`), qu'on peut masquer (`hideWelcome`).
2. **Véhicules** (`vehicles`, `vehicle-editor`) : liste, ajout (VIN + nom), suppression,
   lien vers le guide PDF (`wave` → clé i18n → URL PDF localisée).
3. **Mises à jour** (`available-updates`) : firmware et/ou cartographie, cases à cocher.
4. **Dossier de téléchargement** (`path-selector`) : refusé s'il est sur une clé USB,
   ou si l'espace libre est inférieur à (taille restante × 1.1).
5. **Téléchargement** (`download-file`) : barre de progression, pause/reprise/annulation, temps estimé.
6. **Clé USB** (`usb-selector`) : seuls les disques USB montés de taille > besoin sont listés ;
   confirmation du formatage.
7. **Copie** (`copy-progress`) puis **Fin**, avec les instructions d'installation dans le véhicule.

## Machine à états (download-manager)

```
SelectUpdates
  └─ résolution séquentielle des noms : fw → licence (si fw) → carto
     → lastDownload = {state: download, vin, fw/cartoUpdateSelected, versions, noms}
ChooseFolder
  └─ vérifications : dossier pas sur USB, espace libre > besoin×1.1
Download
  ├─ si fw : licence (simple) → firmware (Range)
  └─ puis carto (Range)
  → lastDownload.state = usb
PrepareUsb
  ├─ taille = Σ(tailles fw + licence + carto) × 1.1 ; taille USB min = 2 Go × 2^n ≥ besoin (base 10^9)
  ├─ confirmation → formatage FAT32 (label = label actuel de la clé assaini, défaut NEW)
  ├─ si fw : copie licence → <usb>/license/<nomLicence>
  ├─ extraction du tar fw → <usb>/   (en ignorant tout fichier nommé UpdateInfo.xml)
  ├─ extraction du tar carto → <usb>/
  ├─ suppression des fichiers téléchargés ; lastDownload remis à zéro
  └─ éjection (Windows)
Finish
```

En cas de tar invalide (`Invalid tar header` / `unsupported type`), le tar est supprimé et
l'utilisateur revient à la liste des véhicules (il faut retélécharger).

## Persistance (`%APPDATA%\Peugeot Update`)
- `config.json` : `language`, `hideWelcome`, `downloadPath`,
  `lastDownload{state(0=none,…), vin, fwUpdateSelected, cartoUpdateSelected, fwLastVersion,
  cartoLastVersion, fwFileName, cartoFileName, licenseFileName}`
- `vehicles.json` : `{ "<VIN>": {name, type, wave, undeletedFiles?{fw,carto,license}} }`
- `downloadPath.txt`, `log.log` (electron-log)

Au démarrage, si `lastDownload.state != none`, l'app propose de reprendre le téléchargement
ou de supprimer les fichiers.

## Particularités et défauts observés (à ne pas reproduire)
- `wmic` est utilisé pour lire le label de la clé, mais il a été retiré de Windows 11.
- `xcopy` échoue vers la racine du lecteur, avec repli sur `robocopy`.
- Une licence au nom déjà vu, puis supprimée, est réutilisée : ENOENT jusqu'au redémarrage de l'app.
- Le dossier temporaire `toUsbContent` n'est pas toujours supprimé (ENOTEMPTY).
- Le tri des mises à jour par date est sans effet (voir API.md).
