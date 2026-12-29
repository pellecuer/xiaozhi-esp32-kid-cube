# Tests matériels CubeKid : boutons arcade, lecteur RFID2 et bande LED

> **Montage retenu (17 décembre)** : RFID2 et PbHub sur le port A via un répartiteur Grove,
> bande LED A093 directement sur le port B (validée avec `test_leds/`), 4 boutons sur le PbHub.
> 4 boutons + la bande demandent 5 signaux, alors que les ports B et C n'en offrent que 4.
> Le câblage direct des boutons sur les ports B et C décrit plus bas reste utile pour un essai rapide
> sans LED. Le test des boutons sur le PbHub est dans [`test_boutons_pbhub/`](test_boutons_pbhub/test_boutons_pbhub.ino).

## Montrer une démo sans taper de commande

```sh
~/Project/xiaozhi-esp32-kid-cube/cubekid/demo.sh              # une liste : choisir la démo, elle est chargée sur la boîte
~/Project/xiaozhi-esp32-kid-cube/cubekid/demo.sh --raccourci  # une fois : ajoute « Démos CubeKid » au menu des applications
```

La première démo de la liste, la **boîte à jeux**, contient presque tout : les 14 jeux gardés, « Appeler papa » et
« Messages » dans un menu sur l'écran. Une fois chargée, on passe d'une démo à l'autre sur la boîte, sans PC
(sauf pour les cartes d'appel et les messages, qui passent par le service du PC).

Deux sketchs Arduino très courts pour vérifier le matériel **avant** d'écrire la board ESP-IDF
`m5stack/cubekid` (étapes 3 et 4 de [`docs/cubekid-plan.md`](../../docs/cubekid-plan.md)).
Ils ne font partie ni du firmware ni de la compilation ESP-IDF : ils servent seulement à savoir
si le câblage marche, en une soirée.

| Sketch | Ce qu'il vérifie |
|---|---|
| [`test_boutons/`](test_boutons/test_boutons.ino) | Les 4 boutons arcade : un appui = un seul événement (anti-rebond 30 ms) |
| [`test_rfid/`](test_rfid/test_rfid.ino) | Le lecteur RFID2 sur le port A : UID des cartes NTAG215, une seule détection par pose |
| [`test_leds/`](test_leds/test_leds.ino) | La bande SK6812 A093 sur le port B : couleurs puis chenillard sur les 30 LEDs (bibliothèque Adafruit NeoPixel) |
| [`animations_leds/`](animations_leds/animations_leds.ino) | Les ambiances prévues (calme, mission, impression, veilleuse, erreur) plus arc-en-ciel et étoiles ; toucher l'écran passe à la suite |
| [`leds_voix/`](leds_voix/leds_voix.ino) | Pour s'amuser : la bande s'allume selon le volume capté par le micro, un clap change la couleur (rien n'est enregistré) |
| [`cartes_magiques/`](cartes_magiques/cartes_magiques.ino) | Pour s'amuser : une carte posée sur le RFID2 affiche un dessin, joue un petit air et colore la bande ; chaque carte a toujours la même surprise (sans lecteur, toucher l'écran) |
| [`cameleon/`](cameleon/cameleon.ino) | Pour s'amuser : l'écran et la bande prennent la couleur de l'objet montré à la caméra, sans afficher l'image (rien n'est enregistré ; la caméra reste exclue de CubeKid) |
| [`boite_secouee/`](boite_secouee/boite_secouee.ino) | Pour s'amuser : on secoue la boîte, la bande fait une boule à neige puis un dé s'affiche (accéléromètre de la CoreS3) |
| [`harpe_magique/`](harpe_magique/harpe_magique.ino) | Pour s'amuser : la main au-dessus du capteur de proximité joue des notes douces (gamme pentatonique), la bande et l'écran prennent leur couleur |
| [`bille_qui_roule/`](bille_qui_roule/bille_qui_roule.ino) | Pour s'amuser : on penche la boîte, une bille roule à l'écran et attrape des étoiles, traînée de lumière sur la bande (sans score ni chrono) |
| [`ciel_magique/`](ciel_magique/ciel_magique.ino) | Pour s'amuser : lumière éteinte ou main sur le haut de la boîte, la nuit tombe, les étoiles et la Grande Ourse apparaissent ; le soleil se lève au retour de la lumière |
| [`peinture_lumineuse/`](peinture_lumineuse/peinture_lumineuse.ino) | Pour s'amuser : on dessine du doigt en arc-en-ciel avec des notes douces, la bande reprend la couleur ; secouer efface comme une ardoise magique |
| [`perroquet_rigolo/`](perroquet_rigolo/perroquet_rigolo.ino) | Pour s'amuser : doigt posé, on parle ; au lâcher, le perroquet répète en voix de souris (à gauche) ou de géant (à droite), rien n'est gardé |
| [`boussole_tresor/`](boussole_tresor/boussole_tresor.ino) | Pour s'amuser : une boussole montre le nord, la bande passe du froid au chaud quand on se tourne vers un trésor caché (calibration en huit au premier lancement) |
| [`souffle_magique/`](souffle_magique/souffle_magique.ino) | Pour s'amuser : doigt sur l'écran, on souffle et les bougies du gâteau s'éteignent une à une (la voix ne compte pas), puis des fleurs poussent ; rien n'est enregistré |
| [`batterie/`](batterie/batterie.ino) | Pour s'amuser : on tapote la boîte, chaque tape joue un tambour selon le côté tapé (ou les 4 pads de l'écran), avec un flash de couleur |
| [`aquarium/`](aquarium/aquarium.ino) | Pour s'amuser : des poissons suivent le doigt, l'eau et les bulles suivent l'inclinaison, la bande ondule en bleu-vert ; formes lissées |
| [`toupie/`](toupie/toupie.ino) | Pour s'amuser : on fait tourner la boîte à plat, les couleurs tourbillonnent selon la vitesse et le sens, une petite mélodie accélère puis ralentit |
| [`couleurs_echo/`](couleurs_echo/couleurs_echo.ino) | Pour s'amuser : la boîte montre une suite de couleurs et de notes, l'enfant la refait sur 4 zones ; une erreur fait juste rejouer la suite, ni score ni chrono |
| [`feu_artifice/`](feu_artifice/feu_artifice.ino) | Pour s'amuser : on touche le ciel, une fusée siffle et explose en pivoine, cœur, étoile ou saule ; secouer lance un bouquet final |
| [`marchande/`](marchande/marchande.ino) | Jeu de la marchande : 8 cartes jouets avec prix et 11 cartes pièces et billets ; total en direct, paiement, rendu de monnaie expliqué ; mode « apprendre » au premier lancement |
| [`nombre_mystere/`](nombre_mystere/nombre_mystere.ino) | Le nombre mystère : atteindre un nombre en combinant des petits nombres (+ −, puis ×, puis ÷), chacun une seule fois ; chaque calcul sur sa ligne, nombres utilisés barrés ; puzzle toujours faisable (vérifié par un solveur), « Annuler », indice doux, « tout près » sans pénalité, fête quand c'est trouvé ; ni chrono ni score |
| [`etat_batterie/`](etat_batterie/etat_batterie.ino) | État de la batterie : niveau, tension, USB branché ou non, charge en cours ; la bande LED montre le niveau (vert, orange, rouge) |
| [`appel_papa/`](appel_papa/appel_papa.ino) | Cartes « Appeler » et « J'ai besoin de toi », pour papa et pour maman, lancées par l'enfant (maman reçoit les siennes dans sa discussion Telegram avec le bot, `CUBEKID_TELEGRAM_TO_MAMAN`) : la boîte demande au service CubeKid du PC (`POST /call`) d'envoyer un SMS au parent par l'option gratuite Free Mobile « Notifications par SMS » (clé dans `cubekid/.env`, jamais dans la boîte). Sans prénom ; « appel » limité aux heures permises et à quelques fois par heure, « besoin » à toute heure. Wi-Fi et PC : voir `reseau/` |
| [`messages_famille/`](messages_famille/messages_famille.ino) | Essai, hors V1 : messages avec la famille par le bot Telegram. L'enfant choisit un message tout fait en image (« Je t'aime », « J'ai fini ! », « Tu rentres ? », « Un câlin », « J'ai faim », « Bonne nuit »), confirme avec « Envoyer », et le message part dans le groupe familial. Les réponses du groupe (et de lui seul) s'affichent avec le prénom et sont lues une fois à voix haute (voix Mistral) ; les messages vocaux (une minute au plus) sont joués avec la vraie voix ; les messages envoyés portent le prénom saisi dans l'app parent (« Emma (via la boîte) : … ») ; « Réécouter » si elle veut ; un message qui arrive : une seule petite note (aucune aux heures calmes) et la bande LED qui respire doucement en bleu jusqu'à « OK » ; un message arrivé pendant qu'un autre est affiché : une note, et « OK » devient « Suivant » ; jamais de compteur ni de relance. Pas de clavier ni de dictée. Wi-Fi et PC : voir `reseau/` |
| [`reseau/`](reseau/cubekid_reseau.h) | Le réseau des croquis qui parlent au PC, pour déplacer la boîte sans la recharger : elle retient plusieurs Wi-Fi (maison, mamie…) et rejoint le plus fort ; sans Wi-Fi connu, elle ouvre son Wi-Fi « CubeKid » et montre un QR code pour choisir le Wi-Fi du lieu depuis un téléphone ; elle reçoit la liste des Wi-Fi de l'app parent ; elle retrouve le PC (ou le Raspberry Pi) toute seule sur le réseau. `config_local.h` devient facultatif. Après une modification, lancer `python3 copier.py` dans `reseau/` |
| [`sable_magique/`](sable_magique/sable_magique.ino) | Le sable magique : du sable coloré qui coule grain par grain du côté où l'on penche la boîte ; toucher l'écran verse du sable dont la couleur change doucement (couches arc-en-ciel) ; secouer vide la boîte. CoreS3 seule, sans câble ni Wi-Fi |
| [`kaleidoscope/`](kaleidoscope/kaleidoscope.ino) | Le kaléidoscope musical : le trait du doigt se reflète 12 fois en lignes lumineuses qui s'estompent ; chaque trait joue des notes de cloche (aiguës au centre, graves au bord) ; pencher fait tourner les miroirs, secouer efface ; seul, il rêve sans bruit. CoreS3 seule |
| [`piano_lumineux/`](piano_lumineux/piano_lumineux.ino) | Le piano lumineux : 8 touches à l'écran (do à do), une couleur et un nom par note, la bande LED s'allume dans la couleur jouée ; mode « chanson lumineuse » (Au clair de la lune, Ah ! vous dirai-je, maman, Frère Jacques, Ode à la joie, Jingle Bells, Berceuse de Brahms : domaine public) où la note suivante brille, au rythme de l'enfant, sans score |
| [`dessin_magique/`](dessin_magique/dessin_magique.ino) | Le dessin magique, sans IA : l'enfant dessine ce qu'elle veut sur tout l'écran, puis touche une image et son propre dessin s'anime (il bat comme un cœur, nage, tourne ou scintille), LEDs assorties ; rien n'est deviné |
| [`calculer/`](calculer/calculer.ino) | Calculer, sans IA : la boîte affiche « 3 + 4 = ? » selon le niveau CP, CE1 ou CE2 ; l'enfant tape sa réponse sur un pavé de grosses touches ; vert et mélodie si c'est juste, sinon lueur orange et ronds pour recompter, sans note ; elle ne donne jamais le résultat |
| [`regard_vivant/`](regard_vivant/regard_vivant.ino) | Donner vie à la boîte : des yeux qui regardent la carte, les boutons ou l'enfant, clignent et s'endorment ; la bande LED respire et suit les sons de la boîte ; trois petits sons (surprise, réflexion, « c'est parti »). Sans caméra, micro ni Wi-Fi. Voir la section 6 |
| [`boite_a_jeux/`](boite_a_jeux/boite_a_jeux.ino) | La boîte à jeux : les 14 jeux gardés au tri du 20 décembre (les jeux « À supprimer » restent dans leurs dossiers, hors du menu), plus « Appeler papa » et « Messages » (Wi-Fi et PC), derrière un menu en cartes : une grande carte par jeu sur tout l'écran, avec une vignette dessinée pour les enfants qui ne lisent pas encore ; garder le doigt sur la carte pour jouer (un anneau se remplit), toucher deux fois vite pour le jeu suivant (la page tourne en 3D). Dans un jeu, toucher la maison en haut à gauche ouvre une question plein écran : « Jeu suivant » (double flèche, revient au menu sur la carte du jeu d'après) ou « Reprendre » (simple flèche) ; sans réponse en 6 s, le jeu reprend. Retour au menu : appui court sur le bouton d'allumage. Les jeux sont copiés par `generer.py` depuis leurs dossiers ; à compiler avec `--board-options PartitionScheme=custom` (le `partitions.csv` du dossier : 6 Mo pour le programme, réglages gardés). Le plus simple : `cubekid/demo.sh`, qui charge la démo choisie dans une liste |

