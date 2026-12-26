# M5Stack CubeKid

Board du projet CubeKid (voir `docs/cubekid-plan.md`) : une M5Stack CoreS3 **K128** sans caméra.
Même brochage que `m5stack/core-s3`, qui reste intacte. Le codec audio est partagé avec elle
(`../core-s3/cores3_audio_codec.cc`), comme pour `m5stack/stackchan`.

## Compiler et flasher

```sh
source ~/.espressif/tools/activate_idf_v6.1.1.sh
python3 scripts/build.py m5stack/cubekid --name m5stack-cubekid --language fr-FR
python3 $IDF_PATH/tools/idf.py -p /dev/ttyACM0 flash monitor
```

## Ce qui change par rapport à la CoreS3 d'origine

| | CoreS3 d'origine | CubeKid |
|---|---|---|
| Caméra | GC0308 | non initialisée |
| Mot d'éveil | selon la langue | désactivé (`CONFIG_WAKE_WORD_DISABLED`) |
| Écran tactile | un appui démarre ou arrête la conversation (écoute continue) | en attendant les boutons, par tiers : gauche = Histoire, milieu = **appuyer pour parler** (micro ouvert tant que le doigt est posé), droite = Jeu |
| Affichage | texte des échanges, émotions variées | prénom (outil `self.cubekid.show_name`) et 6 émotions ; seuls les messages système restent affichés |
| Serveur | `api.tenclass.net` par défaut | adresse factice par défaut ; une URL OTA enregistrée qui contient `tenclass.net` est effacée au démarrage |
| Volume | 0 à 100 | plafonné à la valeur NVS `cubekid`/`max_vol` (70 par défaut), y compris pour l'outil `self.audio_speaker.set_volume` ; l'app parent la change par l'outil caché `self.cubekid.set_volume` |

L'adresse du serveur de la maison se règle dans la page de configuration Wi-Fi
(toucher l'écran pendant le démarrage, puis options avancées) :
`http://<IP_DU_PC>:8003/xiaozhi/ota/`. Elle est gardée en NVS d'un flash à l'autre.

## À venir

Boutons arcade et bande LED par le PbHub sur le port A (étape 3), lecteur RFID2 (étape 4).
