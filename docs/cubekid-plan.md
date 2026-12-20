# CubeKid — plan de réalisation de la V1

Ce document traduit le cahier des charges (<https://claude.ai/artifact/9CGASW6XVtH5n3gTQNaB8c>, qui fait foi)
en plan de code ancré dans ce dépôt. Les règles produit sont résumées dans [`CLAUDE.md`](../CLAUDE.md).
Les points marqués **(à vérifier)** n'ont pas été testés sur le matériel et doivent être confirmés au moment de l'étape.

## 1. Vue d'ensemble

Trois logiciels, tous sous ton contrôle :

| Composant | Où | Langage | Rôle |
|---|---|---|---|
| Firmware CubeKid | `main/boards/m5stack/cubekid/` (+ petits ajouts génériques dans `main/`) | C++ / ESP-IDF 6.x | Boutons, cartes NFC, LEDs, écran, voix appuie-pour-parler |
| xiaozhi-server | Image Docker de [xinnan-tech/xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server), config et greffon dans `cubekid/xiaozhi-server/` | Python | Connexion de la boîte, STT → LLM → TTS, appel des outils MCP de la boîte |
| cubekid-service | `cubekid/service/` | Python (FastAPI, SQLite, WeasyPrint) | Profils, catalogue de cartes, moteur de missions, PDF A4, impression, app parent |

Le tout tourne à la maison (mini-PC ou NAS, `docker compose`). Seuls les appels STT, LLM et TTS sortent vers
le fournisseur d'IA choisi (question ouverte du cahier des charges).

### Deux chemins d'interaction

**Chemin « manipulation » (principal)** : bouton Histoire/Jeu/Créer ou carte posée.

1. Le firmware envoie un événement `cubekid` au serveur, **sans ouvrir le micro**.
2. Le greffon CubeKid de xiaozhi-server transmet l'événement à cubekid-service.
3. Le moteur de missions choisit l'activité (profil, niveau, carte, saison, quotas), génère le PDF et l'envoie
   à l'imprimante.
4. Il renvoie une réponse courte : phrase à dire (≤ 3 phrases), émotion, motif de LEDs.
5. Le greffon fait dire la phrase par le TTS et appelle l'outil MCP `self.cubekid.set_leds`. La boîte se tait.

**Chemin « voix » (bonus)** : bouton Parle maintenu.

1. Le firmware écoute en mode manuel (`kListeningModeManualStop`) tant que le bouton est appuyé.
2. xiaozhi-server fait STT → LLM (consigne système stricte, profil injecté par le greffon) → filtre → TTS.
3. Après la réponse, la boîte revient à l'état `Idle` (comportement actuel du mode manuel, voir
   `main/application.cc`, traitement de `tts`/`stop`).

## 2. Ce que le dépôt fournit déjà

| Besoin | Existant dans le dépôt | Fichier |
|---|---|---|
| Board CoreS3 (audio AW88298 + ES7210, écran ILI9342, tactile, AXP2101, AW9523) | Board complète | `main/boards/m5stack/core-s3/` |
| Board dérivée de la CoreS3 | StackChan réutilise le codec de la CoreS3 sans le copier | `main/boards/m5stack/stackchan/`, `main/CMakeLists.txt` |
| Outils exposés au serveur | `McpServer::AddTool` / `AddUserOnlyTool` | `main/mcp_server.*`, `docs/mcp-usage.md` |
| Boutons GPIO | Classe `Button` (iot_button) | `main/boards/common/button.*` |
| LEDs | `CircularStrip`, `SingleLed` (GPIO direct, pas via PbHub) | `main/led/` |
| Appuie-pour-parler | `Application::StartListening()` / `StopListening()` | `main/application.h`, exemples dans `bread-compact-esp32-lcd` |
| Texte envoyé au serveur | `listen` + `state:"detect"` + `text` (`Protocol::SendWakeWordDetected`) — **mais ouvre ensuite le micro** | `main/protocols/protocol.cc`, `main/application.cc` |
| Message audio poussé par le serveur à l'arrêt | `notify` (URL Ogg Opus + sous-titres), micro jamais ouvert | `docs/notify.md` |
| Messages serveur → appareil | `tts`, `stt`, `llm` (émotion), `mcp`, `alert`, `custom` | `docs/websocket.md` |
| Adresse du serveur | `CONFIG_OTA_URL` (défaut : `https://api.tenclass.net/xiaozhi/ota/`), modifiable aussi par la page de configuration Wi-Fi | `main/Kconfig.projbuild` |
| Mot d'éveil | `CONFIG_WAKE_WORD_DISABLED` disponible | `main/Kconfig.projbuild` |
| Langue | `CONFIG_LANGUAGE_FR_FR` | `main/Kconfig.projbuild` |

Côté serveur xinnan-tech : `config.yaml` propose `delete_audio: true`, un choix de module mémoire
(il faut `nomem`), une `prompt` système, et un gestionnaire `listen`/`detect` qui envoie au LLM tout texte reçu
(`core/handle/textHandler/listenMessageHandler.py`). Les types de messages texte acceptés sont listés dans
`core/handle/textMessageType.py` : un type `cubekid` devra y être ajouté par le greffon.

## 3. Matériel et câblage

```
CoreS3 K128 ── Port A (rouge, I2C : SDA G2 / SCL G1, à vérifier)
                 └── Hub Grove 1→3
                       ├── Unit RFID2 U031-B (WS1850S, I2C 0x28)
                       └── Unit PbHub (I2C 0x61)
                             ├── canal 0 : bouton Histoire
                             ├── canal 1 : bouton Jeu
                             ├── canal 2 : bouton Créer
                             ├── canal 3 : bouton Parle
                             └── canal 4 : bande LED SK6812 (A093)
```

Points à vérifier pendant l'étape 3 :

- Le port A est un **second bus I2C** (port `I2C_NUM_0`), séparé du bus interne (port 1, GPIO 12/11).
- La sortie 5 V du port A doit être active sur batterie (BUS_OUT_EN via l'AW9523 et la config de l'AXP2101,
  initialisés dans `m5stack_core_s3.cc`) **(à vérifier)**.
- Le PbHub doit être en version v1.1 (U041-B) pour piloter une bande RGB sur un canal **(à vérifier)**.
  Sinon, brancher la bande sur un GPIO libre et utiliser `main/led/circular_strip.*`.
- Le PbHub n'a pas d'interruption : les boutons sont lus par scrutation I2C (toutes les 20–30 ms).
- Le RFID2 ne lit qu'à moins de 2 cm : prévoir une zone de pose marquée sur la coque.