## 1. Ce qu'il faut acheter

| Article | Pourquoi | Remarques |
|---|---|---|
| Câble **USB-C ↔ USB-A** (ou USB-C ↔ USB-C) | Programmer et alimenter la CoreS3 | Il doit transmettre les **données**. Un câble « charge seule » allume la carte mais le PC ne la voit pas. Aucun câble n'est fourni avec la K128. |
| 2 câbles **Grove (HY2.0-4P) → Dupont mâle** | Relier les ports B et C aux boutons | Souvent vendus par lot de 5. |
| 1 kit de **câbles pour boutons arcade « Raspberry Pi »** : cosse femelle **2,8 mm** → Dupont femelle | Brancher les boutons sans souder | Les boutons Picade reçus ont 2 languettes fines de 2,8 mm (vérifié sur photo). |
| Câble Grove 4 broches | RFID2 → port A | Normalement fourni avec le RFID2. Ne l'achète que s'il manque. |

Pas besoin du bloc d'alimentation : le PC alimente la CoreS3 par l'USB, et la batterie se recharge en même temps.
L'entrée 9–24 V de la DinBase ne sert pas pour ces tests.

À vérifier sur ce que tu as reçu :

- **Le lecteur RFID** : l'étiquette doit indiquer **RFID 2 / U031-B** (ou RFID / U031).
  La référence **U030** est l'unité de pesée HX711, pas un lecteur NFC.
