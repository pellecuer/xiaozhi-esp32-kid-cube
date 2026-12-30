# Coque imprimée de CubeKid : le « pupitre »

Boîtier de 173 × 168 × 122 mm (sans les boutons), en « forme galet » : coins de 24 mm,
bord avant de 12 mm, haut de la pente de 22 mm, arêtes du dessus de 10 mm. Toutes les pièces tiennent sur un plateau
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
| `img/galet_avant_apres.png` | Avant/après de la forme galet |
| `tools/fetch_ref.sh` | Télécharge les STL officiels M5Stack dans `ref/` (non versionnés) |
| `tools/relever_ouvertures.py` | Relève les ouvertures des faces du module par lancer de rayons |
| `tools/verifier_collisions.py` | Vérifie qu'aucune pièce ne touche le module (basculé sur la pente), les unités ou les boutons, et que le module entre par le bas du capot |
| `archives/` | Version « boîte » (160 × 120 mm), abandonnée pour le pupitre |

## Pièces

PETG **mat** pour toutes les pièces visibles : les couches se voient moins et le rendu est plus fini, à l'écran comme à la main.
Le liseré reste en PETG naturel (translucide), les pièces souples en TPU.

| STL | Matière | Remarque |
|---|---|---|
| `test_coupon.stl` | PETG | **À imprimer d'abord** (30 min) : trou de bouton 30 mm dans 3 mm, tunnel USB-C, et une plaquette de 3,8 mm (capot + fond de la façade) pour vérifier que le RFID2 lit une carte à travers |
| `essai_tiroir_cadre.stl` + `essai_tiroir_tiroir.stl` | PETG | **Avant le tiroir entier** (environ 1 h 30, 28 g) : le milieu du socle-tiroir et la case du milieu du tiroir, en vrai. Poser un livre à plat sur le cadre (il remplace le fond du socle) et vérifier : ça coulisse sans forcer, ça ne s'ouvre pas en tirant à plat ni en penchant, ça s'ouvre en soulevant |
| `capot_essai.stl` | PETG | **À imprimer ensuite** (3 à 4 h, environ 80 g) : la pente du capot seule, avec les nervures du module, la bride, le conduit du haut-parleur et les équerres du RFID2. Face extérieure sur le plateau, sans ergots ni rebord du lutrin. On y monte la vraie CoreS3 et on y pose la façade avant d'imprimer le vrai capot |
| `socle.stl` | PETG Basic blanc | Bac du bas, fond sur le plateau. Stries verticales de 0,9 mm tout autour sauf devant la frise, galet lisse autour de chaque prise. Dos strié en continu, sans trappe : pour un capteur externe plus tard, percer un trou de 8 mm au milieu du dos, à 24 mm du bas (zone laissée libre à l'intérieur), boîte ouverte et vidée. Une prise creusée de chaque côté, sous le liseré, pour porter la boîte à deux mains (plafond à plus de 45°, sans support). Dessous : 4 logements de 13 mm pour des patins adhésifs (avec le socle-tiroir, les mettre sous lui). Le dos est fermé : le Raspberry Pi vit à part (chaleur, bruit du ventilateur) |
| `capot.stl` | PETG Basic blanc | Dos sur le plateau (168 mm de haut). Au dos : aérations en nid d'abeille (trous de 2,5 mm), à gauche du creux de la poignée, et un cadre gravé de 60 × 28 mm pour les autocollants ou le prénom. Nervures en croix sous la tablette, symboles des boutons en relief (au toucher) : la fonction (livre, dé, crayon, micro) et, dessous, la forme des réponses de QCM (rond, triangle, carré, étoile). Sous la pente, le lecteur RFID2 se clipse entre 4 équerres et 2 languettes souples (sans adhésif ; on l'enlève en écartant une languette). Sur le dessus, le « nid » : son bord avant fait un petit surplomb de 2 à 3 mm, sans support ; derrière lui le capot est plein. Le dessous de la pente est un surplomb de 50° : à vérifier, sinon supports en arbre sous la pente |
| `facade.stl` | PETG Basic blanc | Façade de la pente, posée sur 5 ergots du capot. Elle porte le creux de la carte et le cadre de l'écran. En option, un cadre lavande : changer de filament à 2 mm. Elle est obligatoire, car le creux de la carte n'est plus dans le capot. Il y a 3,8 mm de plastique entre la carte et le lecteur RFID2 : à vérifier sur la vraie boîte |
| `diffuser.stl` | PETG Basic blanc (ou naturel translucide) | Liseré lumineux entre socle et capot. En PETG blanc, la lumière passe moins : imprimer d'abord 3 plaquettes de 1, 1,5 et 2 mm devant la bande LED pour choisir l'épaisseur |
| `bumper.stl` | TPU 95A bleu | Pare-chocs et pieds, laisse passer les 4 vis |
| `bumper_tiroir.stl` | TPU 95A bleu | Le même, à mettre sous le socle-tiroir : rebord avant arasé pour laisser sortir le tiroir |
| `sleeve.stl` | TPU 85A ou 95A | Ancienne option (le socle strié et le pare-chocs l'ont remplacée le 29 décembre) : coque souple du socle, sans le socle-tiroir, tenue par sa lèvre sous le fond |
| `nid_doublure.stl` | TPU 95A bleu, option | Doublure souple du « nid », le creux du dessus (125 × 22 × 11 mm) où l'on pose des petits personnages ou les cartes du moment. Imprimée à plat, elle s'enfonce à force |
| `socle_tiroir.stl` | PETG Basic blanc | Option : 2 crochets fixes à l'avant des flancs s'engagent sous un rebord du socle quand on glisse l'étage de 3,5 mm vers l'arrière, puis 2 vis M3 × 8 par-dessous, derrière le tiroir, le bloquent (têtes noyées, inserts dans le fond du socle). Le retirer d'abord pour ouvrir la boîte. Ouvert en haut : le fond du socle sert de plafond, donc aucun pont à imprimer. Patins de glissement, butée du verrou « soulève et tire », second cran qui tient le tiroir ouvert à 70 mm. Passants de sangle 25 mm à l'arrière des flancs. Mettre les patins adhésifs sous lui, pas sous le socle |
| `tiroir.stl` | PETG Basic bleu | 3 compartiments d'une douzaine de cartes, fond de 2,8 mm (1,2 mm au-dessus de la rainure du verrou), jeu de 0,5 mm par côté. Verrou (1,4 mm d'accroche) : soulever la façade d'environ 2 mm (les doigts dans l'encoche) puis tirer ; en refermant, il s'enclenche tout seul. Cran souple en plus, pour quand la boîte est retournée |
| `clamp.stl` | PETG | Bride vissée derrière la DinBase ; son talon retient le bas du module |
| `plunger.stl` + `pwr_clip.stl` | PETG | Gros bouton marche (Ø 12) sur le flanc gauche ; la fourchette le rend imperdable |
| `plaque_*.stl` | PETG Basic blanc, motif bleu | Frise de thème sous le liseré : `sobre`, `licorne`, `etoiles`, `feuilles`, `vierge`. Changer de couleur à 1,4 mm |

