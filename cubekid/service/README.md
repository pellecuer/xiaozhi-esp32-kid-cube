# cubekid-service

Service de la maison : profil de l'enfant, catalogue des cartes, moteur de missions de maths (étape 6 du plan),
fiches A4 et impression avec quotas (étape 7), app parent (étape 8),
cartes Contact « Appeler papa / maman » (étape 30), messages avec la famille (essai) et liste des Wi-Fi de la boîte.

## Lancer les tests

```sh
cd cubekid/service
python3 -m venv .venv && . .venv/bin/activate
pip install -e '.[test]'
python3 -m pytest
```

## Lancer le service

```sh
CUBEKID_DB=cubekid.sqlite3 uvicorn cubekid_service.app:create_app --factory --host 0.0.0.0 --port 8090
```

## Essayer une fiche sans la boîte

```sh
python3 -m cubekid_service.essai --niveau CE1 --carte operation-plus --nom Léa                # imprime
python3 -m cubekid_service.essai --niveau CP --carte nombre-7 --pdf fiche.pdf                 # sans papier
```

## App parent

`http://<IP_DU_PC>:8090/parent`, depuis le PC ou un téléphone de la maison. À la première visite, choisir un code
parent (4 à 8 chiffres, gardé haché). On y règle : prénom et niveau, fiches par jour et horaires, volume maximal,
cartes (la dernière carte inconnue lue par la boîte est proposée à l'enregistrement), berceuses enregistrées,
canal des alertes (Telegram d'abord ou SMS d'abord), Wi-Fi que la boîte doit retenir (nom, mot de passe, lieu),
et « tout effacer » (profil, cartes, réglages, berceuses, journal des impressions et code). Session de 2 heures ; 5 codes faux bloquent une minute.
Les pages passent en HTTP sur le réseau de la maison : ne pas ouvrir ce port vers Internet.

## Histoires sensibles

Une histoire marquée `sensitive` (peur, deuil, séparation…) n'est racontée qu'après validation dans l'app parent,
qui en montre le texte complet.

## Impression

L'imprimante de la maison (HP ENVY Photo 6200) n'accepte pas le PDF en IPP : elle ne lit que PCLm, PWG raster
et URF. Les fiches passent donc par le CUPS du PC (`lp -d ENVY_Photo_6200`), qui fait la conversion.
En Docker, le socket CUPS de l'hôte est monté dans le conteneur. Sans `CUBEKID_PRINTER_QUEUE`, les PDF sont
écrits dans le dossier `prints/` au lieu d'être imprimés.

Quotas réglables (table `settings`, plus tard dans l'app parent) : 3 fiches par jour, de 8 h à 20 h.
Hors quota ou hors horaires, la boîte le dit en une phrase et n'imprime rien. Si l'imprimante ne répond pas,
une phrase d'excuse, LEDs `erreur`, pas de nouvel essai. `print_log` sert seulement aux quotas.

## API

`POST /events` reçoit un événement de la boîte et renvoie ce qu'elle doit dire et imprimer :

```json
{"device_id": "box", "event": "card", "uid": "04A1B2C3D4E5F6"}
{"device_id": "box", "event": "button", "button": "jeu"}
```

```json
{"say": "Léa, ta mission soustractions s'imprime. Prends des objets pour t'aider.",
 "emotion": "happy", "leds": "impression",
 "sheet": {"kind": "calcul", "title": "Mission soustractions", "intro": "…", "items": ["7 − 3 = ____", "…"], "footer": "…"}}
```

## Règles du moteur

| Boutons et cartes | CP | CE1 | CE2 |
|---|---|---|---|
| Carte nombre N + Jeu | va chercher N objets, une case par objet | N objets en deux tas, écrire l'addition | N objets en groupes de 2 et de 3 |
| Carte + ou − + Jeu | 5 calculs jusqu'à 10 | 6 calculs jusqu'à 100 | 8 calculs jusqu'à 1 000 |
| Carte × + Jeu | tas d'objets (addition répétée) | tables de 2 à 5 | tables de 2 à 9 |
| Jeu seul | chasse aux objets avec un nombre de 3 à 10 | idem | idem |
| Carte seule | la boîte nomme la carte et attend un bouton | | |
| Histoire avant 18 h | une blague ou une comptine traditionnelle (`content/stories.json`) | | |
| Histoire à partir de 18 h | une histoire originale avec le prénom et le doudou (avec une carte animal, l'histoire de cet animal), puis une berceuse | | |
| Créer (avec ou sans carte saison) | coloriage magique : sommes jusqu'à 10 | sommes et différences jusqu'à 20 | tables de 2 à 9 |

Le coloriage magique suit la saison du mois, ou celle de la carte posée : sapin, tulipes, soleil, champignon.
Chaque case porte un calcul ; son résultat donne la couleur, les autres cases restent blanches.

## Berceuses

Le soir, après l'histoire, `POST /events` renvoie `"music": "<id>"` ; le greffon télécharge `GET /music/<id>` et le
fait jouer par la boîte. Sans enregistrement du parent, ce sont trois airs du domaine public (Au clair de la lune,
Ah ! vous dirai-je maman, Frère Jacques) synthétisés en boîte à musique par `music.py`. Le parent peut ajouter
ses propres enregistrements dans l'app (mp3, wav, m4a ou ogg, 15 Mo au plus), rangés dans `music/` à côté de
la base (`CUBEKID_MUSIC` pour changer de dossier) ; dès qu'il y en a, seuls ceux-là sont joués.

Une carte posée sert au prochain appui sur un bouton, dans les 2 minutes ; elle n'est gardée qu'en mémoire.
Les tests vérifient les règles produit sur toutes les réponses : 3 phrases au plus, pas de question,
aucun mot de score, de note, de chrono ou de record, ni sur la phrase ni sur la fiche.

## Cartes Contact (`POST /call`)

`{"device_id": "box", "kind": "appel" | "besoin", "who": "papa" | "maman"}` renvoie `{"sent": …, "reason": …, "say": "J'ai prévenu papa !"}`.
Un seul message par carte : celui du canal choisi dans l'app parent (Telegram par défaut), et l'autre seulement si le
premier n'a pas pu partir. Papa : Telegram dans sa discussion privée avec le bot, ou SMS Free Mobile ; maman : Telegram
seulement, dans sa propre discussion. Aucun prénom dans le message. « appel » de 8 h à 20 h 30, 5 minutes d'écart et
3 par heure ; « besoin » à toute heure, 2 minutes d'écart ; chaque parent compté à part ; rien n'est gardé sur disque.

## Messages avec la famille (essai, hors V1)

`GET /family/presets` donne les six messages tout faits ; `POST /family/send` `{"device_id": "box", "preset": "fini"}` en envoie un, signé
du prénom de l'app parent (« Emma (via la boîte) : J'ai fini ! »), dans la discussion privée du parent (ou le groupe).
Le service lit les réponses du bot : seuls les parents et le groupe familial sont écoutés. `GET /family/next` donne la
réponse suivante (texte, voix Mistral ou message vocal converti en WAV par ffmpeg, à lire avec `GET /family/<id>/audio`),
`POST /family/<id>/done` l'efface. Réponses en mémoire seulement, effacées une fois lues ou au bout d'un jour.

## Wi-Fi de la boîte (`GET /box/wifi`)

Les Wi-Fi saisis dans l'app parent, une ligne `ssid<TAB>mot de passe` par réseau, pour que la boîte les retienne.
Réseau de la maison seulement. `GET /health` renvoie `{"service": "cubekid"}` : la boîte s'en sert pour retrouver le PC.

## Variables de `cubekid/.env` (jamais dans git)

| Variable | Rôle |
|---|---|
| `CUBEKID_TELEGRAM_TOKEN` | Jeton du bot Telegram |
| `CUBEKID_TELEGRAM_TO` | Discussion privée de papa avec le bot (alertes et messages de l'enfant) |
| `CUBEKID_TELEGRAM_TO_MAMAN` | Discussion privée de maman avec le bot (ses cartes Contact) |
| `CUBEKID_TELEGRAM_CHAT` | Groupe familial (réponses aux messages ; sert aussi d'envoi sans `CUBEKID_TELEGRAM_TO`) |
| `CUBEKID_SMS_USER`, `CUBEKID_SMS_KEY` | Option Free Mobile « Notifications par SMS », en secours pour papa |
| `CUBEKID_CONTACT_NAME`, `CUBEKID_CONTACT_NAME_MAMAN` | Comment la boîte nomme chaque parent (« papa », « maman ») |
| `CUBEKID_CALL_FROM`, `CUBEKID_CALL_UNTIL`, `CUBEKID_CALL_GAP_MIN`, `CUBEKID_CALL_PER_HOUR`, `CUBEKID_NEED_GAP_MIN` | Règles des cartes Contact, si les valeurs par défaut ne conviennent pas |
| `CUBEKID_MISTRAL_KEY`, `CUBEKID_MISTRAL_VOICE` | Voix des réponses lues ; par défaut, celles du xiaozhi-server |
