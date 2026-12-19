# Coque imprimée de CubeKid

Boîtier de 160 × 120 × 86 mm (sans les boutons) imprimable sur une Bambu A1 mini (plateau de 18 cm).
Le document de conception complet (disposition, câbles, essais) est dans le Claude Doc du projet ;
ce dossier contient les sources.

| Fichier | Rôle |
|---|---|
| `cubekid_coque.scad` | Modèle paramétrable (OpenSCAD 2021.01 ou plus récent). Tous les réglages sont en tête de fichier. |
| `m5stack_cotes.scad` | Cotes de la CoreS3 + DinBase relevées sur les modèles 3D officiels M5Stack |
| `stl/` | Pièces prêtes à trancher, déjà orientées pour l'impression |
| `img/` | Rendus de l'assemblage |
| `tools/fetch_ref.sh` | Télécharge les STL officiels M5Stack dans `ref/` (non versionnés) |
| `tools/relever_ouvertures.py` | Relève les ouvertures des faces du module par lancer de rayons |
| `tools/verifier_collisions.py` | Vérifie qu'aucune pièce ne touche le module, les unités ou les boutons, et que le module se met en place |

## Pièces

| STL | Matière | Remarque |
|---|---|---|
| `test_coupon.stl` | PETG | **À imprimer d'abord** (20 min) : trou de bouton 30 mm, 1,4 mm au-dessus du RFID2, tunnel USB-C |
| `base.stl` | PETG | Fond vers le bas. Supports « sur le plateau seulement » pour l'ouverture arrière de 95 mm |
| `lid.stl` | PETG | Face du dessus vers le haut |
| `diffuser.stl` | PETG naturel (translucide) | Liseré lumineux, 2 parois en mode « vase » possible |
| `bumper.stl` | TPU 95A | Pare-chocs et pieds, à enfiler sous la base |
| `sleeve.stl` | TPU 85A ou 95A | Coque souple intégrale, comme une coque de téléphone : remplace le pare-chocs. Deux passants au dos pour la poignée |
| `clamp.stl` | PETG | Bride qui plaque le module contre la façade |
| `plunger.stl` | PETG | Gros bouton marche (Ø 12) qui pousse le bouton d'alimentation, glissé par l'extérieur |
| `pwr_clip.stl` | PETG ou TPU 95A | Fourchette clipsée sur la tige du bouton marche, à l'intérieur : le chapeau devient imperdable |
| `poignee.stl` | TPU 95A | Sangle de 218 mm (en diagonale sur un plateau de 220) : passe dans les passants au dos de la coque souple, bloquée par ses picots |
| `pochette.stl` / `pochette_capuchon.stl` | TPU 85A ou 95A | Pochette pour les 30 cartes, avec capuchon ; son passant se glisse sur la poignée |
| `cale.stl` | PETG | Cale d'inclinaison de 12° (avant relevé) pour mieux voir l'écran ; prévue pour la coque souple |
| `plaque_*.stl` | PETG, 2 couleurs | Plaque de façade interchangeable : `sobre`, `licorne`, `etoiles`, `feuilles`, `vierge`. Changer de couleur à 1,4 mm pour le relief |
| `pi_tray.stl` / `pi_blank.stl` | PETG | Tiroir Raspberry Pi 4/5 ou cache plein |

## Régénérer

```sh
./build.sh                                  # tous les STL
openscad -D 'part="assembly"' cubekid_coque.scad   # aperçu
./tools/fetch_ref.sh && python3 tools/verifier_collisions.py
```