## 4. Firmware

### 4.1 Nouvelle board `m5stack/cubekid`

Suivre `docs/custom-board.md` et la chaîne de AGENTS.md :
`config.json` → `scripts/build.py` → `main/Kconfig.projbuild` → `main/CMakeLists.txt` → sources et `config.h`.

- Dossier `main/boards/m5stack/cubekid/` avec `config.h`, `config.json`, `cubekid_board.cc`, `README.md`.
- `config.json` : `"type": "m5stack-cubekid"`, `"target": "esp32s3"`, build `m5stack-cubekid`, et dans
  `sdkconfig_append` au minimum :
  `CONFIG_SPIRAM_MODE_QUAD=y`, `CONFIG_WAKE_WORD_DISABLED=y`, `CONFIG_LANGUAGE_FR_FR=y`.
  Pas d'options caméra.
- `Kconfig.projbuild` : `config BOARD_TYPE_M5STACK_CUBEKID`, `depends on IDF_TARGET_ESP32S3`.
- `CMakeLists.txt` : bloc `elseif(CONFIG_BOARD_TYPE_M5STACK_CUBEKID)` calqué sur `STACKCHAN`, qui ajoute
  `boards/m5stack/core-s3/cores3_audio_codec.cc` aux sources.
- Classe `CubeKidBoard : public WifiBoard` reprenant l'init de `M5StackCoreS3Board`
  (PMIC, AW9523, écran, tactile, codec), **sans caméra** (`GetCamera()` renvoie `nullptr`) jusqu'à l'étape 11 (caméléon), où la board pilote la caméra
  elle-même, sans l'exposer à l'IA.
- Un seul `DECLARE_BOARD(CubeKidBoard)`.

Garde-fous à coder dans la board :

- **Serveur** : au démarrage, si l'URL OTA contient `tenclass.net`, ne pas lancer de conversation et afficher
  « Serveur de la maison non configuré ». L'URL du serveur maison se règle par menuconfig ou par la page
  de configuration Wi-Fi (option avancée).
- **Volume plafonné** : valeur maximale lue dans les réglages NVS (clé nouvelle, par exemple
  `cubekid.max_vol`), appliquée en surchargeant le réglage du volume dans la board. L'outil commun
  `self.audio_speaker.set_volume` ne doit jamais dépasser ce plafond.
- **Pas d'outils de recherche web** : ne pas renseigner de clé Tavily/Firecrawl.

### 4.2 Bus du port A, PbHub et boutons

- Fichiers : `pbhub.h/.cc` (pilote I2C), `cubekid_inputs.h/.cc` (tâche de scrutation).
- Pilote PbHub : porter en C++ le protocole de registres de la bibliothèque officielle M5Stack
  (M5Unit-PbHub / M5Unit-HUB) : lecture numérique par canal, réglage du nombre de LEDs et de leur couleur.
- Tâche FreeRTOS dédiée, scrutation toutes les 20–30 ms, anti-rebond logiciel (~30 ms), détection
  appui/relâchement.
- Actions :
  - **Parle** appuyé → `Application::GetInstance().StartListening()` ; relâché → `StopListening()`.
  - **Histoire / Jeu / Créer** relâché → événement `button` (voir 4.4).
- Ne jamais appeler l'application directement depuis la tâche sans passer par `Schedule()` si la méthode
  ne le fait pas déjà.

### 4.3 Lecteur NFC RFID2

- Fichiers : `rfid2.h/.cc`. Le WS1850S se pilote comme un MFRC522 en I2C (adresse `0x28`).
  Partir d'une implémentation MFRC522 existante (par exemple le composant ESP-IDF `abobija/rc522`,
  si sa version courante gère l'I2C et ESP-IDF 6 **(à vérifier)**), sinon porter le minimum :
  REQA/WUPA, anticollision cascade 1 et 2, lecture de l'UID 7 octets des NTAG215.
- Scrutation toutes les 150–250 ms dans la même tâche que les boutons ou une tâche voisine.
- Événement `card` à la **pose** d'une carte (UID nouveau ou carte reposée après retrait), pas en continu.
- La boîte n'envoie que l'UID en hexadécimal. La correspondance UID → carte (lion, 7, +, hiver…) vit dans
  cubekid-service, éditable dans l'app parent, sans reflasher.
