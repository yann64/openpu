# API Majestic (PSA / Stellantis) telle qu'utilisée par « Peugeot Update » 1.6.1

*[English](API.md)*

Sources : les sources TypeScript livrées dans `resources/app.asar` (`src/environments`,
`src/app/services/{vehicle,update}.service.ts`, `electron/{rangeDownload,downloadManagement}.ts`)
et le fichier de log `%APPDATA%\Peugeot Update\log.log`.

Il n'y a pas d'authentification utilisateur : pas d'OAuth, pas de cookie, pas de jeton. Seul un
`client_id` fixe propre à l'application est passé dans la query string.

| Constante | Valeur (build Peugeot) |
|---|---|
| `apiAvailableUpdates` | `https://api.groupe-psa.com/applications/majesticf/v1/getAvailableUpdate` |
| `apiDevices` | `https://api.groupe-psa.com/applications/majesticf/v1/devices/` |
| `clientId` | `?client_id=20a4cf7c-f5fb-41d5-9175-a6e23b9880e5` |
| `regExpVin` | `^V[FR]{1}3[A-Z0-9]{14}$` |

Les autres marques du groupe (Citroën, DS, Opel…) utilisent probablement le même backend avec un
`client_id` différent ; OpenPU rend donc ces valeurs configurables.

## 1. Calculateurs d'un véhicule : `GET devices/{VIN}`

```
GET https://api.groupe-psa.com/applications/majesticf/v1/devices/{VIN}?client_id=…
```

Réponse 200 :
```json
{ "vin": "VR3XXXXXXXXXXXXXX", "requestDate": "…", "devices": [ { "ecuType": "RCC_EU_…" } ] }
```
- **404** signifie que le VIN est inconnu (traité comme « véhicule inexistant », pas comme une
  erreur réseau).
- Toute autre erreur HTTP est une erreur serveur ; le statut 0 est une erreur réseau.

### Classification de `ecuType`
`prefix = ecuType.split('_')[0]`, comparé sans tenir compte de la casse :

| Préfixe | Type | Lien du guide (`wave`) |
|---|---|---|
| `RCC` | `rcc` | `path_guide_rcc` |
| `AIO` | `aio` | `path_guide_aio` |
| `NAC` | `nac` | dernier segment `WAVE1..4` → `path_guide_wave_1..4`, sinon `path_guide_wave_default` |
| `CRONY…` (5 premiers caractères) | `crony_nav` / `crony_nonav` | `CRONY2_EU_VAR{1..4}_WAVE1` → `path_guide_crony_{1..4}` |

Seuls les calculateurs dont le préfixe est connu sont conservés. Un lien de guide nécessite
**exactement un** calculateur valide. Avec au moins un calculateur valide mais sans lien, le
véhicule « existe » avec un type vide.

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

**Ajout d'un véhicule** (`checkVehicle`) : les 7 types sont demandés, en parallèle de
`devices/{VIN}`. Pour Crony, le type est `crony_nonav` quand la réponse contient une entrée
`crony2-software-nonav` avec un `update[0].updateId`, `crony_nav` sinon.

**Recherche de mises à jour** (`getUpdates`) : 2 types selon le type de véhicule.

| Type de véhicule | Firmware | Carte |
|---|---|---|
| `nac` | `ovip-int-firmware-version` | `map-eur` |
| `rcc` | `rcc-firmware` | `map-eur` |
| `aio` (et par défaut) | `aio-firmware` | `map-eur` |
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
          "updateId": "005…",            // 18 chiffres, sous forme de chaîne
          "updateSize": "8390000000",    // chaîne, en octets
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
Une mise à jour n'est utilisée que si `requestResult == "OK"`, `updateRequestResult == "OK"`,
`update` n'est pas vide et `updateURL` est une URL valide. `requestResult`/`updateRequestResult`
ne forment pas une énumération fermée `"OK"`/`"KO"` : le backend a aussi été observé renvoyant
`"No available update"` (capture réelle du 2026-11-29, pour un type de logiciel sans mise à jour en
attente) avec un tableau `update` contenant une unique entrée placeholder entièrement vide. Toute
valeur autre que la chaîne exacte `"OK"` — connue (`"KO"`, `"No available update"`) ou non — doit
être, et est déjà, traitée comme « pas de mise à jour disponible » par le client.

> Remarque : l'application d'origine trie `update[]` avec `a.updateDate - b.updateDate` sur des
> chaînes, ce qui donne `NaN` : le tri n'a aucun effet et `update[0]` est utilisé. OpenPU utilise
> aussi `update[0]`, sauf si plusieurs entrées ont des dates ISO comparables, auquel cas il prend la
> plus récente.

`uin` est l'identifiant du calculateur (20 caractères hexadécimaux). Il est intégré aux URL
renvoyées ; le client n'a jamais besoin de le connaître.

## 3. Téléchargements (`majestic-web.mpsa.com`)

