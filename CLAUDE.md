# CLAUDE.md — CubeKid

Ce dépôt est un fork de [78/xiaozhi-esp32](https://github.com/78/xiaozhi-esp32) qui sert de base à **CubeKid**,
un compagnon ludique pour enfants de 6 à 9 ans (CP–CE2), fait pour la famille et non pour la vente.
Le cahier des charges fait foi : <https://claude.ai/artifact/9CGASW6XVtH5n3gTQNaB8c>.
Le plan de réalisation détaillé est dans [`docs/cubekid-plan.md`](docs/cubekid-plan.md) : lis-le avant tout travail de fond.

Réponds et commente en français dans les échanges. Le code, les identifiants et les messages de commit
suivent le style du dépôt (anglais pour le code C++, voir `docs/code_style.md`).

## Règles du firmware amont

Les règles d'architecture, de build et de validation du projet XiaoZhi s'appliquent telles quelles :

@AGENTS.md

## Ce qu'est CubeKid, en une phrase

La boîte **lance une activité réelle** (une mission, un coloriage, une enquête), **imprime un support A4**
sur l'imprimante Wi-Fi de la maison, **puis se tait**. L'enfant manipule, découpe, cherche et joue avec
d'autres ; il ne passe pas son temps à parler à la machine.

## Règles produit (non négociables)

Toute fonctionnalité, tout texte et toute consigne système doivent respecter ces règles.
Si une demande les contredit, signale-le avant d'écrire le code.

1. **Jamais de note, de score, de classement, de chrono, de série (« streak ») ni de badge.**
   Les encouragements portent sur l'effort. Aucun compte à rebours, aucune comparaison entre enfants.
2. **La boîte parle peu.** Réponses de 3 phrases maximum, puis silence. Pas de relance automatique.
3. **Personnalisation saisie par le parent**, dans l'app parent uniquement (prénom, âge, niveau, goûts,
   entourage, peurs). Rien n'est déduit de ce que dit l'enfant : pas de module mémoire, pas d'extraction
   d'informations depuis les transcriptions.
4. **Micro actif seulement pendant l'appui sur le bouton « Parle ».** Pas de mot d'éveil, pas d'écoute
   permanente, pas de mode « realtime ». La caméra ne sert qu'au jeu du caméléon (couleur de l'objet montré) :
   allumée seulement pendant ce jeu, image analysée dans la boîte puis effacée, rien n'est envoyé.
5. **Aucune donnée de l'enfant vers un serveur tiers par défaut.** La boîte ne parle qu'au serveur de la
   maison, jamais au serveur public XiaoZhi (`api.tenclass.net`). Aucun audio conservé, transcriptions
   effacées après la réponse. Le fournisseur d'IA cloud doit s'engager à ne pas entraîner sur les données.
6. **Pas de look « bébé »** : visuels sobres, voix naturelle, ton d'égal à égal avec une enfant de 8 ans.
7. **Manipulation d'abord** : boutons, cartes NFC et papier sont l'interface principale ; la voix est un bonus.
   L'écran n'affiche qu'une émotion (6 au total) et le prénom, plus le dessin d'une carte NFC
   pendant 2 secondes quand elle est posée (cartes magiques, choix du parent le 19 décembre).
8. **Sécurité** : volume plafonné, impressions limitées par jour et par plage horaire (réglables par le parent),
   histoires sensibles (peur, deuil, séparation) validées par le parent avant d'être racontées,
   chansons originales ou du domaine public uniquement.

## Périmètre de la V1 (ne rien ajouter sans test d'un mois)

- 4 boutons : **Histoire**, **Jeu**, **Créer**, et **Parle** (appuie-pour-parler).
- 30 cartes NFC NTAG215 : animaux, nombres, opérations (+ − ×), saisons.
- Une seule matière : les **maths en 3 niveaux** (CP, CE1, CE2).
- Impression de PDF A4 sur l'imprimante Wi-Fi de la maison.
- App parent : profil enfant, niveau, cartes, quotas.
- Fin de parcours (étapes 11 à 30 du plan) : le caméléon (caméra), la boîte qu'on secoue, la bille qui roule, le ciel magique,
  la peinture lumineuse, le perroquet rigolo, la boussole au trésor, le souffle magique, la batterie, l'aquarium, la toupie,
  les couleurs en écho, le feu d'artifice, la marchande (à retravailler), le nombre mystère,
  un indicateur de batterie discret (étape 26), le kaléidoscope musical (étape 27),
  le piano lumineux (étape 28), le dessin magique et le jeu Calculer, deux jeux séparés (étape 29),
  et les cartes Contact « Appeler papa », « Appeler maman » et « J'ai besoin de toi » : un seul message par carte,
  Telegram d'abord et SMS Free Mobile en secours (étape 30).
- Tous les jeux à l'écran sont rangés dans **la boîte à jeux** : une carte par jeu, doigt gardé pour jouer,
  double toucher pour le jeu suivant, maison « Jeu suivant / Reprendre » dans chaque jeu (plan, 4.6).
- La boîte retient plusieurs Wi-Fi, se règle par QR code et retrouve seule le PC de la maison (plan, 4.7).
- En essai, hors V1 : les **messages avec la famille** par le bot Telegram (messages tout faits en image, signés
  « Emma (via la boîte) », réponses écrites lues à voix haute et messages vocaux), voir le plan, section 10.
- Hors V1 : autre usage de la caméra, dessin → BD, musique générée, mode copains, autres matières.

Si une tâche sort de ce périmètre, dis-le et propose de la noter pour « plus tard » plutôt que de la coder.