Visserie : 4 vis M3 × 50 par-dessous (socle → capot), 4 inserts M3 dans le capot,
2 inserts + 2 vis M3 × 8 pour la bride, et 2 inserts (dans le fond du socle) + 2 vis M3 × 8 pour le socle-tiroir. Le Raspberry Pi vit à part.

Les 30 cartes se rangent dans le tiroir du socle-tiroir (option), ou à part dans des mini trousses,
une par famille (animaux, nombres, opérations, saisons).

Zone de pose sur la pente : la carte se pose dans un creux de 1,2 mm, sur un rebord, avec une encoche en haut
pour la reprendre. Au centre, un creux rond de 41 mm reçoit un jeton de 40 mm, 0,8 mm plus près de l'antenne.
Les jetons ne font pas partie de la V1 : le creux est prêt pour plus tard. Pas de jeton de moins de 40 mm,
qu'un petit frère ou une petite sœur pourrait avaler (petite pièce au sens de la norme EN 71).

## À acheter en plus

| Article | Usage |
|---|---|
| Patins adhésifs ronds de 13 mm, 3 mm d'épaisseur | Sous le socle (et sous le socle-tiroir) |
| 3 élastiques plats de 6 mm (élastique de couture) | Un par compartiment du tiroir, noué derrière le fond, nœud avant dans la poche de la façade |
| Sangle à scratch de 25 mm | Dans les passants du socle-tiroir, pour serrer la boîte sur une tablette de voiture |
| [Jetons en plastique de 40 mm](https://www.amazon.fr/dp/B0759LCVT9) | Jetons pour le creux rond (après la V1). Diamètre et épaisseur à vérifier à réception |
| Autocollants NFC NTAG215 ronds de 25 à 30 mm | Un collé sous chaque jeton, pour que le lecteur RFID2 le reconnaisse |
| [Câble USB-C aimanté à embout plat (Kuulaa)](https://www.amazon.fr/dp/B08JLHVMRS) | Charge : l'embout reste dans le M5Stack au fond du tunnel (14 × 8 mm), la tête droite y entre et se détache si on tire. Probablement charge seule : garder un câble USB-C classique pour les mises à jour du firmware. Pas d'embout rond : sa collerette dépasse devant le module |

## Régénérer

```sh
./build.sh                                  # tous les STL
openscad -D 'part="assembly"' cubekid_coque.scad   # aperçu
./tools/fetch_ref.sh && python3 tools/verifier_collisions.py
```
