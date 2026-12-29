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
| `capot_essai.stl` | PETG | **À imprimer ensuite** (3 à 4 h, environ 80 g) : la pente du capot seule, avec les nervures du module, la bride, le conduit du haut-parleur et les équerres du RFID2. Face extérieure sur le plateau, sans ergots ni rebord du lutrin. On y monte la vraie CoreS3 et on y pose la façade avant d'imprimer le vrai capot |
| `socle.stl` | PETG mat | Bac du bas, fond sur le plateau, lisse (le décor est sur la coque souple). Au dos, une trappe de 30 × 16 mm fermée par un cache vissé, pour ajouter plus tard un capteur Grove. Une prise creusée de chaque côté, sous le liseré, pour porter la boîte à deux mains (plafond à plus de 45°, sans support). Dessous : 4 logements de 13 mm pour des patins adhésifs (3 mm d'épaisseur ou plus pour dépasser du pare-chocs). Le dos est fermé : le Raspberry Pi vit à part (chaleur, bruit du ventilateur) |
| `capot.stl` | PETG mat | Dos sur le plateau (168 mm de haut). Au dos : aérations en nid d'abeille (trous de 2,5 mm), à gauche du creux de la poignée, et un cadre gravé de 60 × 28 mm pour les autocollants ou le prénom. Nervures en croix sous la tablette, symboles des boutons en relief (au toucher) : la fonction (livre, dé, crayon, micro) et, dessous, la forme des réponses de QCM (rond, triangle, carré, étoile). Sous la pente, le lecteur RFID2 se clipse entre 4 équerres et 2 languettes souples (sans adhésif ; on l'enlève en écartant une languette). Sur le dessus, le « nid » : son bord avant fait un petit surplomb de 2 à 3 mm, sans support ; derrière lui le capot est plein. Le dessous de la pente est un surplomb de 50° : à vérifier, sinon supports en arbre sous la pente |
| `facade.stl` | PETG mat, 2 couleurs | Façade de la pente dans la couleur du thème, posée sur 5 ergots du capot. Elle porte le creux de la carte et un cadre sombre autour de l'écran : changer de filament à 2 mm. Elle est obligatoire, car le creux de la carte n'est plus dans le capot. Il y a 3,8 mm de plastique entre la carte et le lecteur RFID2 : à vérifier sur la vraie boîte |
| `diffuser.stl` | PETG naturel (translucide), ou blanc | Liseré lumineux entre socle et capot. En PETG blanc, la lumière passe moins : imprimer d'abord 3 plaquettes de 1, 1,5 et 2 mm devant la bande LED pour choisir l'épaisseur |
| `bumper.stl` | TPU 95A | Pare-chocs et pieds, laisse passer les 4 vis |
| `sleeve.stl` | TPU 85A ou 95A | Coque souple du socle (comme une coque de téléphone), remplace le pare-chocs. Fenêtre fermée autour de la frise (bandes continues dessous et dessus). Tenue : lèvre sous le fond, et bourrelet intérieur en haut qui s'enclenche dans une rainure du socle, juste sous le liseré. Paroi de 3 mm, stries verticales de 0,9 mm tout autour sauf devant, galet lisse autour de chaque prise latérale, fenêtre devant le cache de la trappe (les vis restent accessibles). 179 × 174 mm : tient sur le plateau de 180. Avec le socle-tiroir, prendre `housse_tiroir.stl` |
| `essai_socle_bord.stl` + `essai_housse_bord.stl` | PETG mat + TPU | **À imprimer avant la housse** (environ 1 h en tout) : le coin arrière gauche du haut du socle et de la housse, avec la rainure et le bourrelet. On vérifie que la housse s'enclenche avec un clic net et qu'elle ne se décroche pas en tirant fort |
| `housse_socle.stl` | TPU 85A ou 95A | **Conseillée avec le socle-tiroir** : housse du socle seul, sans lèvre, tenue par deux bourrelets intérieurs (haut et bas) dans deux rainures du socle. Fenêtres sur les 2 pinces : on appuie dessus et on soulève la boîte, housse comprise, pour retirer le socle-tiroir. Le pare-chocs `bumper.stl` se met sous le socle-tiroir (protection et antidérapant). 179 × 174 × 40 mm |
| `housse_tiroir.stl` | TPU 85A ou 95A | Variante : coque souple longue, la plus solide, mais il faut l'enlever pour retirer le socle-tiroir ; pour la boîte posée sur le socle-tiroir : elle descend jusque sous le socle-tiroir (lèvre de 7 mm), avec les mêmes stries et galets. Ouverte devant le tiroir et sa prise, fenêtres sur les 2 pinces (on déclipse sans l'enlever), sur les entrées des sangles et sur la trappe. 179 × 174 × 60 mm |
| `trappe.stl` + `trappe_grove.stl` | PETG mat | Caches de la trappe du dos (56 × 22 × 2 mm), à plat, face extérieure sur le plateau. Le plein pour l'usage normal ; l'autre a un passage pour un câble Grove. 2 vis M3 × 8 à tête fraisée dans les bossages du socle |
| `nid_doublure.stl` | TPU (couleur du thème), option | Doublure souple du « nid », le creux du dessus (125 × 22 × 11 mm) où l'on pose des petits personnages ou les cartes du moment. Imprimée à plat, elle s'enfonce à force |
| `socle_tiroir.stl` | PETG mat | Option : se clipse sous la boîte (2 pinces dans les rainures du socle). Passants de sangle à scratch 25 mm à l'arrière des flancs, pour la tablette de voiture. Le pare-chocs se met dessous ; pas de coque souple avec lui |
| `tiroir.stl` | PETG mat (couleur du thème) | Encoche de prise au milieu de la façade, au-dessus du pare-chocs. 3 compartiments d'une douzaine de cartes à plat, trou sous chaque pile, cran souple de fermeture |
| `clamp.stl` | PETG | Bride vissée derrière la DinBase ; son talon retient le bas du module |
| `plunger.stl` + `pwr_clip.stl` | PETG | Gros bouton marche (Ø 12) sur le flanc gauche ; la fourchette le rend imperdable |
| `plaque_*.stl` | PETG mat, 2 couleurs | Frise de thème sous le liseré : `sobre`, `licorne`, `etoiles`, `feuilles`, `vierge`. Changer de couleur à 1,4 mm |

Visserie : 4 vis M3 × 50 par-dessous (socle → capot), 4 inserts M3 dans le capot,
2 inserts + 2 vis M3 × 8 pour la bride. Le Raspberry Pi vit à part.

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
| 2 vis M3 × 8 à tête fraisée, pour plastique (autotaraudeuses) | Cache de la trappe du dos |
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