## Matériel

| Élément | Référence | Branchement |
|---|---|---|
| Carte principale | M5Stack CoreS3 complète **K128** (ESP32-S3, 16 Mo flash, 8 Mo PSRAM, batterie 500 mAh) | — |
| Répartiteur Grove | Hub Grove 1 → 3 | Port A (rouge) de la CoreS3 |
| Lecteur NFC | Unit RFID2 **U031-B** (WS1850S, compatible MFRC522), I2C `0x28` | Répartiteur |
| Entrées/sorties | Unit PbHub (STM32, I2C `0x61`) | Répartiteur |
| Boutons | 4 boutons arcade | 4 canaux du PbHub |
| LEDs | Bande SK6812 (A093) | 1 canal du PbHub |

Port A de la CoreS3 : SDA = GPIO 2, SCL = GPIO 1 (à confirmer sur la page CoreS3 de M5Stack).
C'est un **bus I2C distinct** du bus interne (GPIO 12/11, port 1) qui porte l'AXP2101, l'AW9523,
les codecs audio et le tactile. Ne mélange pas les deux.

## Où va le code CubeKid

Tout le code propre à CubeKid vit dans des chemins nouveaux, pour que les mises à jour amont restent faciles
à fusionner :

- `main/boards/m5stack/cubekid/` : **nouvelle board** dérivée de `m5stack/core-s3`
  (même modèle que `m5stack/stackchan`, qui réutilise `core-s3/cores3_audio_codec.cc`).
  Ne modifie jamais `main/boards/m5stack/core-s3/` : l'identité d'une board compte pour l'OTA.
  Les pilotes RFID2 et PbHub, le lecteur de boutons, les LEDs et les outils MCP `self.cubekid.*` vont ici.
- `main/` (cœur) : seulement des changements **petits et génériques** dont la board a besoin
  (par exemple l'envoi d'un événement au serveur sans ouvrir le micro). Chaque changement du cœur
  est justifié dans la PR et respecte les règles d'AGENTS.md (state machine, `Schedule()`, deux transports).
- `cubekid/service/` : service Python (FastAPI) de la maison : missions, profils, app parent, PDF, impression.
- `cubekid/xiaozhi-server/` : configuration et petit greffon pour le serveur auto-hébergé
  [xinnan-tech/xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server) (Python, MIT).
- `cubekid/content/` : catalogue des cartes, modèles HTML des fiches A4, textes de base.

## Architecture en bref

```
Enfant ── boutons / carte NFC / bouton Parle
   │
CoreS3 (firmware CubeKid) ── WebSocket ──► xiaozhi-server (maison, Docker)
   ▲   outils MCP self.cubekid.*               │  STT → LLM → TTS (fournisseur cloud choisi)
   │                                           │  greffon CubeKid
   └──────── TTS, émotion, LEDs ◄──────────────┤
                                               ▼  HTTP local
                                    cubekid-service (FastAPI + SQLite)
                                      profils · moteur de missions · PDF A4
                                               │  IPP / CUPS
                                               ▼
                                    Imprimante Wi-Fi de la maison
```

- Les **boutons Histoire/Jeu/Créer** et les **cartes** envoient un événement `{"type":"cubekid", ...}` au serveur,
  **sans ouvrir le micro**. Le moteur de missions (déterministe) choisit l'activité selon le profil et le niveau,
  imprime la fiche et renvoie une phrase courte que la boîte dit.
- Le **bouton Parle** déclenche une écoute en mode manuel (`kListeningModeManualStop`) tant qu'il est appuyé.
- Le serveur pilote la boîte par les **outils MCP** de l'appareil (`docs/mcp-usage.md`) : LEDs, écran.
- Le détail (format des messages, outils MCP, schéma de données) est dans `docs/cubekid-plan.md`.

## Commandes

Firmware (voir aussi AGENTS.md) :

```sh
source /chemin/vers/esp-idf/export.sh          # ESP-IDF 6.x (release/v6.1 de préférence)
python3 scripts/build.py --list-boards
python3 scripts/build.py m5stack/core-s3 --name m5stack-core-s3   # board d'origine, pour comparer
python3 scripts/build.py m5stack/cubekid --name m5stack-cubekid   # une fois la board créée
idf.py -p <port> flash monitor
python3 -m unittest discover -s scripts/tests -v
```

Service et serveur (une fois créés) :

```sh
cd cubekid/service && python3 -m pytest
docker compose -f cubekid/docker-compose.yml up -d
```

## Façon de travailler

- Avance **une étape du plan à la fois** (`docs/cubekid-plan.md`, section « Étapes de la V1 »)
  et arrête-toi au critère de fin de l'étape.
- Lis l'implémentation existante la plus proche avant d'en écrire une (`m5stack/stackchan` pour une board
  dérivée de la CoreS3, `main/boards/common/button.*`, `main/led/`, `main/mcp_server.*`).
- Les tâches matérielles (I2C, NFC, boutons) tournent dans leur propre tâche FreeRTOS et passent par
  `Application::Schedule()` pour toucher à l'application. Jamais de blocage de la boucle principale.
- Tout texte prononcé ou imprimé passe par le moteur de missions ou par la consigne système stricte,
  puis par le filtre de sortie. Pas de texte d'enfant codé en dur dans le firmware, sauf les messages
  hors ligne.
- Une compilation réussie n'est pas une validation : dis toujours ce qui reste à tester sur la vraie boîte.
- Ne pousse pas et n'ouvre pas de PR sans que la personne l'ait demandé.