| URL | Rôle |
|---|---|
| `…/mjf00-web/rest/UpdateDownload?updateId=&uin=&type=fw` | redirige (3xx) vers le CDN `https://ds4emloty3shq.cloudfront.net/<SUPPLIER>/<HU_REGION>/<softwareType>/<file>.tar` |
| `…/mjf00-web/rest/LicenseDownload?mediaVersion=&uin=` | fichier de licence, nommé via `Content-Disposition: …filename=<name>` (`license_<UIN>.key` ou `licenses_<updateId>_<yyyyMMddHHmmss>.tar`) |

### Noms de fichiers
- Firmware/carte : dernier segment du chemin de l'**URL finale** (après redirections), sans la
  query.
- Licence : HEAD, puis `Content-Disposition` découpé sur `filename=` ; sinon le dernier segment de
  l'URL.
- Les noms sont résolus **séquentiellement**. Commentaire dans le code d'origine : deux requêtes
  simultanées vers Majestic échouent parfois toutes les deux.

### Téléchargement reprenable (`rangeDownload.ts`)
1. `HEAD updateURL` (`Connection: keep-alive`), timeout de 5 s, redirections suivies. La réponse
   doit être un 200 avec un `content-length` non nul, qui donne la taille totale.
2. Si `<folder>/<file>` existe déjà, sa taille donne `have`. Si `have >= total`, le fichier est
   complet.
3. `GET finalUrl` avec `Range: bytes=<have>-<total-1>`. Un **206** avec
   `content-length == total-have` est attendu ; les données sont ajoutées au fichier.
   - Un 200 (pas de support de Range) ou une longueur erronée supprime le fichier partiel, bascule
     en mode sans Range et recommence.
4. Chien de garde : 10 s sans données coupe la connexion, puis recommence.
5. Au maximum 5 tentatives (cache de session vidé entre chacune). Une erreur disque est fatale
   immédiatement.
6. Pause et reprise : la requête est arrêtée, puis l'étape 1 recommence (le fichier partiel est
   conservé).

La licence est téléchargée **sans reprise** (`electron-dl`). Un fichier déjà présent n'est pas
retéléchargé.

### Proxy
`<install>/proxy.json` : `{http_proxy, https_proxy, no_proxy}`. OpenPU utilise les variables
d'environnement standard (nativement supportées par libcurl).

## 4. Observations sur l'API réelle (capture du 2026-11-28)
- **Passerelle** (`X-Global-Transaction-ID`, à la IBM DataPower) : les réponses n'ont **pas de
  `Content-Length`**, et la passerelle ferme la connexion TLS **sans `close_notify`**. OpenSSL 3
  rapporte alors `unexpected eof while reading` (erreur curl 56) bien que le corps soit complet.
  Chromium le tolère ; OpenPU aussi, mais seulement pour les corps délimités par la fermeture de la
  connexion.
- Le JSON échappe `=` et `&` en `=` / `&` dans les URL : toujours décoder avant de
  parser.
- Valeurs réelles de `ecuType` : `NAC_EUR_WAVE2`, `NAC_EUR_WAVE4`, RCC (voir les fixtures de test).
- `updateDate` utilise le format `yyyy-MM-dd HH:mm:ss.S`. `updateSize` est une chaîne.
- **Cartes NAC** : `updateURL` pointe directement vers le CDN TomTom
  (`https://download-cde.tomtom.com/OEM/PSA/MAP/PSA_map-eur_<ver>-NAC_EUR_WAVE2.tar`), et
  `licenseURL` est vide.
- `installerURL` est présent à la racine (une URL `UpdateDownload` sur `majestic.mpsa.com`). Son
  rôle est inconnu et l'application d'origine ne l'utilise pas.
- Un VIN inconnu renvoie **404** avec un corps HTML.
- **La licence est générée de façon asynchrone** : le premier `LicenseDownload` d'une mise à jour a
  renvoyé un 200 avec `Content-Disposition: filename=licenses_<updateId>_<yyyyMMddHHmmss>.tar` et
  un **corps vide**. Un appel ultérieur renvoie le vrai `license_<UIN>.key` (environ 10 Ko).
  L'application officielle garde le fichier vide, d'où les erreurs ENOENT et le « redémarrer
  l'application » dans son log. OpenPU supprime la réponse vide et réessaie avec un délai croissant.
- CDN du firmware RCC (CloudFront) : `HEAD` → 200 + `Content-Length`, et `Range` → 206. La reprise
  a été vérifiée (interrompue à 1,59 Go puis reprise, environ 80 Mo/s).
- Aucun en-tête spécial n'est requis : n'importe quel User-Agent fonctionne, et HTTP/1.1 suffit
  (pas de négociation h2).

## 5. Mise à jour de l'application elle-même
electron-updater, fournisseur générique `https://d1tik0o5ahgjm.cloudfront.net/peugeot/latest.yml`.
Hors périmètre d'OpenPU.
