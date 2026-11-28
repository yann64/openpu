# API Majestic (PSA / Stellantis) — utilisée par « Peugeot Update » 1.6.1

Source : sources TypeScript embarquées dans `resources/app.asar` (`src/environments`,
`src/app/services/{vehicle,update}.service.ts`, `electron/{rangeDownload,downloadManagement}.ts`)
et journal `%APPDATA%\Peugeot Update\log.log`.

Aucune authentification utilisateur : pas d'OAuth, pas de cookie, pas de jeton.
Seul un `client_id` applicatif, fixe, est passé en query string.

| Constante | Valeur (marque Peugeot) |
|---|---|
| `apiAvailableUpdates` | `https://api.groupe-psa.com/applications/majesticf/v1/getAvailableUpdate` |
| `apiDevices` | `https://api.groupe-psa.com/applications/majesticf/v1/devices/` |
| `clientId` | `?client_id=20a4cf7c-f5fb-41d5-9175-a6e23b9880e5` |
| `regExpVin` | `^V[FR]{1}3[A-Z0-9]{14}$` |

Les autres marques du groupe (Citroën, DS, Opel…) utilisent probablement le même backend
avec un `client_id` différent : OpenPU rend ces valeurs configurables.

## 1. Liste des calculateurs : `GET devices/{VIN}`

```
GET https://api.groupe-psa.com/applications/majesticf/v1/devices/{VIN}?client_id=…
```

Réponse 200 :
```json
{ "vin": "VR3XXXXXXXXXXXXXX", "requestDate": "…", "devices": [ { "ecuType": "RCC_EU_…" } ] }
```
- **404** ⇒ VIN inconnu (traité comme « véhicule inexistant », pas comme une erreur réseau).
- Autre erreur HTTP ⇒ erreur serveur ; statut 0 ⇒ erreur réseau.

### Classification `ecuType`
`prefix = ecuType.split('_')[0]`, comparaison insensible à la casse :

| Préfixe | Type | Lien guide (`wave`) |
|---|---|---|
| `RCC` | `rcc` | `path_guide_rcc` |
| `AIO` | `aio` | `path_guide_aio` |
| `NAC` | `nac` | dernier segment `WAVE1..4` → `path_guide_wave_1..4`, sinon `path_guide_wave_default` |
| `CRONY…` (5 premiers caractères) | `crony_nav` / `crony_nonav` | `CRONY2_EU_VAR{1..4}_WAVE1` → `path_guide_crony_{1..4}` |

Seuls les devices dont le préfixe est reconnu sont retenus. Il faut **exactement un**
device valide pour obtenir un lien de guide. S'il y a au moins un device valide mais pas de lien,
le véhicule « existe » avec un type vide.

## 2. Mises à jour disponibles : `POST getAvailableUpdate`

```
POST https://api.groupe-psa.com/applications/majesticf/v1/getAvailableUpdate?client_id=…
Content-Type: application/json

{ "vin": "VF3…", "softwareTypes": [ { "softwareType": "rcc-firmware" }, { "softwareType": "map-eur" } ] }
```

### Types de logiciel
| Constante | `softwareType` |
|---|---|
| SOFT_FW_OVIP (NAC) | `ovip-int-firmware-version` |
| SOFT_FW_RCC | `rcc-firmware` |
| SOFT_FW_AIO | `aio-firmware` |
| SOFT_CRONY_NAV | `crony2-software-nav` |
| SOFT_CRONY_NONAV | `crony2-software-nonav` |
| SOFT_CARTO | `map-eur` |
| SOFT_CARTO_CRONY | `crony2-map-western_europe` |

**Ajout d'un véhicule** (`checkVehicle`) : les 7 types sont envoyés, en parallèle de `devices/{VIN}`.
Pour Crony, si la réponse contient une entrée `crony2-software-nonav` avec un `update[0].updateId`,
le type est `crony_nonav`, sinon `crony_nav`.

**Recherche de mises à jour** (`getUpdates`) : 2 types selon le type de véhicule.

| Type véhicule | Firmware | Cartographie |
|---|---|---|
| `nac` | `ovip-int-firmware-version` | `map-eur` |
| `rcc` | `rcc-firmware` | `map-eur` |
| `aio` (et défaut) | `aio-firmware` | `map-eur` |
| `crony_nav` | `crony2-software-nav` | `crony2-map-western_europe` |
| `crony_nonav` | `crony2-software-nonav` | — (`null` envoyé) |

### Réponse
```json
{
  "requestResult": "OK",
  "installerURL": "…",
  "vin": "…",
  "software": [
    {
      "softwareType": "rcc-firmware",
      "updateRequestResult": "OK",
      "currentSoftwareVersion": "…",
      "update": [
        {
          "updateId": "005…",            // 18 chiffres, chaîne
          "updateSize": "8390000000",    // chaîne, octets
          "updateVersion": "…",
          "updateDate": "…",
          "updateURL": "https://majestic-web.mpsa.com/mjf00-web/rest/UpdateDownload?updateId=…&uin=…&type=fw",
          "licenseURL": "https://majestic-web.mpsa.com/mjf00-web/rest/LicenseDownload?mediaVersion=…&uin=…"
        }
      ]
    }
  ]
}
```
Une mise à jour n'est retenue que si `requestResult == "OK"`, `updateRequestResult == "OK"`,
`update` est non vide et `updateURL` est une URL valide.

