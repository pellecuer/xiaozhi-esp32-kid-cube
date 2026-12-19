# Coque imprimée de CubeKid : le « pupitre »

Boîtier de 173 × 156 × 122 mm (sans les boutons). Toutes les pièces tiennent sur un plateau
de 180 mm (Bambu A1 mini). Devant, une tablette porte les 4 boutons arcade en carré 2 × 2.
Derrière, un plan incliné à 50° porte l'écran de la CoreS3 et le lutrin à carte, avec le
lecteur RFID2 caché derrière. Une poignée est creusée en haut du dos.

Le document de conception complet (disposition, câbles, avis du conseil, essais) est dans
le Claude Doc du projet ; une vue 3D à faire tourner est publiée à part. Ce dossier contient
les sources. L'ancienne version « boîte » est gardée dans `archives/`.

| Fichier | Rôle |
|---|---|
| `cubekid_coque.scad` | Modèle paramétrable (OpenSCAD 2021.01 ou plus récent). Tous les réglages sont en tête de fichier. |
| `m5stack_cotes.scad` | Cotes de la CoreS3 + DinBase relevées sur les modèles 3D officiels M5Stack |
| `stl/` | Pièces prêtes à trancher, déjà orientées pour l'impression |
| `img/pupitre.png` | Rendus de l'assemblage |
| `tools/fetch_ref.sh` | Télécharge les STL officiels M5Stack dans `ref/` (non versionnés) |
| `tools/relever_ouvertures.py` | Relève les ouvertures des faces du module par lancer de rayons |
| `tools/verifier_collisions.py` | Vérifie qu'aucune pièce ne touche le module (basculé sur la pente), les unités, les boutons ou le Pi, et que le module entre par le bas du capot |
| `archives/` | Version « boîte » (160 × 120 mm), abandonnée pour le pupitre |

## Pièces

| STL | Matière | Remarque |
|---|---|---|
| `test_coupon.stl` | PETG | **À imprimer d'abord** (30 min) : trou de bouton 30 mm dans 3 mm, 1,8 mm devant le RFID2, tunnel USB-C, et un bout de rainure de sacoche avec un bout de glissière pour régler le jeu et le cran |
| `socle.stl` | PETG | Bac du bas, fond sur le plateau. Dessous : 4 logements de 13 mm pour des patins adhésifs (3 mm d'épaisseur ou plus pour dépasser du pare-chocs). Supports « sur le plateau seulement » pour l'ouverture du tiroir (95 mm) |
| `capot.stl` | PETG | Dos sur le plateau (156 mm de haut). Nervures en croix sous la tablette, symboles des boutons en relief (au toucher). Le dessous de la pente est un surplomb de 50° : à vérifier, sinon supports en arbre sous la pente |
| `diffuser.stl` | PETG naturel (translucide) | Liseré lumineux entre socle et capot |
| `bumper.stl` | TPU 95A | Pare-chocs et pieds, laisse passer les 4 vis |
| `sleeve.stl` | TPU 85A ou 95A | Coque souple du socle (comme une coque de téléphone), remplace le pare-chocs |
| `clamp.stl` | PETG | Bride vissée derrière la DinBase ; son talon retient le bas du module |
| `plunger.stl` + `pwr_clip.stl` | PETG | Gros bouton marche (Ø 12) sur le flanc gauche ; la fourchette le rend imperdable |
| `plaque_*.stl` | PETG, 2 couleurs | Frise de thème sous le liseré : `sobre`, `licorne`, `etoiles`, `feuilles`, `vierge`. Changer de couleur à 1,4 mm |
| `pi_tray.stl` / `pi_blank.stl` | PETG | Tiroir Raspberry Pi 4/5 ou cache plein |
| `sacoche_g_*.stl` / `sacoche_d_*.stl` | PETG, 2 couleurs | Sacoches à cartes des flancs gauche et droit, 15 cartes chacune, enfilées par le haut et amovibles. Même thèmes que la frise (`vierge` = sans motif). Changer de couleur au niveau du motif. Avec les sacoches, la boîte fait environ 22 cm de large |
| `rail.stl` | PETG | Les 4 glissières des sacoches. Chacune passe de l'intérieur par une fente du flanc du socle, avant de poser le capot ; sa semelle la retient (une goutte de colle si elle a du jeu). Un cran les retient en bas de course. Elles sont séparées parce que des glissières moulées porteraient le socle à 183 mm, trop pour un plateau de 180 |

Visserie : 4 vis M3 × 50 par-dessous (socle → capot), 4 inserts M3 dans le capot,
2 inserts + 2 vis M3 × 8 pour la bride, 2 inserts + 2 vis pour le tiroir du Pi.

## Régénérer

```sh
./build.sh                                  # tous les STL
openscad -D 'part="assembly"' cubekid_coque.scad   # aperçu
./tools/fetch_ref.sh && python3 tools/verifier_collisions.py
```