- **La DinBase** (le socle livré avec la K128) : garde-la vissée sous la CoreS3. C'est elle qui porte
  les **ports B et C** et la batterie.
- **Les boutons** : les boutons Picade reçus ont un interrupteur intégré à **2 languettes**, sans LED.
  Un fil sur chaque languette, dans n'importe quel ordre.

## 2. Câblage

> **Avant tout : mettre l'interrupteur du socle du bas (DIN Base) sur ON.** C'est lui qui relie la batterie
> de 500 mAh. Sur OFF, la boîte s'éteint dès qu'on débranche l'USB-C. Vérification : `etat_batterie/`.

```
                 CoreS3 + DinBase
  ┌──────────────────────────────────────────┐
  │ Port A (rouge, I2C)  G2=SDA  G1=SCL       │──── câble Grove ────► Unit RFID2 (0x28)
  │ Port B (noir)        G9  G8               │──── Grove→Dupont ──┐
  │ Port C (bleu)        G17 G18              │──── Grove→Dupont ──┤
  └──────────────────────────────────────────┘                    │
                                                                   ▼
   Fil Grove        Port B           Port C            Micro-interrupteur
   ─────────        ──────           ──────            ──────────────────
   jaune            G9  → Histoire   G17 → Créer        une languette
   blanc            G8  → Jeu        G18 → Parle        une languette
   noir   (GND)     → masse commune des 4 boutons      autre languette
   rouge  (5 V)     NE PAS BRANCHER (isole-le avec du ruban adhésif)
```