> Note : l'app d'origine trie `update[]` avec `a.updateDate - b.updateDate` sur des chaînes, ce qui
> donne `NaN` : le tri n'a donc aucun effet et c'est `update[0]` qui est pris. OpenPU prend aussi
> `update[0]`, sauf si plusieurs entrées ont des dates ISO comparables, auquel cas il prend la plus récente.

`uin` est l'identifiant du calculateur (20 caractères hexadécimaux). Il est encodé dans les URLs
renvoyées, et le client n'a jamais à le connaître.

## 3. Téléchargements (`majestic-web.mpsa.com`)

| URL | Rôle |
|---|---|
| `…/mjf00-web/rest/UpdateDownload?updateId=&uin=&type=fw` | redirige (3xx) vers le CDN `https://ds4emloty3shq.cloudfront.net/<FOURNISSEUR>/<HU_REGION>/<softwareType>/<fichier>.tar` |
| `…/mjf00-web/rest/LicenseDownload?mediaVersion=&uin=` | fichier licence, nom donné par `Content-Disposition: …filename=<nom>` (`license_<UIN>.key` ou `licenses_<updateId>_<yyyyMMddHHmmss>.tar`) |

### Nom de fichier
- Firmware/carte : dernier segment du chemin de l'**URL finale** (après redirections), sans query.
- Licence : HEAD, puis `Content-Disposition` découpé sur `filename=`. À défaut, dernier segment de l'URL.
- Les noms sont résolus **séquentiellement**. Commentaire d'origine : deux requêtes simultanées
  vers Majestic échouent parfois toutes les deux.

### Téléchargement avec reprise (`rangeDownload.ts`)
1. `HEAD updateURL` (`Connection: keep-alive`), timeout 5 s, redirections suivies.
   La réponse doit être un 200 avec un `content-length` non nul, qui donne la taille totale.
2. Si `<dossier>/<fichier>` existe déjà, sa taille donne `have`. Si `have >= total`, le fichier est complet.
3. `GET urlFinale` avec `Range: bytes=<have>-<total-1>`. On attend un **206** avec
   `content-length == total-have` ; les données sont ajoutées en fin de fichier.
   - Un 200 (pas de support Range) ou une longueur incorrecte ⇒ le fichier partiel est supprimé, on passe en
     mode sans Range et on réessaie.
4. Watchdog : 10 s sans données ⇒ abandon de la connexion, puis réessai.
5. 5 réessais au maximum (cache de session vidé entre deux). Une erreur disque est fatale tout de suite.
6. Pause et reprise : arrêt de la requête, puis on recommence à l'étape 1 (le fichier partiel est conservé).

La licence est téléchargée **sans reprise** (`electron-dl`). Si le fichier existe déjà, il n'est pas retéléchargé.

### Proxy
`<install>/proxy.json` : `{http_proxy, https_proxy, no_proxy}`. OpenPU utilise les variables
d'environnement standard (libcurl les gère nativement).

## 4. Observations sur l'API réelle (capture du 2026-11-28)
- **Passerelle** (`X-Global-Transaction-ID`, de type IBM DataPower) : les réponses n'ont **pas de
  `Content-Length`**, et la passerelle ferme la connexion TLS **sans `close_notify`**. OpenSSL 3
  signale alors `unexpected eof while reading` (curl : code 56), alors que le corps est complet. Chromium
  tolère ce cas, et OpenPU aussi, mais uniquement pour un corps délimité par la fermeture de la connexion.
- Le JSON échappe `=` et `&` en `=` / `&` dans les URL. Il faut donc toujours décoder avant d'analyser.
- `ecuType` réels : `NAC_EUR_WAVE2`, `NAC_EUR_WAVE4`, RCC (voir les fixtures).
- `updateDate` est au format `yyyy-MM-dd HH:mm:ss.S`. `updateSize` est une chaîne.
- **Cartographie NAC** : `updateURL` pointe directement vers le CDN TomTom
  (`https://download-cde.tomtom.com/OEM/PSA/MAP/PSA_map-eur_<ver>-NAC_EUR_WAVE2.tar`), et `licenseURL` est vide.
- `installerURL` est présent au niveau racine (une URL `UpdateDownload` sur `majestic.mpsa.com`). Son rôle est inconnu
  et l'app d'origine ne l'utilise pas.
- Un VIN inexistant renvoie **404** avec un corps HTML.
- **Licence générée de façon asynchrone** : le premier `LicenseDownload` d'une mise à jour a renvoyé un 200
  avec `Content-Disposition: filename=licenses_<updateId>_<yyyyMMddHHmmss>.tar` et un **corps vide**.
  Un appel suivant renvoie le vrai `license_<UIN>.key` (environ 10 Ko). L'app officielle garde le fichier vide,
  d'où les ENOENT et le « redémarrer l'app » de son journal. OpenPU supprime la réponse vide et réessaie
  en allongeant progressivement le délai.
- CDN firmware RCC (CloudFront) : `HEAD` → 200 + `Content-Length`, et `Range` → 206. La reprise a été vérifiée
  (interruption à 1,59 Go puis reprise, environ 80 Mo/s).
- Aucun en-tête particulier n'est requis : le User-Agent est libre, et HTTP/1.1 suffit (pas de négociation h2).

## 5. Mise à jour de l'application elle-même
electron-updater, fournisseur générique `https://d1tik0o5ahgjm.cloudfront.net/peugeot/latest.yml`.
Hors périmètre pour OpenPU.
