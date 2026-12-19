# Serveur de la maison (étape 1 du plan)

Le serveur [xinnan-tech/xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server) tourne dans Docker
sur un PC de la maison. La boîte ne parle qu'à lui, jamais au serveur public XiaoZhi (`api.tenclass.net`).
Fournisseur d'IA retenu le 17 décembre 2026 : **Mistral** (Voxtral pour la voix, Mistral Small pour le texte).

| Fichier | Rôle |
|---|---|
| `../docker-compose.yml` | Lance le serveur (ports 8100 WebSocket, car le 8000 est pris par hp-printer-app, et 8003 OTA) |
| `data/.config.example.yaml` | Réglages CubeKid, à copier en `data/.config.yaml` (ignoré par git : il contient la clé) |
| `cubekid-prompt.txt` | Consigne système stricte (3 phrases, pas de note, pas d'infos personnelles…) |
| `providers/mistral_tts.py` | Petit greffon : la voix Voxtral de Mistral (réponse JSON en base64) |

## Mise en route

1. **Compte Mistral** : offre payante à l'usage, puis dans <https://admin.mistral.ai> → *Privacy*,
   désactiver « Anonymous improvement data ». Créer une clé API.
2. **Docker** : `docker --version`. S'il manque : `sudo apt install docker.io docker-compose-v2`,
   puis `sudo usermod -aG docker $USER` et se reconnecter.
3. **Réglages** :
   ```sh
   cd cubekid/xiaozhi-server/data
   cp .config.example.yaml .config.yaml
   hostname -I            # l'adresse du PC, à mettre à la place de <IP_DU_PC>
   ```
   Ouvrir `.config.yaml`, remplacer `<IP_DU_PC>`, les trois `<CLE_API_MISTRAL>` et `<VOIX_FRANCAISE>`.
   Pour voir les voix disponibles (choisir un identifiant français) :
   ```sh
   curl -s https://api.mistral.ai/v1/audio/voices -H "Authorization: Bearer $(grep -m1 'api_key:' .config.yaml | awk '{print $2}')"
   ```
4. **Lancer** depuis `cubekid/` : `docker compose up -d`, puis `docker compose logs -f`.

Après un `git pull`, relancer avec `docker compose up -d --build --force-recreate`. Un simple `restart` ne suffit pas :
`cubekid-prompt.txt` et `providers/mistral_tts.py` sont montés fichier par fichier, et Docker garde l'ancienne
version d'un fichier monté seul quand git le remplace.
   Le journal affiche l'adresse OTA, du type `http://<IP_DU_PC>:8003/xiaozhi/ota/`. Elle doit répondre dans un navigateur.
5. **Brancher la boîte** : se connecter au Wi-Fi « Xiaozhi-XXXX » de la boîte, ouvrir `http://192.168.4.1`,
   choisir le Wi-Fi de la maison et, dans les **options avancées**, mettre l'adresse OTA du point 4.

## Critère de fin de l'étape 1

- Une conversation en français marche avec la board d'origine.
- Aucune connexion vers `tenclass.net` : dans `idf.py monitor`, l'URL OTA affichée est celle du PC.

## Points à vérifier au premier lancement

- Les identifiants de modèles Mistral (`voxtral-mini-latest`, `mistral-small-latest`, `voxtral-mini-tts-latest`) :
  en cas d'erreur 400 « model not found », prendre le nom exact affiché dans la console Mistral.
- Que l'API de transcription de Mistral accepte bien l'envoi au format OpenAI fait par le serveur.
- Que le serveur ne contacte aucun service tiers en plus de Mistral (météo, géolocalisation par IP) :
  regarder `docker compose logs` au démarrage et pendant une conversation.