- **Cartes magiques** (choisi par le parent après l'essai `cubekid/hardware-tests/cartes_magiques/`) :
  à la pose, chaque carte a sa petite surprise immédiate, avant la mission : un court jingle original
  (quelques notes, joué par la boîte même hors ligne), une couleur et une animation de LEDs propres à la carte,
  et l'émotion assortie à l'écran. Le **dessin** de la carte (lion, flocon…) s'affiche 2 secondes à l'écran,
  puis l'écran revient à l'émotion et au prénom (règle 7 élargie par le parent) ; il est aussi imprimé sur la
  fiche A4. Les dessins sont des images sobres rangées dans les assets de la board. Le jingle et la couleur sont rangés dans le catalogue des cartes de
  cubekid-service (`cubekid/content/`) et renvoyés dans la réponse à l'événement `card` ; la board garde
  une surprise par défaut pour une carte inconnue ou sans serveur. À faire avec les étapes 4 et 5.
  Leçon de l'essai : les UID des NTAG215 d'un même lot sont très proches, ne jamais choisir quoi que ce soit
  par un hachage de l'UID, toujours passer par le catalogue.

### 4.4 Événements boîte → serveur

Le message existant `listen`/`detect` ne convient pas : après l'envoi, `ContinueWakeWordInvoke()` passe en
écoute et ouvre le micro, ce qui contredit la règle « micro seulement sur Parle ». Il faut un petit ajout
générique dans le cœur :

- `Protocol::SendDeviceEvent(const std::string& json_fields)` dans `main/protocols/protocol.*`, qui envoie
  `{"session_id":"…","type":"cubekid", …}` par `SendText` (valable pour WebSocket et MQTT/UDP).
- `Application::SendDeviceEvent(...)` qui, depuis `Idle`, ouvre le canal si besoin (état `Connecting`),
  fixe le mode d'écoute à `kListeningModeManualStop`, envoie l'événement et revient à `Idle`
  **sans** démarrer l'écoute. Le `tts`/`start` du serveur fera passer la boîte en `Speaking`, puis
  `tts`/`stop` la ramènera à `Idle`.
- Construire le JSON avec cJSON, pas par concaténation.

Format des messages :

```json
{"session_id":"…","type":"cubekid","event":"button","button":"histoire"}
{"session_id":"…","type":"cubekid","event":"button","button":"jeu"}
{"session_id":"…","type":"cubekid","event":"button","button":"creer"}
{"session_id":"…","type":"cubekid","event":"card","uid":"04A1B2C3D4E5F6"}
```

C'est l'étape la plus incertaine : la commencer par un essai minimal (étape 5) avant d'écrire le moteur.

### 4.5 Outils MCP de la boîte

Enregistrés dans la board avec `McpServer::AddTool` (voir `docs/mcp-usage.md`) :

| Outil | Paramètres | Effet |
|---|---|---|
| `self.cubekid.set_leds` | `pattern` (string : `off`, `calme`, `mission`, `impression`, `erreur`, `veilleuse`), `r`, `g`, `b` (0–255) | Motif de la bande LED |

**LEDs qui dansent** (choisi par le parent après l'essai `cubekid/hardware-tests/leds_voix/`) : la bande suit
le volume de la voix de la boîte et des berceuses (niveau du son joué, sans micro), et celui de la voix de
l'enfant **seulement pendant l'appui sur Parle** (le micro est déjà ouvert). Le niveau est calculé dans la board
et jamais conservé. Aucune écoute en dehors de Parle (règle 4). À faire avec l'étape 3.

Outils réservés au greffon, cachés au LLM (`AddUserOnlyTool`), avec les valeurs saisies dans l'app parent :

| Outil | Paramètres | Effet |
|---|---|---|
| `self.cubekid.show_name` | `name` (string) | Affiche le prénom à l'écran |
| `self.cubekid.set_volume` | `volume` (10–100) | Règle le volume et en fait le plafond, stocké en NVS |
| `self.cubekid.get_last_card` | — | Dernier UID lu, pour enregistrer une nouvelle carte |

L'émotion affichée passe par le message `llm` existant (`"emotion": "happy"`). Les 6 émotions de la V1 sont
à choisir parmi celles que l'écran gère déjà, puis remplacées plus tard par les dessins de l'enfant (assets).

### 4.6 La boîte à jeux (menu des jeux à l'écran)

Essai Arduino validé par le parent le 20 décembre (`cubekid/hardware-tests/boite_a_jeux/`), à reprendre dans la board :
les 22 jeux qui marchent sur la CoreS3 seule (étapes 11 à 29, plus la harpe magique, les cartes magiques et le niveau
de batterie) derrière un seul menu en cartes.

- **Une grande carte par jeu**, sur tout l'écran, à la couleur du jeu, avec une vignette dessinée pour les enfants
  qui ne lisent pas encore. Pas de flèches.
- **Garder le doigt** sur la carte pour jouer : un anneau se remplit, puis un écran à la couleur du jeu s'affiche
  et le jeu démarre sans redémarrer la boîte.
- **Toucher deux fois vite** pour passer au jeu suivant : la page tourne en 3D (un glissement marche aussi).
- **La maison** en haut à gauche, dans chaque jeu : un toucher ouvre une question plein écran, « Jeu suivant »
  (double flèche : retour au menu, sur la carte du jeu d'après) ou « Reprendre » (simple flèche). Sans réponse en 6 s, le jeu reprend. Un appui court sur le bouton d'allumage ramène aussi au menu.
- Le **dessin magique** et **Calculer** sont deux jeux séparés (étape 29).
- Ni score, ni chrono, ni compte : la boîte à jeux ne garde rien d'une partie à l'autre.

### 4.7 Réseau : déplacer la boîte sans la reprogrammer

Fait le 20 décembre dans les croquis qui parlent au PC (`cubekid/hardware-tests/reseau/cubekid_reseau.h`, copié
dans `appel_papa/` et `messages_famille/` par `copier.py`) ; à reprendre dans la board.

- La boîte **retient jusqu'à 8 Wi-Fi** (maison, mamie, vacances) en flash et rejoint le plus fort qu'elle entend.
- **Sans Wi-Fi connu**, elle ouvre son propre Wi-Fi « CubeKid » (mot de passe propre à la boîte, affiché à l'écran)
  et montre un **QR code** : depuis un téléphone, on choisit le Wi-Fi du lieu dans une liste et on tape son mot de passe.
- À la maison, elle reçoit la **liste des Wi-Fi saisie dans l'app parent** (`GET /box/wifi`, réseau de la maison seulement).
- Elle **retrouve le PC ou le Raspberry Pi toute seule** : dernière adresse qui a marché, puis celle de `config_local.h`
  s'il existe, puis toutes les adresses du réseau local, en demandant `GET /health` (`{"service":"cubekid"}`).
  La recherche tourne dans sa propre tâche et ne bloque pas l'écran ; sans PC, la boîte le dit et cherche de nouveau toutes les minutes.
- `config_local.h` devient facultatif. Le firmware CubeKid final garde en plus le mode de réglage du Wi-Fi d'XiaoZhi.

## 5. Serveur xiaozhi-server (auto-hébergé)

- Déploiement « serveur seul » (sans manager-api ni base MySQL) avec Docker, à partir de la doc du dépôt
  xinnan-tech. Fichier `cubekid/docker-compose.yml` qui lance xiaozhi-server et cubekid-service.
- `cubekid/xiaozhi-server/config.yaml` (surcharge, jamais de clé d'API dans git : variables d'environnement
  ou fichier `.env` ignoré) :
  - `delete_audio: true` ;
  - module mémoire `nomem` ;
  - pas de plugins de recherche, météo, actualités ou musique ;
  - `wakeup_words` vides, `enable_greeting: false` ;
  - `prompt` : consigne système CubeKid (voir 7) ;
  - STT, LLM et TTS : fournisseurs choisis selon la question ouverte, voix française naturelle.
- Greffon CubeKid (`cubekid/xiaozhi-server/plugin/`), monté en volume dans le conteneur :
  - un gestionnaire de message texte `cubekid` (classe dérivée de `TextMessageHandler`, type ajouté à
    `TextMessageType`) qui appelle `POST http://cubekid-service/events` et fait dire la phrase reçue par le TTS
    (même mécanisme que le chemin `[device_call]` de `listenMessageHandler.py`) ;
  - l'injection du profil (prénom, niveau, goûts) dans la consigne système au début de chaque connexion ;
  - un filtre de sortie appliqué au texte avant le TTS.
  - Garder ce greffon **petit** et noter dans son README les fichiers amont qu'il touche, pour suivre les
    mises à jour de xinnan-tech.
- Vérifier qu'aucun rapport (ASR report, manager) n'est envoyé ailleurs et que les transcriptions ne sont
  pas journalisées en clair.

## 6. cubekid-service

API locale (réseau de la maison uniquement) :

| Route | Rôle |
|---|---|
| `POST /events` | Reçoit `{device_id, event, button?, uid?}`, renvoie `{say, emotion, leds, print_job_id?}` |
| `GET/POST /parent/...` | Pages de l'app parent (HTML simple, protégées par un code parent) |
| `GET /music/<id>` | Berceuse à jouer (enregistrement du parent ou air du domaine public synthétisé) |
| `POST /call` | Cartes Contact : `{kind, who}` (`appel` ou `besoin`, `papa` ou `maman`), renvoie `{sent, reason, say}` |
| `GET /family/presets`, `POST /family/send` | Messages avec la famille (essai) : les six messages tout faits, envoi de l'un d'eux |
| `GET /family/next`, `GET /family/<id>/audio`, `POST /family/<id>/done` | Réponse suivante de la famille (texte, voix lue ou message vocal en WAV), puis effacement |
| `GET /box/wifi` | Wi-Fi saisis dans l'app parent, une ligne `ssid<TAB>mot de passe` par réseau |
| `GET /health` | Santé du service ; `{"service":"cubekid"}` sert aussi à la boîte pour retrouver le PC |

Données (SQLite, fichier local, effaçable depuis l'app parent) :

- `child` : prénom, âge, niveau (CP/CE1/CE2), goûts, entourage (amis, maîtresse, peluches), peurs.
- `card` : UID, type (animal, nombre, opération, saison), valeur, image.
- `activity` : identifiant, catégorie (Histoire/Jeu/Créer/Maths), niveaux, modèle A4, phrases de lancement.
- `print_log` : date et activité, **pour les quotas seulement** (jamais affiché comme un score à l'enfant).
- `settings` : quota d'impressions par jour, plages horaires, volume max, histoires sensibles en attente
  de validation.

Moteur de missions :

- Déterministe : règles simples (bouton × carte × niveau × saison) qui choisissent une activité du catalogue.
  Le LLM ne sert qu'à rédiger une histoire ou varier une consigne, à partir d'un modèle et sous la consigne
  stricte, jamais à décider de la mission.
- Montée de niveau : seulement proposée au parent dans l'app, pas automatique et jamais annoncée comme
  une note.
- Impression : modèle HTML (Jinja2) → PDF A4 (WeasyPrint) → imprimante par IPP, via CUPS (`lp`) ou
  directement (IPP Everywhere / AirPrint). Coloriages au trait, sans aplats.
- Si l'impression échoue (imprimante éteinte, papier) ou si le quota est atteint : phrase courte d'excuse,
  motif LED `erreur`, pas de nouvelle tentative en rafale.
- **Autocorrection intégrée** (principe validé par le parent le 20 décembre, issu de l'analyse Montessori) :
  chaque fiche porte son propre contrôle de l'erreur. L'enfant sait sans aide si c'est juste, sans réponse à lire
  ni à plier, et sans avoir à montrer sa fiche à un adulte (pied de fiche : « Si tu veux, montre-la à quelqu'un. »).
  - Carte « + » ou « × » : coloriage magique avec cette seule opération (une case fausse ne va pas avec le dessin),
    code secret ou boutique ; plus de liste de calculs sans contrôle.
  - Carte « − » : liste de calculs, chacun avec sa vérification par l'addition
    (« Vérifie : ton résultat + 4 doit redonner 9. ») ; pour « + » et « × », l'opération inverse ou l'autre ordre.
  - Code secret : la fiche liste les mots possibles du niveau ; un résultat absent de la clé ou un mot absent
    de la liste dit de refaire le calcul. Plus de défi imprimé à l'envers.
  - Boutique : « prix + ce qui te reste = 100 € ». Prix ronds sur une fiche, prix avec retenue sur la suivante
    (alternance selon le nombre de boutiques déjà imprimées).
  - CP : à côté de chaque calcul, des ronds à colorier ou à barrer, puis à compter.
  - Comptage : « remets tout ensemble et recompte, tu dois retrouver 7 ».
  - Parle : la consigne système interdit de donner un résultat ; la boîte propose un geste (compter avec des
    objets, refaire le calcul dans l'autre sens, regarder si le dessin ou le mot a du sens).

Activités V1 à livrer en premier (marquées V1 dans le cahier des charges) :

| Activité | Déclencheur | Fiche imprimée |
|---|---|---|
| Compter jusqu'à 10 (« pose la carte 7, va chercher 7 objets ») | Bouton Jeu + carte nombre | Fiche à cocher |
| Opérations en jouant (+ − × selon le niveau) | Bouton Jeu + carte opération | Coloriage magique, code secret, boutique ou calculs avec vérification (autocorrection) |
| Devine l'animal | Bouton Jeu, puis carte animal | — (indices dits, l'enfant pose la carte) |
| Enquête à lire (CE1–CE2) | Bouton Jeu | Énigme + indices à cacher |
| Mission maison / chasse au trésor | Bouton Jeu | Indices imprimés |
| Défi autonomie | Bouton Créer + carte saison ou bouton seul | Check-list à cocher |
| Coloriage personnalisé | Bouton Créer (+ carte animal ou saison) | Coloriage au trait |
| Histoire du soir avec prénom, peluches, amis | Bouton Histoire + 2 cartes personnages | — (racontée, 3–12 min selon le niveau) |
| Blague du jour | Bouton Histoire, appui court en journée | — |

## 7. Consigne système et contenus

La consigne système du LLM (fichier versionné `cubekid/content/prompt.fr.md`) impose :

- l'âge et le niveau de l'enfant, un vocabulaire adapté ;
- 3 phrases maximum par réponse, puis s'arrêter ;
- encourager l'effort, jamais de note, de score, de comparaison ni de chrono ;
- ne jamais donner le résultat d'un calcul ni la réponse d'une fiche : proposer un geste pour trouver sans aide ;
- sujets interdits (violence, peur gratuite, contenus adultes, conseils médicaux, achats) et renvoi vers
  un adulte en cas de question sensible ;
- ne jamais demander d'informations personnelles et ne rien mémoriser de ce que dit l'enfant ;
- ton sobre et chaleureux, pas « bébé ».

Le filtre de sortie (dans le greffon) coupe au-delà de 3 phrases et bloque une liste de mots et de motifs
(nombres présentés comme une note, « plus vite », « record »…). Les histoires sensibles sont générées à
l'avance et mises en attente de validation dans l'app parent.

## 8. Étapes de la V1, dans l'ordre

Chaque étape se termine par un critère observable. Ne pas passer à la suivante avant de l'avoir atteint.

**Règle graphique des étapes 11 à 30** (demande du parent, 19 décembre) : formes lissées (anticrénelage, `fillSmoothCircle`, `fillSmoothRoundRect` de M5GFX), police proportionnelle plutôt que la police pixel, et dessin dans un sprite envoyé d'un bloc pour éviter le scintillement.

| # | Étape | Où | Critère de fin |
|---|---|---|---|
| 0 | Poste de travail : ESP-IDF 6.x dans VS Code, build et flash de la board d'origine `m5stack/core-s3` | Machine de dev | La CoreS3 démarre avec le firmware compilé localement |
| 1 | xiaozhi-server à la maison (Docker), config sobre (5), URL OTA de la boîte pointée dessus | `cubekid/xiaozhi-server/`, `cubekid/docker-compose.yml` | Conversation en français avec la board d'origine ; aucune connexion vers `tenclass.net` (vérifiée dans les journaux du routeur ou du serveur) |
| 2 | Board `m5stack/cubekid` : copie de la CoreS3 sans caméra, sans mot d'éveil, français, garde-fou URL, volume plafonné | `main/boards/m5stack/cubekid/`, Kconfig, CMake | Build OK ; sur la boîte, la voix marche toujours (bouton tactile de l'écran en attendant les vrais boutons) |
| 3 | Port A + PbHub : 4 boutons, bande LED, Parle en appuie-pour-parler | Board | Chaque bouton est vu une seule fois par appui ; Parle ouvre et ferme le micro ; la bande LED suit `set_leds` |
| 4 | RFID2 : lecture des UID NTAG215 | Board | Les 30 cartes sont lues de façon fiable à travers la coque ; une seule détection par pose |
| 5 | Essai du canal d'événements (4.4) + greffon minimal qui répond « carte reçue » | `main/` (petit ajout), greffon | Un appui sur Jeu ou une carte posée fait parler la boîte **sans** ouvrir le micro, en WebSocket (et MQTT si utilisé) |
| 6 | cubekid-service : profils, catalogue de cartes, moteur de missions maths 3 niveaux | `cubekid/service/` | Tests pytest des règles ; `POST /events` renvoie la bonne mission pour chaque niveau |
| 7 | PDF A4 et impression IPP, quotas et horaires | `cubekid/service/`, `cubekid/content/` | Une carte posée imprime la bonne fiche sur l'imprimante de la maison ; quota atteint → message poli, rien d'imprimé |
| 8 | App parent : profil, niveau, cartes (via `get_last_card`), quotas, volume max, validation des histoires, effacement | `cubekid/service/` | Le parent configure tout sans toucher au code ; « tout effacer » vide la base |
| 9 | Consigne système, filtre de sortie, histoires et blagues | `cubekid/content/`, greffon | Sur 20 essais, aucune réponse de plus de 3 phrases ni hors sujet ; histoires sensibles bloquées tant que non validées |
| 10 | Écran : prénom + 6 émotions ; messages hors ligne (Wi-Fi ou serveur absent) | Board | L'enfant comprend l'état de la boîte sans lire de texte |
| 11 | **Le caméléon** : l'enfant montre un objet à la caméra, la bande LED prend sa couleur, rendue vive ; l'écran ne montre plus l'image mais se remplit de la couleur en temps réel, avec « Montre un objet à la caméra » (choix du parent le 20 décembre ; essai validé le 19 décembre, `cubekid/hardware-tests/cameleon/`) | Board | Caméra allumée seulement pendant ce jeu (lancé par une carte ou un bouton), signe visible tant qu'elle est allumée ; image analysée dans la boîte puis jetée, rien n'est envoyé ni gardé |
| 12 | **La boîte qu'on secoue** : la centrale inertielle de la CoreS3 détecte une secousse, LEDs en boule à neige, puis un dé à l'écran. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/boite_secouee/`) : ciel de nuit bleu-violet avec flocons pastel, dé de couleur vive aux points blancs qui arrive petit en tournant, faces qui défilent, puis repart en tournant après 5 s ; carillon doux de 3 notes avec fondu d'entrée et de sortie, volume bas | Board | Une secousse = un seul déclenchement ; pas de score ni de compte |
| 13 | **La bille qui roule** : on penche la boîte, une bille colorée roule à l'écran et attrape des étoiles qui éclatent en paillettes, traînée de lumière sur la bande LED. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/bille_qui_roule/`) : la bille accélère d'autant plus que la boîte penche, rebond doux avec petit « toc », carillon doux, volume modéré | Board | Ni score, ni chrono, ni compte d'étoiles ; la bille reste immobile boîte à plat |
| 14 | **Le ciel magique** : lumière éteinte ou main sur le haut de la boîte, la nuit tombe à l'écran (soleil couchant, lune, étoiles, Grande Ourse qui se dessine trait par trait), la bande LED scintille en bleu nuit ; le soleil se lève au retour de la lumière. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/ciel_magique/`) : capteur de lumière ambiante LTR-553 (seuils relatifs à la lumière de la pièce), transitions de 4 s, carillons doux au crépuscule et à l'aube | Board | La nuit tombe en couvrant le capteur et le jour revient en le découvrant, sans faux déclenchement à la lumière normale |
| 15 | **La peinture lumineuse** : on dessine du doigt sur l'écran, le trait passe par l'arc-en-ciel, des notes douces suivent le doigt (aiguës en haut), la bande LED reprend la couleur sous le doigt ; secouer la boîte efface tout comme une ardoise magique. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/peinture_lumineuse/`) : effacement en fondu d'environ 1 s avec scintillement blanc de la bande et glissando doux, volume modéré | Board | Le dessin suit le doigt sans retard visible ; une secousse efface, rien n'est gardé ni envoyé |
| 16 | **Le perroquet rigolo** : l'enfant parle en maintenant Parle, au lâcher le perroquet répète la phrase en voix de souris ou de géant ; il bat des ailes et ouvre le bec, la bande LED pulse avec la voix. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/perroquet_rigolo/`, où l'appui se fait sur l'écran) : la moitié gauche ou droite de l'écran choisit la voix, hauteur changée sans changer la vitesse (grains de 40 ms recollés, WSOLA) avec des facteurs modérés (×1,35 et ×0,8), 5 s au plus | Board | En mode perroquet, le son de Parle reste dans la boîte : rien n'est envoyé au serveur ; la phrase est rejouée une fois puis effacée de la mémoire (règles 4 et 5) |
| 17 | **La boussole au trésor** : boîte à plat, une boussole montre le nord et un trésor est caché dans une direction au hasard ; la bande LED et l'anneau passent du bleu (froid) au rouge (brûlant) quand on se tourne vers lui ; une seconde face au trésor : carillon, coffre qui s'ouvre, pièces d'or, puis nouveau trésor. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/boussole_tresor/`) : magnétomètre BMM150 avec compensation d'inclinaison, calibration en huit de 15 s gardée en flash | Board | Ni score ni compte de trésors ; calibration refaisable depuis la boîte |
| 18 | **Le souffle magique** : un gâteau à 6 bougies, l'enfant souffle en maintenant Parle et les bougies s'éteignent une à une (plus vite si on souffle fort), puis des fleurs poussent avec un carillon doux ; la bande LED vacille comme des flammes et s'éteint avec elles ; un appui rallume. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/souffle_magique/`, où l'appui se fait sur l'écran) : souffle distingué de la voix (pas de hauteur détectée par autocorrélation), blocs de 32 ms réduits à deux nombres | Board | Micro seulement pendant l'appui, rien n'est enregistré ni envoyé ; parler ou chanter n'éteint pas les bougies |
| 19 | **La batterie** : on tapote la boîte et chaque tape joue un tambour selon le côté tapé (face ou dos : grosse caisse, côtés : caisse claire ou tom, bords haut et bas : charleston), avec un flash de couleur à l'écran et sur la bande LED ; 4 pads tactiles en plus ; plus fort quand on tape fort. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/batterie/`) : sons synthétisés, grosse caisse et tom remontés dans l'aigu avec harmoniques et « clac » pour rester audibles sur le petit haut-parleur ; pads aux bords lissés avec liseré blanc et reflet, police proportionnelle | Board | Une tape = un seul son ; ni score ni rythme imposé |
| 20 | **L'aquarium** : six poissons colorés nagent et viennent tourner autour du doigt posé sur l'écran ; en penchant la boîte, la surface de l'eau penche, les algues se couchent et les bulles remontent vers le haut réel ; bulles d'un coquillage avec un « bloup » doux ; bande LED qui ondule en bleu-vert avec reflets. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/aquarium/`) : formes lissées (`drawWedgeLine`, `fillSmoothCircle`) dans un sprite, volume doux | Board | Fluide et sans scintillement ; rien à gagner ni à compter |
| 21 | **La toupie** : on fait tourner la boîte à plat sur la table ; la bande LED tourbillonne à la vitesse et dans le sens de la rotation, une spirale arc-en-ciel tourne à l'écran, et une petite mélodie originale accélère avec la vitesse puis ralentit doucement. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/toupie/`) : gyroscope (axe Z) avec correction de dérive au repos, formes lissées | Board | Le sens et la vitesse sont suivis ; rien n'est compté |
| 22 | **Les couleurs en écho** : la boîte montre une suite de couleurs, chacune avec sa note, sur 4 grandes zones de l'écran et sur la bande LED ; l'enfant la refait en touchant les zones ; réussite : petite mélodie, arc-en-ciel et une couleur de plus ; erreur : note douce et la même suite remontrée calmement, plus courte d'une couleur après deux essais ratés ; à 10 couleurs, petite fête puis nouvelle suite courte. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/couleurs_echo/`) : zones aux bords lissés, rond central « Regarde » / « À toi ! » | Board | Ni score, ni chrono, ni longueur affichée, aucune pénalité |
| 23 | **Le feu d'artifice** : on touche le ciel nocturne au-dessus d'une ville, une fusée part en sifflant et explose à l'endroit touché (pivoine, cœur, étoile ou saule doré) avec un « boum » doux ; la bande LED éclate de la même couleur puis des étincelles y retombent ; secouer lance un bouquet final de 10 fusées. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/feu_artifice/`) : étincelles lissées dans un sprite, sons synthétisés, volume modéré | Board | Fluide même pendant le bouquet final ; rien n'est compté |
| 24 | **La marchande** — ⚠️ **À retravailler** : l'enfant pose des cartes jouets (chacune a un prix), le total monte au fur et à mesure, puis il paie avec des cartes pièces et billets ; la caisse rend la monnaie en l'expliquant (barre et pièces dessinées). Version actuelle validée telle quelle par le parent le 19 décembre, en mode d'essai à 2 cartes (ballon 3 € et billet de 10 €, le reste touché à l'écran) (`cubekid/hardware-tests/marchande/`). **Reste à faire** : prix adaptés au niveau CP, CE1 ou CE2 ; version complète avec les 19 cartes (8 jouets, 11 pièces et billets) ; finitions à revoir | Board | Parcours complet sans erreur de calcul ; rien n'est compté ni noté |
| 25 | **Le nombre mystère** : un nombre à trouver et 4 ou 5 petits nombres ; l'enfant touche un nombre, une opération puis un autre nombre, chacun une seule fois. Chaque calcul s'affiche sur sa propre ligne (« 3 + 2 = 5 ») et son résultat reste touchable ; les nombres déjà utilisés restent visibles, barrés. Trois niveaux (+ −, puis ×, puis ÷), partie toujours faisable avec des entiers positifs (vérifiée par un solveur), « Annuler », indice doux en deux temps, « tout près » sans pénalité, fête quand c'est trouvé. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/nombre_mystere/`) | Board | 4 lignes de calcul tiennent à l'écran ; rien n'est compté, pas de chrono |
| 26 | **Indicateur de batterie discret** : la batterie de 500 mAh est dans le socle DIN Base, dont l'interrupteur doit être sur ON (sinon la boîte s'éteint sans USB-C). Petite icône de pile dans un coin de l'écran seulement quand la batterie est faible (moins de 20 %) ou en charge ; bref passage orange des LEDs au démarrage si elle est faible. Jamais de pourcentage affiché à l'enfant ni d'alerte sonore répétée ; le niveau exact va dans l'app parent. Test validé par le parent le 19 décembre (`cubekid/hardware-tests/etat_batterie/`) | Board + service | L'icône apparaît sous 20 % et en charge, disparaît sinon ; niveau visible dans l'app parent |
| 27 | **Le kaléidoscope musical** : le trait du doigt se reflète 12 fois autour du centre (6 rotations × 2 miroirs) en lignes lumineuses qui s'estompent ; chaque trait joue des notes de cloche sur une gamme pentatonique (aiguës au centre, graves au bord) ; pencher fait tourner les miroirs (spirales), secouer efface sur un accord doux ; laissé seul, il dessine sans bruit. Version validée par le parent le 19 décembre (`cubekid/hardware-tests/kaleidoscope/`) | Board | Fluide, sons doux sans saturation ; rien n'est compté |
| 28 | **Le piano lumineux** : 8 touches à l'écran de do à do, un nom et une couleur fixe par note ; chaque note allume sa zone de la bande LED ; deux doigts et glissando possibles. Mode « chanson lumineuse » : la note suivante brille à l'écran et sur les LEDs, l'enfant la joue à son rythme, une fausse note joue simplement sa note, arc-en-ciel à la fin. Chansons du domaine public seulement (Au clair de la lune, Ah ! vous dirai-je, maman, Frère Jacques, Ode à la joie, Jingle Bells en air seul, Berceuse de Brahms). Version validée par le parent le 19 décembre (`cubekid/hardware-tests/piano_lumineux/`) | Board | Mélodies justes, sons doux ; aucun score, aucun chrono |
| 29 | **Le dessin magique** et **Calculer** (sans IA, tout dans la boîte), deux jeux séparés à la demande du parent le 20 décembre (lire l'écriture et deviner les formes n'était pas assez fiable, et on ne comprenait pas ce qui était demandé). **Dessin magique** (« Mon dessin prend vie ») : l'enfant dessine ce qu'elle veut sur tout l'écran, puis touche une des quatre images et son propre dessin s'anime (il bat comme un cœur, nage comme un poisson, tourne ou scintille en arc-en-ciel), LEDs assorties ; rien n'est deviné, ça marche avec tous les dessins ; « Effacer » et les images n'apparaissent que quand elle lève le doigt un instant (`cubekid/hardware-tests/dessin_magique/`). **Calculer** : la boîte affiche « 3 + 4 = ? » selon le niveau (CP : + − jusqu'à 10 ; CE1 : jusqu'à 20 et tables de 2 à 5 ; CE2 : jusqu'à 100 et tables de 2 à 9), l'enfant tape sa réponse sur 10 grosses touches puis OK. Juste : la ligne devient verte, vague verte sur les LEDs, petite mélodie. Pas encore : lueur orange douce (jamais rouge, avis du conseil), la réponse s'efface et des ronds apparaissent pour recompter ; sans limite ni note ni chrono ; elle ne donne jamais le résultat (avis de la maîtresse) (`cubekid/hardware-tests/calculer/`). Les deux sont aussi dans la boîte à jeux | Board | Tout dessin s'anime ; la réponse tapée est toujours lue juste ; jamais de résultat donné, rien de compté |
| 30 | **Les cartes Contact : « Appeler papa », « Appeler maman » et « J'ai besoin de toi »** (une pour chaque parent) : c'est l'enfant qui décide, en posant la carte ; la boîte demande au service de la maison (`POST /call` avec `kind` = `appel` ou `besoin` et `who` = `papa` ou `maman`) de prévenir le parent. **Un seul message par carte** : par le bot Telegram d'abord, dans la discussion privée du parent avec le bot (`CUBEKID_TELEGRAM_TO` pour papa, `CUBEKID_TELEGRAM_TO_MAMAN` pour maman), et par SMS (option gratuite Free Mobile « Notifications par SMS », papa seulement) seulement si Telegram ne répond pas ; l'ordre inverse se choisit dans l'app parent (« Canal des alertes »). Clés seulement sur le PC, dans `cubekid/.env`. Aucun prénom dans l'alerte ; la boîte dit « J'ai prévenu papa » ou « J'ai prévenu maman, elle arrive ! » ; « appel » entre 8 h et 20 h 30, 5 minutes d'écart, 3 par heure ; « besoin » à toute heure, 2 minutes d'écart ; les règles comptent chaque parent à part ; cartes désactivables. Pas de détection des pleurs ni d'icône SOS (avis du conseil : « danger » fait peur et attire les essais, la boîte n'est pas un appareil de secours). Essai validé par le parent le 20 décembre, SMS et Telegram reçus (`cubekid/hardware-tests/appel_papa/`). Reste : accord de la maman | Board + service | Message reçu en quelques secondes ; un seul message par carte ; règles d'heures et d'écart respectées ; rien de l'enfant dans l'alerte |
| 31 | Test d'un mois à la maison | — | Observations notées (voir feuille de route du cahier des charges) avant tout ajout |

## 9. Questions ouvertes

- Fournisseur d'IA (STT, LLM, TTS) et garanties sur les données : à trancher avant l'étape 1.
- Hébergement : mini-PC à la maison ou hébergeur européen.
- Modèle exact de l'imprimante de la maison et prise en charge d'IPP Everywhere / AirPrint.
- Version du PbHub reçue (v1.1 pour piloter la bande LED) et alimentation 5 V du port A sur batterie.
- Qui écrit et valide les histoires et comptines de base.

## 10. Idées pour plus tard (après le test d'un mois)

Notées pendant les essais, à ne pas coder dans la V1.

- **Usage en voiture** (question du parent, 19 décembre) : le parent compte emmener le Raspberry Pi.
  - Le Pi et la boîte se connectent tous les deux au **partage de connexion du téléphone** : la boîte mémorise
    plusieurs réseaux Wi-Fi (maison et téléphone), le Pi aussi. L'IA cloud passe par les données mobiles du téléphone.
  - La boîte doit **retrouver le serveur sur ce réseau** : adresse fixe du Pi sur le partage de connexion si le téléphone
    le permet, sinon découverte automatique (mDNS, par exemple `cubekid.local`) plutôt qu'une adresse IP codée en dur.
  - **Alimentation** : le Pi 5 sur une prise USB-C de voiture d'au moins 3 A (le bloc officiel fait 5 A ; à 3 A le Pi
    marche mais limite le courant de ses ports USB). La CoreS3 se charge en USB-C 5 V sur n'importe quelle prise USB.
  - **L'impression ne marchera pas** (pas d'imprimante dans la voiture) : les missions qui impriment sont à mettre de côté
    ou à remplacer par une version orale courte ; les jeux hors ligne des étapes 11 à 25 marchent sans rien d'autre.
- **Pi amovible, maison et voyage** (idée du parent, 19 décembre) : un seul Raspberry Pi, qui change de place.
  - **À la maison**, le Pi reste près de la box internet, branché au secteur.
  - **En voyage**, il se loge dans un emplacement prévu dans la coque 3D, ou s'accroche à la boîte avec une fixation spéciale
    (glissière ou clip), alimenté par une prise USB de voiture d'au moins 3 A. Il peut alors créer son propre Wi-Fi pour la boîte
    et passer par le partage de connexion du téléphone pour l'IA cloud.
  - **Peu de chaleur et silence** : pas de boîtier aluminium (trop cher, écarté par le parent). Petits dissipateurs à coller
    sur les puces (quelques euros) et aérations dans la coque PETG. Le ventilateur officiel du Pi 5 reste une option :
    il ne tourne que quand il fait chaud. Garder la partie chaude loin des mains de l'enfant.
  - **La boîte retrouve le Pi toute seule** dans les deux cas : réseaux Wi-Fi mémorisés et découverte automatique
    (mDNS, par exemple `cubekid.local`), jamais d'adresse IP codée en dur.
  - **Taille et énergie** : environ 9 × 6 cm pour le Pi 5 nu, plus le boîtier ; il consomme trop pour la batterie
    de 500 mAh de la CoreS3, donc il reste toujours branché.
- **Cartes « Appeler papa » et « J'ai besoin de toi »** (cahier des charges, « Plus tard » ; reprises le 20 décembre à la demande
  du parent). Premier essai par ntfy arrêté le 19 décembre (l'iPhone ne sonnait pas, mise en place trop compliquée). Nouvelle
  voie, plus simple pour le parent : l'option gratuite Free Mobile « Notifications par SMS » (SMS vers son propre numéro, rien
  à installer sur le téléphone). La boîte appelle `POST /call` du service ; la clé reste sur le PC (`cubekid/.env`).
  **Pas de détection des pleurs** (avis du conseil) : rien n'est déduit en écoutant l'enfant (règle 3, et le règlement européen
  sur l'IA encadre la reconnaissance des émotions) ; une fausse alerte fait peur, une alerte manquée donne une fausse sécurité.
  C'est l'enfant qui décide, avec la carte. Règles : seuls les contacts du parent ; la boîte dit « J'ai prévenu papa » ; aucun
  prénom dans le SMS ; « appel » entre 8 h et 20 h 30, 5 minutes d'écart, 3 par heure ; « besoin » à toute heure, 2 minutes
  d'écart ; cartes désactivables. À valider par la maman. Devenu l'étape 30 (essai validé le 20 décembre).
- **Déplacer la boîte sans la recharger** (20 décembre, demande du parent) : fait dans les croquis le jour même,
  voir 4.7. Reste à le reprendre dans le firmware CubeKid.
- **Messages avec la famille** (essai du 20 décembre, hors V1, à revoir après le test d'un mois) : par le même bot
  Telegram, sans clavier ni dictée. Croquis `cubekid/hardware-tests/messages_famille/`, service `family.py`.
  - **L'enfant envoie** un des six messages tout faits en image (« Je t'aime ❤️ », « J'ai fini ! », « Tu rentres quand ? »,
    « Je veux un câlin. », « J'ai faim. », « Bonne nuit ! »), après une confirmation « Envoyer ? » qui disparaît seule
    en 8 s. Le message part dans la discussion privée du parent avec le bot (`CUBEKID_TELEGRAM_TO`), ou dans le groupe
    familial s'il n'y en a pas, signé du prénom saisi dans l'app parent : « Emma (via la boîte) : J'ai fini ! »
    (« CubeKid : » sans prénom). 20 s d'écart et 12 messages par heure au plus.
  - **La famille répond** dans cette discussion ou dans le groupe familial (`CUBEKID_TELEGRAM_CHAT`) ; maman peut aussi
    répondre depuis sa propre discussion. Une réponse écrite (200 caractères au plus) s'affiche avec le prénom de
    l'expéditeur et est lue une fois à voix haute (voix Mistral, avec la clé du xiaozhi-server) ; un message vocal
    d'une minute au plus est joué avec la vraie voix (converti en WAV par ffmpeg sur le PC). « Réécouter » si elle veut.
  - **Garde-fous** (avis du conseil) : toute autre discussion est ignorée ; pas de « lu », de compteur ni de relance ;
    pas de carillon aux heures calmes ; 5 réponses en attente au plus, gardées en mémoire seulement, effacées une fois
    lues ou au bout d'un jour. Pas de clavier (trop petit à 6–9 ans), pas de dictée (le micro est réservé à « Parle »
    et la voix sortirait de la maison).
  - **Guide pour la famille** : diapos « Écrire à la boîte à jeux avec Telegram »
    (<https://claude.ai/artifact/21yZXBDwuoRvZjbGXgZZJQ>).
- **Haut-parleur plus puissant** : le haut-parleur de la CoreS3 est faible et peu agréable pour les
  histoires, même avec le volume réglé dans l'app parent. Piste : un petit haut-parleur externe
  avec ampli (module Grove ou I2S) logé dans la coque.
- **Projecteur d'étoiles au plafond** : piste peu coûteuse, un couvercle perforé au-dessus de la bande LED
  en mode « veilleuse », imprimé avec la coque.
- **Autres usages de la caméra** : seul le caméléon (étape 11, image traitée dans la boîte) est prévu ; tout usage qui
  enverrait des images au fournisseur cloud reste exclu.
- **Autres voix** : Manon, Léa et Camille sont refusées par le modèle TTS actuel de Mistral.
- **Volume appliqué tout de suite** : aujourd'hui il change au prochain appui sur un bouton.
- **Serveur toujours allumé** : déménager le serveur du PC vers un Raspberry Pi 5 (8 Go, SSD, câble, adresse fixe).
  Les images Docker existent en arm64. Un hébergement en ligne est écarté : l'imprimante est sur le réseau de la maison
  et la règle 5 veut que la boîte ne parle qu'au serveur de la maison.
- **Mode 100 % maison** : se passer de Mistral avec une carte d'IA sur le Pi (AI HAT+ 2, Hailo-10H, 240 € en décembre 2026)
  ou des modèles locaux sur le processeur. À évaluer : qualité du français, intégration à xiaozhi-server, place du SSD.
- **Boîte hors de la maison** : le Pi crée son propre Wi-Fi et voyage avec la boîte (sans impression loin de l'imprimante),
  ou le serveur de la maison est ouvert sur Internet avec chiffrement et mot de passe.
- **Volume réglable par l'enfant** : une molette ou deux boutons + et −, toujours sous le plafond du parent.
  En V1, elle peut déjà le demander au bouton Parle (« baisse le son »), sans dépasser ce plafond.
- **Mode adulte** (demandé par le parent) : une carte NFC « adulte » + un code à 4 chiffres tapé sur l'écran
  débloque des fonctions hors règles enfant, d'abord le **mode fête** (LEDs qui dansent sur les claps et la musique,
  micro ouvert, rien n'est envoyé ni gardé). Garde-fous : signe visible tant que le mode est actif (LED ou écran),
  retour automatique en mode enfant après 30 minutes et à chaque redémarrage, code choisi et changé dans l'app parent
  (stocké haché), la carte seule ne suffit pas. Le cahier des charges sera complété par le parent avant de le coder.
