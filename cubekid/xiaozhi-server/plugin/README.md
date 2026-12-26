# Greffon CubeKid pour xiaozhi-esp32-server

Reçoit les événements de la boîte `{"type":"cubekid","event":"button","button":"jeu"}` ou
`{"type":"cubekid","event":"card","uid":"04A1…"}`, les transmet à cubekid-service (`POST /events`),
puis fait dire à la boîte la phrase courte reçue, sans passer par le LLM et sans ouvrir le micro.
Si le service ne répond pas, la boîte dit une phrase d'excuse.
Quand la réponse porte une berceuse (`"music"`), le greffon la télécharge depuis cubekid-service
(`GET /music/<id>`, gardée dans `/tmp/cubekid-music`) et la fait jouer juste après la phrase.

Aucun fichier amont n'est modifié : `start.py` enregistre le gestionnaire puis lance `app.py`
(voir `command` dans `cubekid/docker-compose.yml`). Les points amont utilisés sont listés en tête de
`cubekid_plugin.py` : à revérifier après chaque mise à jour de l'image.

Tests : `python3 -m pytest cubekid/xiaozhi-server/plugin/tests` (pytest et httpx).