- Sur chaque bouton : une languette à la masse, l'autre au fil du GPIO (l'ordre n'a pas d'importance).
- Une seule chaîne de masse suffit pour les 4 boutons : branche-la sur le fil **noir du port B**.
  Le fil noir du port C peut rester libre (isolé).
- Le **fil rouge (5 V) ne va jamais sur un bouton**. Les GPIO de l'ESP32-S3 sont en 3,3 V ; le sketch active
  la résistance de rappel interne, il n'y a rien d'autre à ajouter.
- Selon le câble, le jaune et le blanc peuvent être inversés : ce n'est pas grave, l'écran du test affiche
  le numéro de GPIO de chaque bouton, tu sauras lequel est lequel.
- Le RFID2 se branche seul sur le **port A** (rouge, sur le côté de la CoreS3). Il ne lit qu'à moins de 2 cm.

Broches choisies parce qu'elles sont libres sur la CoreS3 : G1/G2 (port A), G8/G9 (port B), G17/G18 (port C).
Les autres sont prises : G0, G13, G14, G33, G34 (audio), G11/G12 (bus I2C interne), G3, G4, G35, G36, G37 (écran
et carte SD), G38–G48 et G15/G16 (caméra). Source : [page CoreS3 de M5Stack](https://docs.m5stack.com/en/core/CoreS3).

**Sans DinBase** (si ton kit n'en a pas, ou si tu la retires) : les ports B et C disparaissent.
Les boutons se branchent alors avec des fils Dupont **mâles** dans le connecteur femelle M-Bus sous la CoreS3,
sur **G5, G6, G7 et G10** et une broche **GND** (repère les broches sur le schéma M-Bus de la page CoreS3).
Dans `test_boutons.ino`, remplace alors 9, 8, 17, 18 par 5, 6, 7, 10.

### Écart avec le plan

Le plan prévoit les boutons sur un **PbHub** branché au port A avec un répartiteur Grove.
Le câblage direct sur les ports B et C ne demande ni PbHub ni répartiteur, et les boutons sont lus
directement par les GPIO (la classe `Button` du firmware s'en sert déjà). Le PbHub resterait utile
pour piloter la bande de LEDs. Le choix final se fera à l'étape 3 ; ces tests valent pour les deux cas.

## 3. Installer l'environnement (Arduino IDE)

1. Installer **Arduino IDE 2** depuis <https://www.arduino.cc/en/software>.
2. *Fichier → Préférences → URL de gestionnaire de cartes supplémentaires* : ajouter
   `https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json`
3. *Outils → Carte → Gestionnaire de cartes* : chercher **M5Stack**, installer le paquet M5Stack.
4. *Outils → Gérer les bibliothèques* : installer **M5Unified** (il installe aussi M5GFX).
   Le test RFID n'a besoin d'aucune autre bibliothèque : le pilote MFRC522 est dans le sketch.
5. Brancher la CoreS3 au PC avec le câble USB-C, puis *Outils → Carte → M5Stack → M5CoreS3* et choisir le port.
   - Sous Windows, le port apparaît comme « COMx » ; sous macOS comme `/dev/cu.usbmodem…`.
   - **Si aucun port n'apparaît** : maintenir le bouton reset de la CoreS3 environ 2 secondes, jusqu'à ce que
     la petite LED verte s'allume, puis relâcher. La carte passe en mode téléchargement. Après le
     téléversement, appuyer une fois sur reset pour lancer le programme.
6. Ouvrir `test_boutons/test_boutons.ino` (ou `test_rfid/test_rfid.ino`), cliquer sur **Téléverser**,
   puis ouvrir le *Moniteur série* à **115200 bauds**.

Si le moniteur série reste vide alors que l'écran marche, vérifie *Outils → USB CDC On Boot → Enabled*.

## 4. Ce qu'on doit voir

**Boutons** : quatre cases à l'écran. Chaque case s'allume tant que son bouton est enfoncé, et le moniteur
série affiche une ligne « appuyé » puis une ligne « relâché » par appui. Le compteur d'appuis doit monter
de 1 exactement à chaque appui, même en tapant vite : sinon, il faut allonger l'anti-rebond.
Si une case est allumée sans appui, un fil GPIO touche la masse.

**RFID** : « Pose une carte » à l'écran. En posant une carte NTAG215, une seule ligne apparaît :

```
[12345 ms] carte posee : UID=04A1B2C3D4E580 (7 octets, SAK=0x00, NTAG/Ultralight)
```

Puis « carte retiree » quand on l'enlève. Rien ne se répète tant que la carte reste posée.
Note l'UID de chaque carte : la correspondance UID → carte (lion, 7, +, hiver…) ira dans l'app parent.
Si l'écran affiche « Lecteur absent », vérifie le câble sur le port A et l'étiquette du module.

## 5. Ce qui reste à valider sur la vraie boîte

Ces sketchs ont seulement été vérifiés à la syntaxe, sans carte branchée. Restent à tester :

- que les 4 boutons donnent un seul événement par appui ;
- que le RFID2 répond en `0x28` et lit les UID 7 octets des NTAG215 (le pilote suit le protocole
  ISO 14443-3 du MFRC522, mais n'a pas encore tourné sur le WS1850S) ;
- la distance de lecture à travers l'épaisseur prévue pour la coque ;
- l'alimentation 5 V des ports sur batterie seule, câble USB débranché.

## 6. Le regard vivant (`regard_vivant/`)

L'essai marche avec la CoreS3 seule. Il utilise aussi la bande LED (port B), le lecteur RFID2 et le PbHub (port A)
s'ils sont branchés au démarrage. Sans eux, on touche l'écran :

| Ce qui se passe | Les yeux | Sans la pièce, toucher |
|---|---|---|
| Une carte est posée sur le lecteur | à droite, vers la carte | le bord droit |
| Histoire, Jeu ou Créer | vers le bas, puis la boîte réfléchit | le bord bas |
| Parle est tenu | droit devant, pupilles plus grandes | le milieu, en gardant le doigt |
| Une courte chanson (pour essayer la stéréo) | sourient et se balancent | le bord haut |

Après 20 secondes sans rien, les yeux se ferment et la bande s'éteint. « Parle » n'ouvre pas le micro dans cet essai.
Si le PbHub est branché sans boutons, ses entrées peuvent flotter et faire réagir la boîte toute seule.

### Deux haut-parleurs (stéréo)

Les sons et la chanson sont déjà calculés en stéréo. Avec le haut-parleur intégré, les deux côtés sont mélangés.

L'ampli DFR0954 (MAX98357A) n'a qu'une sortie. Il y a donc deux montages :

- **Un ampli, deux haut-parleurs 8 Ω en parallèle** (4 Ω, admis par l'ampli) : plus de son, mais pas de stéréo.
- **Deux amplis, un haut-parleur chacun** : vraie stéréo. Les deux amplis partagent les trois mêmes fils de signal.

| Broche des deux amplis | CoreS3 |
|---|---|
| BCLK | G17 (port C, jaune) |
| LRC | G18 (port C, blanc) |
| DIN | G8 (port B, le fil que la bande LED n'utilise pas) |
| VCC, GND | 5 V, GND |
| SD, ampli gauche | relié à VCC |
| SD, ampli droit | relié à VCC par une résistance de 680 kΩ |

La résistance suppose celle de 680 kΩ déjà présente sur la carte (page DFRobot) : à vérifier au montage. Si l'ampli droit
joue le même côté que le gauche ou reste muet, c'est elle qu'il faut revoir.
Ensuite, mettre `kTwoSpeakers` à `true` dans `regard_vivant.ino`. Si la bande reste éteinte, échanger `kLedPin` et `kDinPin`.
Le port B doit être partagé entre la bande et les amplis (second répartiteur Grove, ou fils Dupont).

À tester sur la vraie boîte : le câblage stéréo n'a jamais tourné ; l'alimentation sur batterie, déjà juste avec la bande
LED seule ; l'effet réel, car avec environ 15 cm entre les haut-parleurs la gauche et la droite restent proches à l'oreille.
