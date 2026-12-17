# cubekid-service

Service de la maison : profil de l'enfant, catalogue des cartes, moteur de missions de maths (étape 6 du plan).
L'impression (étape 7) et l'app parent (étape 8) viendront ensuite.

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
| Histoire, Créer | « arrive bientôt » (hors étape 6) | | |

Une carte posée sert au prochain appui sur un bouton, dans les 2 minutes ; elle n'est gardée qu'en mémoire.
Les tests vérifient les règles produit sur toutes les réponses : 3 phrases au plus, pas de question,
aucun mot de score, de note, de chrono ou de record, ni sur la phrase ni sur la fiche.
