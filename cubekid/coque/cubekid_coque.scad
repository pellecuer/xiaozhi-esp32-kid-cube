// cubekid_coque.scad — coque « pupitre » de CubeKid (OpenSCAD 2021.01 ou plus récent)
//
// Usage :
//   openscad -o capot.stl -D 'part="capot"' cubekid_coque.scad
//   parties : assembly, socle, capot, diffuser, bumper, sleeve, clamp, plunger, pwr_clip,
//             test_coupon, capot_essai, theme_plate, facade
//
// Forme : devant, une tablette basse porte les 4 boutons en carré 2 x 2 (près des mains) ;
// derrière, un plan incliné à 50° porte l'écran (à gauche) et le lutrin à carte avec le
// lecteur RFID (à droite) ; l'arrière est vertical, avec une poignée creusée en haut.
// Trois pièces rigides : le socle (bac du bas), le liseré lumineux, le capot.
//
// Repère de la boîte (mm) : X de gauche à droite vu de face, Y de l'avant vers
// l'arrière, Z vers le haut. Origine : coin avant gauche, sous le fond.
//
// Le module CoreS3 + DinBase est décrit dans un « repère module à plat » (celui de la
// version boîte : façade verticale en Y = 0, module derrière) puis basculé sur la pente
// par mod_tf(). Les cotes M5Stack viennent de m5stack_cotes.scad.

include <m5stack_cotes.scad>

part = "assembly";
show_ref = true;      // afficher les modèles officiels dans "assembly" (voir tools/fetch_ref.sh)

/* ---------- Dimensions générales ---------- */
W        = 173;   // largeur : la coque souple (W + 7) tient sur un plateau de 180 mm
D        = 168;   // profondeur : 2 x 2 boutons devant, module écran derrière la pente
WALL     = 3;     // parois
FLOOR    = 3;     // fond
R_OUT    = 24;    // rayon des arêtes verticales
R_FRONT  = 12;    // arrondi du bord avant de la tablette (appui des poignets)
R_TOP    = 22;    // arrondi du haut de la pente
R_BACK   = 12;    // arrondi du haut du dos
R_SIDE   = 10;    // arrondi des arêtes entre les flancs et le dessus (tablette, pente, dos)
FIT      = 0.2;   // jeu d'assemblage entre pièces imprimées

TRAY_H   = 40;    // hauteur du socle
DIFF_H   = 12;    // hauteur visible du liseré lumineux
DIFF_T   = 2;
Z_CAP    = TRAY_H + DIFF_H;   // 52 : bas du capot
ZS       = 62;    // dessus de la tablette des boutons
SH       = 90;    // profondeur de la tablette (début de la pente)
TILT     = 50;    // pente de l'écran, depuis l'horizontale
ZT       = 122;   // haut de la pente et dessus arrière
RUN      = (ZT - ZS) / tan(TILT);
SLOPE_L  = (ZT - ZS) / sin(TILT);   // 78 mm

/* ---------- Module CoreS3 + DinBase (repère module à plat) ---------- */
CHAMBER  = 14;    // chambre à gauche du module : prise Grove du Port A + tunnel USB-C
MOD_RAIL = 3;     // le module repose sur 2 rails (vers le bas de la pente)
MX0      = WALL + CHAMBER;          // face gauche du module
MZ0      = FLOOR + MOD_RAIL;        // bord bas du module (repère à plat)
MXc      = MX0 + M5_W / 2;
MZc      = MZ0 + M5_W / 2;
function mX(x) = MXc + x;
function mY(y) = WALL + (M5_Y_FRONT - y);
function mZ(z) = MZc - z;
MOD_BACK = mY(M5_Y_BACK);           // 34.5
FOAM     = 1.5;
MOD_GAP  = 0.1;   // jeu entre le verre et la face intérieure de la pente
S_C      = 32;    // centre de l'écran, compté le long de la pente depuis son pied
// point de la face intérieure de la pente où se trouve le centre du verre
F_IN     = [SH + S_C * cos(TILT) + WALL * sin(TILT), ZS + S_C * sin(TILT) - WALL * cos(TILT)];
module mod_tf() {   // repère module à plat -> boîte (bascule de 90 - TILT)
    translate([0, F_IN[0], F_IN[1]]) rotate([-(90 - TILT), 0, 0]) translate([0, -WALL + MOD_GAP, -MZc]) children();
}
module slope_frame() {   // (x, s le long de la pente, h vers l'extérieur ; h = 0 sur la face)
    translate([0, SH, ZS]) rotate([TILT, 0, 0]) children();
}

/* ---------- Boutons ---------- */
BTN_HOLE = 30.0;  // trou des boutons arcade 30 mm (à valider avec test_coupon)
BTN_BEZEL= 36;
BTN_NUT  = 36;
BTN_DEPTH= 42;
// 2 x 2 : Histoire, Jeu (rang du fond), Créer, Parle (rang de devant) ; 6 mm entre colonnes, 4 mm entre rangs
BTNS     = [[W / 2 - 21, 70], [W / 2 + 21, 70], [W / 2 - 21, 30], [W / 2 + 21, 30]];
SHELF_T  = WALL;                    // épaisseur de la tablette (les boutons se clipsent dans 1 à 4 mm)

/* ---------- Lutrin à carte et RFID2 ---------- */
CARD      = [87, 56];                // zone carte (carte 85,6 x 54)
CARD_X0   = 79;
CARD_S0   = 8;                       // bas de la zone, le long de la pente
CARD_DEPTH= 1.2;                     // creux : il reste 1,8 mm de plastique devant l'antenne
LEDGE     = [4, 6.5];                // rebord du lutrin : épaisseur, hauteur
RFID_C    = [CARD_X0 + CARD[0] / 2, CARD_S0 + CARD[1] / 2];
TOKEN_D   = 41;                      // creux du jeton (jeton de 40 mm : trop gros pour être avalé)

/* ---------- Unités dans le socle ---------- */
HUB_POS   = [WALL, 60, FLOOR];      // répartiteur Grove, debout contre la paroi gauche
PBHUB_POS = [W - WALL, 50, FLOOR];  // PbHub, debout contre la paroi droite

/* ---------- Liseré LED ---------- */
RAIL_IN  = 11;
RAIL_T   = 1.6;
SHELF_H  = 7;

/* ---------- Raspberry Pi ---------- */
// Le Raspberry Pi (serveur de la maison) vit à part : chaleur et bruit du ventilateur.
// Le dos du socle est donc fermé.

/* ---------- Haut-parleur futur (ampli I2S), flanc droit ---------- */
SPK_D    = 40;
SPK_POS  = [133, 72.5];  // (Y, Z)

/* ---------- Poignée creusée à l'arrière ---------- */
GRIP     = [76, 150, 92, 108, 18];   // x0, x1, z0, z1, profondeur

/* ---------- Thèmes : frise sous le liseré ---------- */
THEME    = "licorne";            // "sobre", "licorne", "etoiles", "feuilles", "vierge"
PLATE    = [W / 2 - 50, W / 2 + 50, 8];         // x0, x1, z0 de la poche (ouverte en haut du socle)
PLATE_D  = 1.6;
PLATE_UC = 0.8;
RELIEF   = 0.8;

/* ---------- Visserie ---------- */
INSERT_D = 4.0;   // insert fileté M3 à chaud
INSERT_L = 6;
M3_CLR   = 3.4;
POSTS    = [[17, 42], [W - 17, 42], [11, D - 24], [W - 30, D - 17]];   // vis M3 x 50 par-dessous
$fn      = 48;

/* ================= Outils ================= */
module rrect(w, d, r) { offset(r) offset(-r) square([w, d]); }
module rrect_c(a, b, r) { translate([-a / 2, -b / 2]) rrect(a, b, r); }
module outline(inset = 0) { translate([inset, inset]) rrect(W - 2 * inset, D - 2 * inset, max(R_OUT - inset, 0.5)); }
module ring2d(a, b) { difference() { outline(a); outline(b); } }
module slot2d(l, w) { hull() for (s = [-1, 1]) translate([s * (l - w) / 2, 0]) circle(d = w); }
module box_at(p0, p1) { translate(p0) cube(p1 - p0); }

// profil (y, z) : deux blocs convexes, chacun enveloppe de ses arrondis
function top_center() =
    [SH + (cos(TILT) * (ZT - R_TOP - ZS) + R_TOP) / sin(TILT), ZT - R_TOP];
module profile2d() {
    hull() {   // tablette
        translate([0, -10]) square([0.01, 1]);
        translate([R_FRONT, ZS - R_FRONT]) circle(r = R_FRONT, $fn = 64);
        translate([SH + 5, -10]) square([0.01, ZS + 10]);
    }
    hull() {   // pente et dos
        translate([SH, -10]) square([0.01, ZS + 10]);
        translate(top_center()) circle(r = R_TOP, $fn = 96);
        translate([D - R_BACK, ZT - R_BACK]) circle(r = R_BACK, $fn = 48);
        translate([D - 0.01, -10]) square([0.01, 1]);
    }
}
// arêtes latérales arrondies : le profil est rentré, tranche par tranche, près des flancs
SIDE_N = 16;
function side_inset(x, r) = x >= r ? 0 : r - sqrt(r * r - (r - x) * (r - x));

module in_x(w = W) { rotate([90, 0, 90]) linear_extrude(w) children(); }   // profil (y, z) extrudé en X
module outer_solid() {
    intersection() {
        side_body(0);
        linear_extrude(ZT + 1) outline();
    }
}
module inner_solid() {
    intersection() {
        side_body(WALL);
        translate([0, 0, FLOOR]) linear_extrude(ZT) outline(WALL);
    }
}
module side_body(extra) {   // corps central + tranches arrondies près des flancs
    r = R_SIDE - extra;
    translate([extra + r, 0, 0]) in_x(W - 2 * (extra + r)) offset(delta = -extra) profile2d();
    for (side = [0, 1], k = [0 : SIDE_N - 1]) {
        x0 = extra + k * r / SIDE_N; x1 = extra + (k + 1) * r / SIDE_N;
        ins = side_inset((x0 + x1) / 2 - extra, r);
        translate([side == 0 ? x0 - (k == 0 ? 1 : 0) : W - x1, 0, 0])
            in_x(x1 - x0 + (k == 0 ? 1 : 0) + 0.01) offset(delta = -extra - ins) profile2d();
    }
}
// « nid » sur le dessus : creux arrondi sur presque toute la largeur, derrière l'écran et la carte,
// pour poser des petits personnages ou les cartes du moment (une carte y tient debout).
// Derrière lui, le capot est plein jusqu'au dos : pas de plafond à imprimer dans le vide (capot dos au plateau).
NEST = [24, W - 24, 146, 22, 11, 6];   // x0, x1, y centre, largeur, profondeur, rayon
module nest(g = 0) {
    r = NEST[5];
    hull() for (x = [NEST[0] + r, NEST[1] - r], y = [NEST[2] - NEST[3] / 2 + r, NEST[2] + NEST[3] / 2 - r])
        translate([x, y, ZT - NEST[4] + r]) { sphere(r = r + g, $fn = 32); cylinder(r = r + g, h = 40, $fn = 32); }
}
module nest_liner() {   // doublure souple (TPU, couleur du thème) posée dans le nid : rien ne glisse ni ne claque
    difference() { intersection() { outer_solid(); nest(-0.2); } nest(-1.4); }
}
// prises latérales : un creux de chaque côté du socle, sous le liseré, pour porter la boîte à deux mains
SIDE_GRIP = [103, 138, 7.5, 20, 32, 10, 3];   // y0, y1, z bas, z haut à l'entrée, z haut au fond, profondeur, rayon
// le plafond monte vers l'intérieur à plus de 45° : il s'imprime sans support, socle à plat
module side_grips(g = 0, down = 0) { for (m = [0, 1]) mirror_x(m) hull() { side_grip(g); translate([0, 0, -down]) side_grip(g); } }
module side_grip(g) {
    r = SIDE_GRIP[6]; d = SIDE_GRIP[5];
    for (y = [SIDE_GRIP[0] + r, SIDE_GRIP[1] - r]) {
        for (x = [-10, d - r]) translate([x, y, SIDE_GRIP[2] + r]) sphere(r = r + g, $fn = 24);
        for (x = [-10, 0]) translate([x, y, SIDE_GRIP[3] - r + x]) sphere(r = r + g, $fn = 24);   // hors de la paroi : plus bas, pour garder la pente
        translate([d - 1, y, SIDE_GRIP[4] - 1]) sphere(r = 1 + g, $fn = 16);   // fond pointu : pas de plafond plat
    }
}
module grip_box(g = 0) {
    box_at([GRIP[0] - g, D - GRIP[4] - g, GRIP[2] - g], [GRIP[1] + g, D + 1, GRIP[3] + g]);
}

/* ================= Socle ================= */
module socle() {
    difference() {
        union() {
            intersection() {
                difference() { outer_solid(); inner_solid(); }
                translate([-1, -1, -1]) cube([W + 2, D + 2, TRAY_H + 1]);
            }
            translate([0, 0, TRAY_H]) linear_extrude(1.5) ring2d(DIFF_T + FIT, WALL + 0.6);   // centre le liseré
            led_shelf_and_rail();
            for (p = POSTS) translate([p[0], p[1], 0]) cylinder(r = 5.5, h = Z_CAP);
            hub_cradle(HUB_POS, HUB_DIM, false);
            hub_cradle(PBHUB_POS, PBHUB_DIM, true);
            if (TRAP_ON) trap_bosses();
            for (p = PL_SCREWS) translate([p[0], p[1], 0]) cylinder(d = 8, h = FLOOR + INSERT_L);   // bossages des vis du socle-tiroir
            intersection() { side_grips(2.5, 10); translate([0, 0, FLOOR - 0.01]) linear_extrude(TRAY_H) outline(0.5); }
        }
        for (p = POSTS) translate([p[0], p[1], -1]) {
            cylinder(d = M3_CLR, h = Z_CAP + 2);
            cylinder(d = 6.6, h = 9);                    // lamage : vis M3 x 50
        }
        floor_vents();
        for (p = PADS) translate([p[0], p[1], -1]) cylinder(d = PAD[0], h = PAD[1] + 1);   // logements des patins
        rail_notch();
        plate_pocket(0);
        side_grips(0);
        if (TRAP_ON) trap_cut();
        for (p = PL_SCREWS) translate([p[0], p[1], -1]) cylinder(d = INSERT_D, h = INSERT_L + 1);   // inserts posés par-dessous
        for (sx = [0, 1]) mirror_x(sx) pl_hook_cut();
        if (SNAP_ON) { snap_groove(); snap_groove(SNAP_Z2); }
        // décor : stries et galets lisses autour des prises ; fentes des bumps
        difference() { sleeve_striae(o = 0, z0 = STRIA_SOCLE[0], z1 = STRIA_SOCLE[1]); bump_zones(); }
        grip_pockets(o = 0);
        for (b = BUMPS) bump_tf(b) bump_slot();
    }
}
module led_shelf_and_rail() {
    steps = RAIL_IN + RAIL_T - WALL;
    for (i = [0 : steps - 1])
        translate([0, 0, TRAY_H - SHELF_H + i * SHELF_H / steps])
            linear_extrude(SHELF_H - i * SHELF_H / steps) ring2d(WALL - 0.01, WALL + i + 1);
    translate([0, 0, TRAY_H]) linear_extrude(DIFF_H - 0.5) ring2d(RAIL_IN, RAIL_IN + RAIL_T);
}
module rail_notch() {   // passage du câble de la bande (Port B) vers l'arrière gauche
    box_at([24, D - RAIL_IN - RAIL_T - 1, TRAY_H - 0.01], [32, D - RAIL_IN + 1, TRAY_H + 6]);
}
module hub_cradle(p, dim, right) {   // unité debout contre une paroi, glissée par le haut
    L = dim[0]; Hh = dim[1]; T = dim[2] + 0.4;
    translate([right ? W : 0, 0, 0]) mirror([right ? 1 : 0, 0, 0]) translate([right ? W - p[0] : p[0], 0, 0]) {
        for (y = [p[1] - 2, p[1] + L]) box_at([-0.01, y, FLOOR - 0.01], [T + 1.4, y + 2, FLOOR + Hh]);
        for (y = [p[1], p[1] + L - 1.5]) box_at([T, y, FLOOR - 0.01], [T + 1.4, y + 1.5, FLOOR + Hh]);
    }
}
// Patins adhésifs : logements de 13 mm, 1 mm de creux, hors de la lèvre du pare-chocs
// et de la coque souple (7 mm), donc les mêmes patins servent avec ou sans elles.
PAD  = [13.4, 1];
PADS = [[24, 16], [W - 24, 16], [30, D - 15], [W - 45, D - 15]];
module floor_vents() {
    for (y = [96 : 6 : 140]) translate([W / 2, y, -1]) linear_extrude(FLOOR + 2) slot2d(60, 2.5);
}

/* ================= Liseré lumineux ================= */
module diffuser() { translate([0, 0, TRAY_H]) linear_extrude(DIFF_H + 1) ring2d(0, DIFF_T); }

/* ================= Capot ================= */
module capot() {
    difference() {
        union() {
            intersection() {
                difference() {
                    difference() { outer_solid(); grip_box(0); nest(0); }
                    difference() { inner_solid(); grip_box(2.5); hull() { nest(2.5); translate([0, 20, 0]) nest(2.5); } }
                }
                translate([-1, -1, Z_CAP]) cube([W + 2, D + 2, ZT]);
            }
            // marche intérieure qui reçoit le haut du liseré
            translate([0, 0, Z_CAP]) linear_extrude(3) ring2d(DIFF_T + FIT, WALL + 0.6);
            for (p = POSTS) let(h = p[1] < D / 2 ? ZS - SHELF_T - Z_CAP + 0.5 : 10) hull() {   // bossage + voile vers la paroi
                translate([p[0], p[1], Z_CAP]) cylinder(r = 4.5, h = h);
                if (p[1] < D / 2) box_at([p[0] < W / 2 ? WALL - 0.5 : W - WALL - 0.5, p[1] - 1.5, Z_CAP], [p[0] < W / 2 ? WALL + 0.5 : W - WALL + 0.5, p[1] + 1.5, Z_CAP + h]);
                else box_at([p[0] - 1.5, D - WALL - 0.5, Z_CAP], [p[0] + 1.5, D - WALL + 0.5, Z_CAP + h]);
            }
            mod_tf() { module_mount(); speaker_duct(); clamp_bosses(); plunger_guide(); usb_tube(); }
            card_ledge();
            facade_pegs();
            rfid_guides();
            rfid_clips();
            spk_ring();
            shelf_ribs();
            // symboles en relief (10 mm, 0,8 mm) : on les reconnaît au toucher sans savoir lire
            // au-dessus la fonction (livre, dé, crayon, micro), en dessous la forme des réponses de QCM
            for (i = [0 : 3]) let(b = BTNS[i], sx = b[0] < W / 2 ? -1 : 1) {
                translate([b[0] + sx * (BTN_BEZEL / 2 + 7), b[1] + ICON_DY, ZS - 0.01]) linear_extrude(ICON_H + 0.01) scale(ICON_S) icon(i);
                translate([b[0] + sx * (BTN_BEZEL / 2 + 7), b[1] - ICON_DY, ZS - 0.01]) linear_extrude(ICON_H + 0.01) scale(ICON_S) shape(i);
            }
        }
        translate([0, 0, Z_CAP - 1]) linear_extrude(2) ring2d(-1, DIFF_T + FIT);
        for (p = POSTS) translate([p[0], p[1], Z_CAP - 1]) cylinder(d = INSERT_D, h = INSERT_L + 1);
        for (b = BTNS) translate([b[0], b[1], ZS - SHELF_T - 1]) cylinder(d = BTN_HOLE, h = SHELF_T + 2, $fn = 96);
        mod_tf() { screen_window(); mic_slots(); duct_grille(); usb_opening(); plunger_hole(); power_icon_cut(); clamp_holes(); }
        card_zone();
        spk_grille();
        back_vents();
        sticker_frame();
        // trait gravé sous la poignée : « on porte ici »
        translate([(GRIP[0] + GRIP[1]) / 2, D - 0.6, GRIP[2] - 6]) rotate([-90, 0, 0]) linear_extrude(1) slot2d(40, 2);
    }
}
module card_zone() {   // encoche du capot sous celle de la façade, pour reprendre la carte
    slope_frame() translate([RFID_C[0], CARD_S0 + CARD[1], -0.6]) scale([1.6, 1, 1]) cylinder(r = 7, h = 3);
}

/* ================= Façade de pente (une par thème, clipsée) ================= */
// Plaque de 2 mm posée sur la pente, dans la couleur du thème. Elle porte le creux de la
// carte et un cadre sombre en relief autour de l'écran (changement de filament à 2 mm).
// Imprimée à plat, dos sur le plateau ; 4 ergots du capot entrent à force dans son dos.
FAC_T     = 2.0;
FAC_FRAME = [5, 0.8];                    // cadre de l'écran : largeur, relief
FAC_X     = [10, W - 10];
FAC_S     = [1.5, 67];                 // le haut s'arrête avant l'arrondi du sommet
FAC_STEP  = CARD_X0 - 2;                 // à droite de ce X, la façade s'arrête au-dessus du rebord
SCR_OPEN  = M5_GLASS + 2.4 + 3;          // ouverture : on voit le chanfrein du capot
PEGS      = [[14, 4], [FAC_STEP - 3, 4], [14, 65], [90, 65], [W - 20, 65]];   // (x, s)
PEG       = [3.0, 1.4];                  // ergot : diamètre, hauteur ; trou de la façade 3,1
module facade2d() {
    offset(3) offset(-3) union() {
        translate([FAC_X[0], FAC_S[0]]) square([FAC_STEP - FAC_X[0], FAC_S[1] - FAC_S[0]]);
        translate([FAC_X[0], CARD_S0]) square([FAC_X[1] - FAC_X[0], FAC_S[1] - CARD_S0]);
    }
}
module facade_cuts() {
    slope_frame() {
        translate([MXc, S_C, -1]) linear_extrude(FAC_T + 3) rrect_c(SCR_OPEN, SCR_OPEN, 3.5);
        translate([CARD_X0, CARD_S0 - 1, FAC_T - CARD_DEPTH]) linear_extrude(3) rrect(CARD[0], CARD[1] + 1, 3);
        translate([RFID_C[0], CARD_S0 + CARD[1], -1]) scale([1.6, 1, 1]) cylinder(r = 7, h = FAC_T + 3);
        // jeton rond : la façade est percée au centre de l'antenne, le jeton se pose sur le capot
        // (0,8 mm plus bas que la carte) et s'arrête sur le bas du trou ; encoche en haut pour le prendre
        translate([RFID_C[0], RFID_C[1], -1]) cylinder(d = TOKEN_D, h = FAC_T + 3, $fn = 96);
        translate([RFID_C[0], RFID_C[1], -1]) translate([-6, 0]) cube([12, TOKEN_D / 2 + 5, FAC_T + 3]);
        for (p = PEGS) translate([p[0], p[1], -1]) cylinder(d = PEG[0] + 0.1, h = 1 + PEG[1] + 0.2, $fn = 24);
    }
    mod_tf() for (x = [mX(-14), mX(-6), mX(2), mX(10)])   // micros
        translate([x, -20, MZ0 + M5_W + 1.1]) rotate([-90, 0, 0]) linear_extrude(40) slot2d(5, 1.2);
    mod_tf() for (x = [74, 77]) translate([x, -20, 27]) rotate([-90, 0, 0]) linear_extrude(40) rotate(90) slot2d(24, 1.6);
}
module facade_body() { difference() { slope_frame() linear_extrude(FAC_T) facade2d(); facade_cuts(); } }
module facade_frame() {   // cadre sombre (2e couleur)
    difference() {
        slope_frame() translate([0, 0, FAC_T - 0.01]) linear_extrude(FAC_FRAME[1] + 0.01) intersection() {
            translate([MXc, S_C]) rrect_c(SCR_OPEN + 2 * FAC_FRAME[0], SCR_OPEN + 2 * FAC_FRAME[0], 5);
            offset(-1.5) facade2d();
        }
        facade_cuts();
    }
}
module facade() { facade_body(); facade_frame(); }
module facade_pegs() { slope_frame() for (p = PEGS) translate([p[0], p[1], -0.5]) cylinder(d = PEG[0], h = PEG[1] + 0.5, $fn = 24); }
module card_ledge() {   // rebord du lutrin : la carte s'y pose, le bas de la carte ne glisse pas
    slope_frame() translate([CARD_X0 - 1, CARD_S0 - LEDGE[0], -0.5])
        hull() { cube([CARD[0] + 2, LEDGE[0], 0.5 + LEDGE[1] - 1]); translate([0, 1, 0]) cube([CARD[0] + 2, LEDGE[0] - 1, 0.5 + LEDGE[1]]); }
}
module rfid_guides() {   // 4 équerres qui calent le RFID2, face antenne contre la pente
    slope_frame() translate([RFID_C[0], RFID_C[1], -WALL]) for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * (RFID2_DIM[0] / 2 + 0.3), sy * (RFID2_DIM[1] / 2 + 0.3), -4]) mirror([sx < 0 ? 1 : 0, 0, 0]) mirror([0, sy < 0 ? 1 : 0, 0])
            difference() { translate([-6, -6, 0]) cube([7.5, 7.5, 4.01]); translate([-7, -7, -1]) cube([7, 7, 6]); }
}
// 2 languettes souples au milieu des grands côtés : le RFID2 se clipse, antenne contre la pente,
// sans adhésif (le connecteur Grove est sur un petit côté, laissé libre)
CLIP_RF = [12, 1.4, 0.9, 0.3];   // largeur, épaisseur, saillie du crochet, jeu
module rfid_clips() {
    t = CLIP_RF[1]; e = CLIP_RF[2]; g = CLIP_RF[3];
    hb = RFID2_DIM[2] + g;   // dos du lecteur, compté depuis la face intérieure
    slope_frame() translate([RFID_C[0], RFID_C[1], -WALL]) for (sy = [-1, 1]) mirror([0, sy < 0 ? 1 : 0, 0])
        translate([-CLIP_RF[0] / 2, RFID2_DIM[1] / 2 + g, 0]) {
            translate([0, 0, -hb - 2.2]) cube([CLIP_RF[0], t, hb + 2.2 + 0.01]);
            // crochet : rampe d'entrée et face d'arrêt inclinée (imprimable sans support)
            translate([0, 0, -hb]) rotate([90, 0, 90]) linear_extrude(CLIP_RF[0])
                polygon([[0.01, 0], [-e, -0.3], [-e, -0.9], [0.01, -2.2]]);
        }
}
module spk_grille() {
    translate([W + 1, SPK_POS[0], SPK_POS[1]]) rotate([0, -90, 0]) linear_extrude(WALL + 2)
        for (r = [0, 6, 12]) for (a = [0 : (r == 0 ? 360 : 360 / (r / 2)) : 359])
            rotate(a) translate([r, 0]) circle(d = 2.6, $fn = 16);
}
module spk_ring() {
    translate([W - WALL + 0.01, SPK_POS[0], SPK_POS[1]]) rotate([0, -90, 0])
        difference() { cylinder(d = SPK_D + 0.6 + 2.4, h = 2); translate([0, 0, -1]) cylinder(d = SPK_D + 0.6, h = 4); }
}
module back_vents() {   // derrière le module : nid d'abeille de trous de 2,5 mm (un doigt n'y passe pas)
    translate([0, D + 1, 0]) rotate([90, 0, 0]) linear_extrude(WALL + 2) intersection() {
        translate([40, 56]) rrect(GRIP[0] - 4 - 40, 54, 9);   // à gauche du creux de la poignée (x < 72)
        for (i = [0 : 10], j = [0 : 17]) translate([38 + i * 3.6 + (j % 2) * 1.8, 54 + j * 3.4]) circle(d = 2.5, $fn = 16);
    }
}
/* ---------- Décor : stries du socle, galets des prises, cadre à autocollants ---------- */
STRIA = [4, 2.6, 0.9, 4, TRAY_H - 3];    // pas, largeur, creux, z bas, z haut (sur la coque souple)
POCKET_Y = [SIDE_GRIP[0] - 9, SIDE_GRIP[1] + 9];   // galet lisse autour de chaque prise latérale
DECO_D = 0.8;                                      // creux des galets et du cadre
STICK = [92, 152, 58, 86, 7];                      // cadre à autocollants au dos : x0, x1, z0, z1, rayon
function per_len(o = 0) = 2 * (W - 2 * R_OUT) + 2 * (D - 2 * R_OUT) + 2 * PI * (R_OUT + o);
function per_pt(s, o = 0) = let(R = R_OUT, a = PI * (R + o) / 2, l1 = W - 2 * R, l2 = D - 2 * R,
        e = [l1, l1 + a, l1 + a + l2, l1 + 2 * a + l2, 2 * l1 + 2 * a + l2, 2 * l1 + 3 * a + l2, 2 * l1 + 3 * a + 2 * l2])
    s < e[0] ? [R + s, -o, -90] :
    s < e[1] ? let(t = -90 + (s - e[0]) / a * 90) [W - R + (R + o) * cos(t), R + (R + o) * sin(t), t] :
    s < e[2] ? [W + o, R + s - e[1], 0] :
    s < e[3] ? let(t = (s - e[2]) / a * 90) [W - R + (R + o) * cos(t), D - R + (R + o) * sin(t), t] :
    s < e[4] ? [W - R - (s - e[3]), D + o, 90] :
    s < e[5] ? let(t = 90 + (s - e[4]) / a * 90) [R + (R + o) * cos(t), D - R + (R + o) * sin(t), t] :
    s < e[6] ? [-o, D - R - (s - e[5]), 180] :
    let(t = 180 + (s - e[6]) / a * 90) [R + (R + o) * cos(t), R + (R + o) * sin(t), t];
module sleeve_striae(o = SLV_W, z0 = STRIA[3], z1 = STRIA[4]) {
    n = floor(per_len(o) / STRIA[0]);
    for (k = [0 : n - 1]) let(q = per_pt((k + 0.5) * per_len(o) / n, o))
        if (q[1] > 0.5 - o && !((q[0] < 1 - o || q[0] > W - 1 + o) && q[1] > POCKET_Y[0] - 2 && q[1] < POCKET_Y[1] + 2))
            translate([q[0] + cos(q[2]) * (STRIA[1] / 2 - STRIA[2]), q[1] + sin(q[2]) * (STRIA[1] / 2 - STRIA[2]), 0])
                difference() {
                    hull() for (z = [z0 + STRIA[1] / 2, z1 - STRIA[1] / 2]) translate([0, 0, z]) sphere(d = STRIA[1], $fn = 16);
                    if (TRAP_ON) trap_zone();
                }
}
module grip_pockets(o = SLV_W) {
    for (x = [-o - 1, W + o - DECO_D]) translate([x, 0, 0]) rotate([90, 0, 90]) linear_extrude(DECO_D + 1)
        translate([POCKET_Y[0], 4]) rrect(POCKET_Y[1] - POCKET_Y[0], TRAY_H - 4 - 4, 10);
}
module sticker_frame() {   // trait gravé de 1,2 mm autour de la zone à décorer (la face du dos est sur le plateau)
    translate([0, D + 1, 0]) rotate([90, 0, 0]) linear_extrude(0.9 + 1)
        translate([STICK[0], STICK[2]]) difference() {
            rrect(STICK[1] - STICK[0], STICK[3] - STICK[2], STICK[4]);
            translate([1.2, 1.2]) rrect(STICK[1] - STICK[0] - 2.4, STICK[3] - STICK[2] - 2.4, STICK[4] - 1.2);
        }
}
/* ---------- Trappe du dos : un capteur Grove plus tard, sans réimprimer la boîte ---------- */
TRAP_ON = false;   // trappe du dos abandonnée le 29 décembre (la boîte s'ouvre par les 4 vis du dessous)
TRAP = [W / 2, 30, 16, 56, 22, 24, 22];   // x centre, ouverture l x h, cache l x h, z centre, écart des vis
TRAP_T = 2;                                 // épaisseur du cache, logé dans une feuillure
module trap_cut() {
    translate([TRAP[0], D + 1, TRAP[5]]) rotate([90, 0, 0]) {
        linear_extrude(1 + TRAP_T) rrect_c(TRAP[3] + 0.4, TRAP[4] + 0.4, 3);
        linear_extrude(WALL + 3) rrect_c(TRAP[1], TRAP[2], 2);
    }
    for (sx = [-1, 1]) translate([TRAP[0] + sx * TRAP[6], D - WALL - 7, TRAP[5]]) rotate([-90, 0, 0]) cylinder(d = 2.5, h = 10, $fn = 24);   // vis M3 x 8 autotaraudeuses
}
module trap_bosses() {
    for (sx = [-1, 1]) translate([TRAP[0] + sx * TRAP[6], D - WALL - 7, TRAP[5]]) rotate([-90, 0, 0]) cylinder(d = 7, h = 7.5, $fn = 32);
}
module trap_zone(g = 0) {   // zone lisse, sans stries
    translate([TRAP[0] - TRAP[3] / 2 - 3 - g, D - 5, TRAP[5] - TRAP[4] / 2 - 3 - g]) cube([TRAP[3] + 6 + 2 * g, 15, TRAP[4] + 6 + 2 * g]);
}
module trap_cover(grove = false) {   // à plat sur le plateau, face extérieure dessous
    difference() {
        linear_extrude(TRAP_T) rrect_c(TRAP[3], TRAP[4], 3);
        for (sx = [-1, 1]) translate([sx * TRAP[6], 0, -1]) { cylinder(d = 3.4, h = 5, $fn = 24); cylinder(d1 = 6.6, d2 = 3.4, h = 1 + 1.6, $fn = 24); }
        if (grove) translate([0, -TRAP[2] / 2 + 2.5, -1]) linear_extrude(5) rrect_c(9, 5, 1.5);   // passage d'un câble Grove
    }
}
// Nervures en croix sous la tablette : elles passent entre les écrous des boutons
// (1 mm de jeu de chaque côté) et la raidissent quand on tape fort.
RIB = [2, 6];   // épaisseur, hauteur
ICON_S = 1.45;  // symboles de 7 mm portés à 10 mm
ICON_H = 0.8;
ICON_DY = 6.5;  // écart vertical entre le symbole de fonction et la forme
module shelf_ribs() {
    z0 = ZS - SHELF_T - RIB[1];
    intersection() {
        union() {
            box_at([W / 2 - RIB[0] / 2, WALL - 0.5, z0], [W / 2 + RIB[0] / 2, SH + 10, ZS - SHELF_T + 0.01]);
            box_at([WALL - 0.5, (BTNS[0][1] + BTNS[2][1]) / 2 - RIB[0] / 2, z0], [W - WALL + 0.5, (BTNS[0][1] + BTNS[2][1]) / 2 + RIB[0] / 2, ZS - SHELF_T + 0.01]);
        }
        inner_solid();
    }
}
module icon(i) {   // 7 mm, trait de 1 mm, sobres
    if (i == 0) {          // Histoire : livre ouvert
        for (s = [-1, 1]) scale([s, 1]) difference() {
            polygon([[0.3, -2.6], [3.6, -2.0], [3.6, 2.8], [0.3, 2.2]]);
            polygon([[1.1, -1.5], [2.8, -1.2], [2.8, 1.9], [1.1, 1.5]]);
        }
    } else if (i == 1) {   // Jeu : dé
        difference() { rrect_c(7, 7, 1.4); rrect_c(5, 5, 0.8); }
        for (p = [[-1.3, -1.3], [0, 0], [1.3, 1.3]]) translate(p) circle(d = 1.1, $fn = 16);
    } else if (i == 2) {   // Créer : crayon
        rotate(45) { translate([-0.8, -3.5]) square([1.6, 5.2]); polygon([[-0.8, 1.9], [0.8, 1.9], [0, 3.6]]); }
    } else {               // Parle : micro
        difference() { translate([0, 0.9]) rrect_c(3.2, 4.8, 1.55); translate([0, 0.9]) rrect_c(1.4, 3.0, 0.65); }
        difference() { circle(r = 2.6); circle(r = 1.8); translate([-3, -0.2]) square([6, 3]); }
        translate([-0.4, -3.6]) square([0.8, 1.2]);
    }
}

module shape(i) {   // formes des réponses : rond, triangle, carré, étoile (7 mm, trait de 1 mm)
    if (i == 0) difference() { circle(d = 7, $fn = 48); circle(d = 5, $fn = 48); }
    else if (i == 1) difference() { tri(7.6); tri(7.6 - 3.4); }
    else if (i == 2) difference() { rrect_c(6.4, 6.4, 0.6); rrect_c(4.4, 4.4, 0.2); }
    else difference() { star_icon(4.2, 1.8); star_icon(2.4, 0.9); }
}
module tri(a) { translate([0, -a * 0.12]) polygon([for (k = [0 : 2]) a / sqrt(3) * [cos(90 + 120 * k), sin(90 + 120 * k)]]); }
module star_icon(ro, ri) { polygon([for (k = [0 : 9]) (k % 2 ? ri : ro) * [cos(90 + 36 * k), sin(90 + 36 * k)]]); }

/* ===== Pièces liées au module (repère module à plat, basculées par mod_tf) ===== */
USB_C = [mY(mean(M5_USBC_Y)), mZ(mean(M5_USBC_Z))];
PWR_C = [mY(mean(M5_PWR_Y)), mZ(mean(M5_PWR_Z))];
function mean(v) = (v[0] + v[1]) / 2;
USB_HOLE = [14, 8];
module usb_tube() {
    translate([WALL - 0.01, USB_C[0], USB_C[1]]) rotate([0, 90, 0])
        linear_extrude(CHAMBER - 0.4) offset(1.2) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
}
module usb_opening() {
    translate([-1, USB_C[0], USB_C[1]]) rotate([0, 90, 0]) linear_extrude(WALL + CHAMBER) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
    translate([-0.01, USB_C[0], USB_C[1]]) rotate([0, 90, 0])
        linear_extrude(1.5, scale = [USB_HOLE[1] / (USB_HOLE[1] + 3), USB_HOLE[0] / (USB_HOLE[0] + 3)])
            rrect_c(USB_HOLE[1] + 3, USB_HOLE[0] + 3, 4);
}
module plunger_guide() { translate([WALL - 0.01, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = 10, h = 9.5); }
module plunger_hole() {
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = 6.6, h = WALL + 12);
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = PWR_CAP + 1, h = 1 + 2);
}
module power_icon_cut() {
    translate([-0.01, PWR_C[0] + 10, PWR_C[1]]) rotate([90, 0, 90]) linear_extrude(0.7) {
        difference() { circle(r = 3.4); circle(r = 2.4); translate([-1.3, 0]) square([2.6, 4]); }
        translate([-0.5, -0.4]) square([1, 4.2]);
    }
}
module module_mount() {   // nervures latérales (le bas du module est tenu par la bride)
    box_at([MX0 - 1.6, WALL - 0.5, FLOOR - 0.01], [MX0 - 0.4, MOD_BACK - 3, MZ0 + 6]);
    box_at([MX0 + M5_W + 0.4, WALL - 0.5, FLOOR - 0.01], [MX0 + M5_W + 1.6, MOD_BACK - 3, MZ0 + 6]);
}
// le son du haut-parleur (face droite du module) ressort par des fentes sur la pente
DUCT = [MX0 + M5_W + 0.4, 80, 19.5, 55.5];   // conduit étroit : la carte est juste à droite
module speaker_duct() {
    box_at([DUCT[1] - 1.5, WALL - 0.5, FLOOR - 0.01], [DUCT[1], DUCT[2], DUCT[3]]);
    box_at([DUCT[0], DUCT[2] - 1.5, FLOOR - 0.01], [DUCT[1], DUCT[2], DUCT[3]]);
    box_at([DUCT[0], WALL - 0.5, DUCT[3] - 1.5], [DUCT[1], DUCT[2], DUCT[3]]);
    box_at([DUCT[0], WALL - 0.5, FLOOR - 0.01], [DUCT[1], DUCT[2], FLOOR + 1.5]);
}
module duct_grille() {
    for (x = [74, 77]) translate([x, -1, 27]) rotate([-90, 0, 0]) linear_extrude(WALL + 2) rotate(90) slot2d(24, 1.6);
}
module mic_slots() {   // à valider : position exacte des micros non relevée
    for (x = [mX(-14), mX(-6), mX(2), mX(10)])
        translate([x, -1, MZ0 + M5_W + 1.1]) rotate([-90, 0, 0]) linear_extrude(WALL + 2) slot2d(5, 1.2);
}
module screen_window() {
    translate([MXc, -1, MZc]) rotate([-90, 0, 0]) linear_extrude(WALL + 2) rrect_c(M5_GLASS, M5_GLASS, 2.5);
    translate([MXc, -0.01, MZc]) rotate([-90, 0, 0])
        linear_extrude(1.2, scale = M5_GLASS / (M5_GLASS + 2.4)) rrect_c(M5_GLASS + 2.4, M5_GLASS + 2.4, 3.5);
}
// bride : plaque derrière la DinBase, vissée dans 2 blocs (à gauche contre la paroi,
// derrière les prises ; à droite contre le conduit du haut-parleur). Un talon passe sous
// le bord bas de la DinBase et l'empêche de glisser le long de la pente.
CLAMP_L = [MX0 - 3 - 4, 45];          // (x, z) des vis, repère module à plat
CLAMP_R = [(DUCT[0] + DUCT[1]) / 2, 27];
CLAMP_Y = MOD_BACK + FOAM;            // 36
module clamp_bosses() {
    box_at([WALL - 0.5, 20, 38], [MX0 - 2, CLAMP_Y - 0.2, 52]);
    box_at([DUCT[0] + 0.01, DUCT[2] - 0.5, 20], [DUCT[1], CLAMP_Y - 0.2, 34]);
}
module clamp_holes() {
    for (p = [CLAMP_L, CLAMP_R]) translate([p[0], CLAMP_Y - INSERT_L, p[1]]) rotate([-90, 0, 0]) cylinder(d = INSERT_D, h = INSERT_L + 1);
}
module clamp() {
    difference() {
        union() {
            hull() {
                box_at([CLAMP_L[0] - 5, CLAMP_Y, CLAMP_L[1] - 6], [CLAMP_L[0] + 5, CLAMP_Y + 4, CLAMP_L[1] + 6]);
                box_at([CLAMP_R[0] - 5, CLAMP_Y, CLAMP_R[1] - 6], [CLAMP_R[0] + 5, CLAMP_Y + 4, CLAMP_R[1] + 6]);
            }
            box_at([MX0 + 9, CLAMP_Y, MZ0 - 4], [MX0 + 31, CLAMP_Y + 4, 40]);   // descend jusqu'au talon
            box_at([MX0 + 9, 22, MZ0 - 4], [MX0 + 31, CLAMP_Y + 4, MZ0 - 0.2]); // talon sous la DinBase
        }
        for (p = [CLAMP_L, CLAMP_R]) translate([p[0], CLAMP_Y - 1, p[1]]) rotate([-90, 0, 0]) cylinder(d = M3_CLR, h = 10);
    }
}
// Gros bouton marche : chapeau de 12 mm qui dépasse de 1 mm, tige glissée par l'extérieur,
// pointe à 0,5 mm du bouton de la CoreS3. Imperdable : la fourchette (pwr_clip) se clipse
// dans la gorge de la tige, à l'intérieur ; on ne la démonte qu'en ouvrant la boîte.
PWR_CAP = 12;
PWR_GROOVE = [12.6, 14.4];
PWR_CLIP_T = 1.6;
module plunger() {
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) difference() {
        union() {
            cylinder(d = PWR_CAP, h = 2.2);
            cylinder(d = 6.0, h = PWR_GROOVE[0] + 1);
            translate([0, 0, PWR_GROOVE[0] + 1]) cylinder(d = 3.6, h = PWR_GROOVE[1] - PWR_GROOVE[0]);
            translate([0, 0, PWR_GROOVE[1] + 1]) cylinder(d = 6.0, h = 0.6);
            translate([0, 0, PWR_GROOVE[1] + 1.6]) cylinder(d = 3.5, h = MX0 - 0.5 - PWR_GROOVE[1] - 0.6);
        }
        translate([0, 0, -0.01]) linear_extrude(0.5) {
            difference() { circle(r = 3.4); circle(r = 2.5); translate([-1.2, 0]) square([2.4, 4]); }
            translate([-0.45, -0.3]) square([0.9, 4.0]);
        }
    }
}
module pwr_clip() {
    translate([PWR_GROOVE[0] + 0.1, PWR_C[0], PWR_C[1]]) rotate([90, 0, 90]) linear_extrude(PWR_CLIP_T)
        difference() {
            translate([-5, -3.2]) rrect(10, 9.2, 1.5);
            translate([-1.6, -4]) square([3.2, 4]);
            circle(d = 3.7, $fn = 32);
            polygon([[-2.6, -3.3], [2.6, -3.3], [1.6, -2.3], [-1.6, -2.3]]);
        }
}

/* ================= Frise de thème (devant le socle) ================= */
module plate_section(clr) {
    w0 = PLATE[1] - PLATE[0] - 2 * clr;
    polygon([[-w0 / 2 - PLATE_UC, PLATE_D - clr], [w0 / 2 + PLATE_UC, PLATE_D - clr], [w0 / 2, 0], [-w0 / 2, 0]]);
}
module plate_pocket(clr) {
    translate([(PLATE[0] + PLATE[1]) / 2, -0.01, PLATE[2] + clr]) linear_extrude(TRAY_H + 1) plate_section(clr);
}
module theme_plate() {
    h = TRAY_H - PLATE[2] - 0.3;
    w = PLATE[1] - PLATE[0] - 2 * FIT;
    cx = (PLATE[0] + PLATE[1]) / 2;
    translate([cx, 0, PLATE[2] + FIT]) {
        linear_extrude(h) plate_section(FIT);
        if (THEME != "vierge")
            translate([0, 0.01, h / 2]) rotate([90, 0, 0]) linear_extrude(RELIEF + 0.01)
                intersection() {
                    square([w - 4, h - 3], center = true);
                    for (i = [-1 : 1]) translate([i * 31, 0]) scale(0.52) mirror([i == 0 ? 0 : (i < 0 ? 1 : 0), 0]) motif(THEME);
                }
    }
}
module star(r, n = 5, ri = 0.45) {
    polygon([for (i = [0 : 2 * n - 1]) let(a = 90 + i * 180 / n, rr = i % 2 == 0 ? r : r * ri) [rr * cos(a), rr * sin(a)]]);
}
module motif(t) {   // dessins originaux, environ 46 x 52 mm (réduits à 52 % dans la frise)
    if (t == "sobre") for (i = [-4 : 4]) translate([0, i * 7.5]) rotate(30) square([80, 2.2], center = true);
    else if (t == "licorne") {
        difference() {
            union() {
                polygon([[-12, -26], [-6, -4], [-4, 6], [0, 12], [6, 13], [11, 10], [17, 2], [19, -3], [16, -6], [10, -5], [5, -6], [2, -12], [4, -26]]);
                translate([17.5, -1.5]) circle(r = 3.2);
                polygon([[2, 12], [4, 19], [7, 12.5]]);
                polygon([[6.5, 13], [14, 30], [9.8, 11.5]]);
            }
            translate([9, 5]) circle(r = 1.4);
            for (i = [0 : 3]) translate([7.3 + i * 1.6, 15 + i * 3.6]) rotate(-24) square([5, 0.6], center = true);
            translate([16, -1.5]) circle(r = 0.8);
        }
        for (p = [[-4, 12, 4.5], [-9, 6, 4.2], [-12, -1, 4], [-14, -9, 3.8], [-15, -17, 3.5]])
            translate([p[0], p[1]]) difference() { circle(r = p[2]); translate([3.2, 0]) circle(r = p[2]); }
        translate([-14, 22]) star(4); translate([17, 20]) star(2.5); translate([-17, -24]) star(2.2);
    } else if (t == "etoiles") {
        translate([-10, 10]) star(9); translate([12, -4]) star(6); translate([-8, -14]) star(4);
        translate([14, 16]) star(3); translate([2, 22]) star(2.2);
        translate([12, -20]) difference() { circle(r = 7); translate([3.5, 2.5]) circle(r = 6.2); }
    } else if (t == "feuilles") {
        for (i = [0 : 4]) translate([0, -21 + i * 9.5]) rotate(i % 2 == 0 ? 35 : 145) translate([8.5, 0]) scale([1, 0.42]) circle(r = 8.5);
        translate([-0.6, -26]) square([1.2, 50]);
    }
}

/* Cartes : rangées à part, dans des mini trousses (une par famille). Rien sur la boîte. */

/* ================= Pare-chocs TPU (dessous) ================= */
SOCK_T = 2; SOCK_H = 9; SOCK_LIP = 7;
// tiroir = true : sous le socle-tiroir, le rebord avant est arasé pour laisser sortir le tiroir
module bumper(tiroir = false) {
    translate([0, 0, -SOCK_T]) difference() {
        linear_extrude(SOCK_H) offset(SOCK_T) outline();
        translate([0, 0, SOCK_T]) linear_extrude(SOCK_H) offset(0.1) outline();
        translate([0, 0, -1]) linear_extrude(SOCK_T + 2) outline(SOCK_LIP);
        for (p = POSTS) translate([p[0], p[1], -1]) cylinder(d = 8, h = SOCK_T + 2);   // accès aux vis
        if (tiroir) translate([-SOCK_T - 1, -SOCK_T - 1, SOCK_T]) cube([W + 2 * SOCK_T + 2, DR_FRONT + SOCK_T + 1.5, SOCK_H]);
    }
}

/* ================= Coque souple (option) ================= */
// TPU souple (85A de préférence) enfilé sur le socle, coins renforcés, lèvre sous le fond.
// Remplace le pare-chocs. Le liseré et le capot restent dégagés.
SLV_T = 2; SLV_W = 3; SLV_LIP = 7; SLV_WIN = [10, 36];   // fond 2 mm, paroi 3 mm, fenêtre de la frise (z bas, z haut) ;
// fond 2 mm, paroi 3 mm (stries de 0,9 mm) ; W + 6 = 179 mm : tient sur un plateau de 180
// Maintien de la housse : un bourrelet intérieur en haut de la housse s'enclenche dans une rainure
// faite tout autour du socle, juste sous le liseré (sauf devant la frise). La lèvre tient le bas.
SNAP_ON = false;             // housse abandonnée (29 décembre) : pas de rainures sur le socle
STRIA_SOCLE = [10, 36];      // stries du socle : au-dessus du pare-chocs, sous le liseré
/* ---------- Bumps : 4 tampons TPU clipsés dans le socle, près des coins ---------- */
// Chaque tampon passe par une fente de la paroi : sa tige fendue en flèche s'écarte derrière la paroi
// (posé de l'extérieur, d'un coup de pouce ; on ne peut l'enlever qu'en pinçant la flèche de l'intérieur).
BUMP = [16, 22, 2.5, 22];          // largeur, hauteur, saillie, z du centre
BUMP_SLOT = [4.2, 12.4];           // fente dans la paroi (largeur, hauteur)
BUMPS = [];   // abandonnés le 29 décembre (le pare-chocs suffit) ; ex. [[0, 30, 180], [W, 30, 0], [34, D, 90], [W - 36, D, 90]]
module bump_tf(b) { translate([b[0], b[1], BUMP[3]]) rotate(b[2]) translate([0.05, 0, 0]) children(); }   // x local = vers l'extérieur
module bump_slot() { translate([-WALL - 1, -BUMP_SLOT[0] / 2, -BUMP_SLOT[1] / 2]) cube([WALL + 2, BUMP_SLOT[0], BUMP_SLOT[1]]); }
module bump_zones() { for (b = BUMPS) bump_tf(b) translate([-5, -BUMP[0] / 2 - 3, -BUMP[1] / 2 - 3]) cube([10, BUMP[0] + 6, BUMP[1] + 6]); }
module bump() {   // repère local : face de la paroi en x = 0, extérieur vers +x
    hull() {
        translate([0, 0, 0]) cube([0.01, BUMP[0], BUMP[1]], center = true);
        translate([BUMP[2], 0, 0]) cube([0.01, BUMP[0] - 4, BUMP[1] - 4], center = true);   // flancs à 39° : imprimable face extérieure sur le plateau
    }
    difference() {
        union() {
            translate([-WALL - 0.25, -(BUMP_SLOT[0] - 0.3) / 2, -(BUMP_SLOT[1] - 0.4) / 2]) cube([WALL + 0.26, BUMP_SLOT[0] - 0.3, BUMP_SLOT[1] - 0.4]);
            // flèche : dos plat contre la face intérieure, pointe à 4 mm
            translate([0, 0, -(BUMP_SLOT[1] - 0.4) / 2]) linear_extrude(BUMP_SLOT[1] - 0.4)
                polygon([[-WALL - 0.2, -3.4], [-WALL - 0.2, 3.4], [-WALL - 4, 1], [-WALL - 4, -1]]);
        }
        translate([-WALL - 5, -0.5, -10]) cube([WALL + 4, 1, 20]);   // fente : les deux moitiés se pincent pour passer
    }
}
SNAP_Z = 37.3;               // milieu de la rainure du haut
SNAP_Z2 = 10.5;              // rainure du bas (housse du socle-tiroir, sans lèvre)
SNAP = [0.8, 1.0, 2.2];      // saillie du bourrelet, hauteur du bourrelet, hauteur de la rainure
module snap_skip() { translate([PLATE[0] - 4, -10, 0]) cube([PLATE[1] - PLATE[0] + 8, 14, TRAY_H + 5]); }
module snap_groove(zc = SNAP_Z) {   // dans le socle : creux de 1 mm, haut chanfreiné (imprimable sans support)
    difference() {
        for (k = [0 : 4]) let(z = zc - SNAP[2] / 2 + k * SNAP[2] / 5, i = k < 3 ? 1.0 : 1.0 - (k - 2) * 0.33)
            translate([0, 0, z]) linear_extrude(SNAP[2] / 5 + 0.01) ring2d(-1, i);
        snap_skip();
    }
}
module snap_bead(zc = SNAP_Z) {     // dans la housse : bourrelet de 0,8 mm, arrondi en haut et en bas
    difference() {
        for (k = [0 : 2]) let(z = zc - SNAP[1] / 2 - 0.3 + k * (SNAP[1] + 0.6) / 3, i = k == 1 ? SNAP[0] - 0.2 : 0.3)
            translate([0, 0, z]) linear_extrude((SNAP[1] + 0.6) / 3 + 0.01) difference() { offset(0.3) outline(); outline(i); }
        snap_skip();
    }
}

// long = true : housse longue qui descend aussi sur le socle-tiroir (lèvre sous le socle-tiroir),
// ouverte devant le tiroir et sa prise, avec une fenêtre sur chaque pince et sur chaque passant de sangle
// nolip = true : housse du socle seul, pour la boîte posée sur le socle-tiroir : pas de lèvre,
// tenue par deux bourrelets (haut et bas) ; on retire le socle-tiroir sans l'enlever
module sleeve(long = false, nolip = false) {
    z0 = long ? -PL_H : 0;
    zb = nolip ? 0 : z0 - SLV_T;
    difference() {
        union() {
            difference() {
                translate([0, 0, zb]) linear_extrude(TRAY_H - zb) offset(SLV_W) outline();
                translate([0, 0, z0 - (nolip ? 1 : 0)]) linear_extrude(TRAY_H - z0 + 2) offset(0.2) outline();
            }
            if (SNAP_ON) { snap_bead(); if (nolip) snap_bead(SNAP_Z2); }
        }
        if (!nolip) translate([0, 0, z0 - SLV_T - 1]) linear_extrude(SLV_T + 2) outline(SLV_LIP);
        // fenêtres des pinces du socle-tiroir (on appuie dessus pour déclipser)
        if (nolip) for (sx = [0, 1]) mirror_x(sx) translate([-SLV_W - 1, CLIP[0] - CLIP[1] / 2 - 1, -1]) cube([SLV_W + 1.5, CLIP[1] + 2, CLIP[3] + 4]);
        side_grips(0);
        // dégagement intérieur devant la plaque (son relief dépasse de 0,8 mm)
        translate([PLATE[0] - 1, -1.2, PLATE[2] - 1]) cube([PLATE[1] - PLATE[0] + 2, 2, TRAY_H]);
        // fenêtre de la frise : bandes continues dessous et dessus, la housse fait le tour complet
        translate([(PLATE[0] + PLATE[1]) / 2, 10, (SLV_WIN[0] + SLV_WIN[1]) / 2]) rotate([90, 0, 0]) linear_extrude(20)
            rrect_c(PLATE[1] - PLATE[0] - 2, SLV_WIN[1] - SLV_WIN[0], 4);
        difference() {
            sleeve_striae(z0 = long ? z0 + 3 : STRIA[3]);
            if (long) for (sx = [0, 1]) mirror_x(sx) translate([-SLV_W - 2, CLIP[0] - CLIP[1] / 2 - 4, -50]) cube([SLV_W + 2, CLIP[1] + 8, 100]);
        }
        grip_pockets();
        // fenêtre du cache de la trappe : les 2 vis restent accessibles
        translate([TRAP[0], D + 10, TRAP[5]]) rotate([90, 0, 0]) linear_extrude(12) rrect_c(TRAP[3] + 1, TRAP[4] + 1, 3.5);
        if (long) translate([0, 0, -PL_H]) {
            // façade du tiroir et prise
            // 1,5 mm de marge au-dessus et au-dessous du tiroir : le TPU ne touche jamais le tiroir
            translate([-SLV_W - 1, -SLV_W - 1, 0.4]) cube([W + 2 * SLV_W + 2, DR_FRONT + 1.5 + SLV_W + 1, PL_H - PL_TOP + 1.5 - 0.4]);
            intersection() { dr_pull(2); translate([0, -20, 0]) cube([W, 40, PL_H + 4]); }   // prise, avec 2 mm de marge
            // pinces : visibles et accessibles pour déclipser
            for (sx = [0, 1]) mirror_x(sx) translate([-SLV_W - 1, CLIP[0] - CLIP[1] / 2 - 1, PL_H - CLIP[2] - 5])
                cube([SLV_W + 3.5, CLIP[1] + 2, CLIP[2] + CLIP[3] + 6]);
            // gorge intérieure au-dessus de chaque pince : la pince y glisse quand on enfile la housse par le haut
            for (sx = [0, 1]) mirror_x(sx) translate([-2.2, CLIP[0] - CLIP[1] / 2 - 1, PL_H]) cube([2.3, CLIP[1] + 2, TRAY_H + 1]);
            // entrées des sangles
            for (sx = [0, 1]) mirror_x(sx) translate([-SLV_W - 1, (STRAP[0] + STRAP[1]) / 2 - STRAP[2] / 2 - 0.5, 7.5]) cube([SLV_W + 2, STRAP[2] + 1, 5]);
        }
    }
}


/* ================= Socle-tiroir à cartes (option) ================= */
// Se clipse sous la boîte (deux pinces latérales dans une rainure du socle) et se retire pour les trajets.
// Tiroir de 3 compartiments : les cartes NTAG215 sont couchées à plat, une douzaine par pile.
// Le pare-chocs se met alors sous le socle-tiroir ; la coque souple ne s'utilise pas avec lui.
// Deux passants de sangle à scratch (25 mm) à l'arrière des flancs : pour serrer la boîte sur une tablette de voiture.
CARD_SZ  = [54, 85.6];                 // carte ISO, petit côté en travers
PL_SCREWS = [[W / 2 - 30, 156], [W / 2 + 30, 156]];   // 2 vis M3 x 8 par-dessous, derrière le tiroir (inserts dans le fond du socle)
// crochets fixes à l'avant des flancs : on pose le socle-tiroir PL_HOOK[3] mm en avant, on le soulève,
// on le pousse vers l'arrière (les doigts passent sous le rebord du socle), puis on visse à l'arrière.
PL_HOOK = [26, 8, 3, 3.5];   // y du crochet, longueur de la tige, longueur du doigt, course de montage
PL_H     = 18;                         // hauteur du socle-tiroir
PL_WALL  = 2;  PL_FLOOR = 1.6;  PL_TOP = 0;   // ouvert en haut : le fond du socle sert de plafond (pas de pont à imprimer)
DR_RAIL  = [2, 0.4];                   // patins de glissement sur le fond : largeur, hauteur
DR_B     = 2.8;                        // fond du tiroir : garde 1,2 mm au-dessus de la rainure du verrou
// verrou « soulève et tire » : une butée sur le fond du socle-tiroir, au milieu, juste derrière l'avant ;
// tiroir fermé, elle est dans une poche du fond du tiroir, devant une barrette. Pour ouvrir,
// on soulève la façade de 1,5 mm (les doigts dans l'encoche le font tout seuls) et on tire.
LATCH    = [8, 5.4, 8.6, 1.8];         // largeur, y début de rampe, y face d'arrêt, hauteur au-dessus du fond
LATCH_CH = 11;                         // largeur de la rainure et de la poche dans le fond du tiroir
DR_OPEN  = 70;                         // ouverture tenue par le second cran (butée douce)
DR_Z     = [PL_FLOOR + DR_RAIL[1], PL_H - 2];   // bas et haut du tiroir (2 mm sous le socle : de quoi soulever)
DR_T     = 1.2;                        // parois du tiroir
DR_FRONT = 20;                         // façade : suit l'arrondi de la boîte jusqu'ici
DR_X     = [PL_WALL + 0.5, W - PL_WALL - 0.5];
DR_N     = 3;
DR_CELL  = (DR_X[1] - DR_X[0] - 2 * DR_T - (DR_N - 1) * DR_T) / DR_N;   // ≈ 54,6 mm
DR_Y1    = DR_FRONT + CARD_SZ[1] + 1.4 + DR_T;                         // fond du tiroir
DR_MID   = (DR_Z[0] + DR_Z[1]) / 2;
ELA_W    = 7;  ELA_Z = 6;                // fente d'élastique : largeur, hauteur de son fond au-dessus du fond des cases
PAD_BOSS = 3;                          // profondeur des logements de patins sur le dessus
CLIP     = [70, 24, 10, 8];            // y, largeur, longueur sous le dessus, longueur au-dessus
GROOVE_Z = [4, 6];                     // rainure des pinces dans les flancs du socle
STRAP    = [114, 144, 26];             // y0, y1 du bloc, largeur de sangle (passant 26 x 4)

module groove_cuts() {   // dans le socle : rainures où s'accrochent les pinces
    for (x = [-1, W - 1]) translate([x, CLIP[0] - CLIP[1] / 2 - 1, GROOVE_Z[0]]) cube([2, CLIP[1] + 2, GROOVE_Z[1] - GROOVE_Z[0]]);
}
module plinth_outline() { outline(); }
module plinth() {
    difference() {
        union() {
            difference() {
                linear_extrude(PL_H) plinth_outline();
                translate([0, 0, PL_FLOOR]) linear_extrude(PL_H) outline(PL_WALL);
                // ouverture du tiroir, devant
                translate([0, -1, PL_FLOOR]) cube([W, DR_FRONT + 1.5, PL_H]);
            }
            // patins de glissement sous les parois et cloisons du tiroir
            for (i = [0 : DR_N]) translate([DR_X[0] + DR_T / 2 + i * (DR_CELL + DR_T) - DR_RAIL[0] / 2, 12, PL_FLOOR - 0.01])
                cube([DR_RAIL[0], DR_Y1 - 13, DR_RAIL[1] + 0.01]);
            latch_stop();
            // logements des patins de la boîte, portés par des bossages sous le dessus
            // (devant, au-dessus du tiroir, le logement traverse simplement le dessus)
            for (p = [PADS[2], PADS[3]]) translate([p[0], p[1], 0]) cylinder(d = PAD[0] + 5, h = PL_H);   // colonnes porteuses, derrière le tiroir
            // blocs des passants de sangle
            for (sx = [0, 1]) mirror_x(sx) translate([0, STRAP[0], 0]) intersection() {
                cube([14, STRAP[1] - STRAP[0], PL_H]);
                translate([0, -STRAP[0], 0]) linear_extrude(PL_H) plinth_outline();
            }
            for (p = PL_SCREWS) translate([p[0], p[1], 0]) cylinder(d = 11, h = PL_H);   // colonnes des vis
            for (sx = [0, 1]) mirror_x(sx) pl_hook();
        }
        for (p = PADS) translate([p[0], p[1], PL_H - PAD_BOSS]) cylinder(d = PAD[0] + 0.6, h = PAD_BOSS + 1);
        // passants : la sangle entre par le flanc et ressort par-dessous
        for (sx = [0, 1]) mirror_x(sx) {
            yc = (STRAP[0] + STRAP[1]) / 2;
            translate([-1, yc - STRAP[2] / 2, 8]) cube([13, STRAP[2], 4]);
            translate([8, yc - STRAP[2] / 2, -1]) cube([4, STRAP[2], 13]);
        }
        // allègement du fond (air des aérations du socle)
        translate([30, DR_Y1 + 6, -1]) linear_extrude(PL_FLOOR + 2) rrect(W - 60, 26, 6);
        for (p = PADS) translate([p[0], p[1], -1]) cylinder(d = PAD[0], h = PAD[1] + 1);   // mêmes patins que sous le socle
        // vis : passage de 3,4 mm et lamage par-dessous (tête noyée, 3 mm de colonne serrés)
        for (p = PL_SCREWS) translate([p[0], p[1], -1]) { cylinder(d = M3_CLR, h = PL_H + 2); cylinder(d = 6.6, h = 1 + PL_H - 3); }
        // creux des crans du tiroir (tiroir fermé)
        for (x = [PL_WALL - 0.8, W - PL_WALL], dy = [0, DR_OPEN]) translate([x, DR_Y1 - 12.5 - dy, DR_MID - 2]) cube([0.8, 4, 4]);   // fermé, puis ouvert
    }
}
module latch_stop() {   // profil en y-z : rampe côté avant, face d'arrêt verticale côté arrière
    translate([W / 2 - LATCH[0] / 2, 0, PL_FLOOR - 0.01]) rotate([90, 0, 90]) linear_extrude(LATCH[0])
        polygon([[LATCH[1], 0], [LATCH[2] - 1, LATCH[3]], [LATCH[2], LATCH[3]], [LATCH[2], 0]]);
}
module latch_cuts() {   // dans le fond du tiroir : poche, barrette (laissée pleine), rainure jusqu'au dos
    hc = PL_FLOOR + LATCH[3] + 0.2 - DR_Z[0] + 1;   // creux : 0,2 mm au-dessus de la butée
    translate([W / 2 - LATCH_CH / 2, LATCH[1] - 1.6, DR_Z[0] - 1]) cube([LATCH_CH, LATCH[2] - LATCH[1] + 2, hc]);
    translate([W / 2 - LATCH_CH / 2, LATCH[2] + 0.4 + 3.6, DR_Z[0] - 1]) cube([LATCH_CH, DR_Y1, hc]);
    // chanfrein de la barrette côté arrière : la butée la franchit en fermant
    translate([W / 2 - LATCH_CH / 2, LATCH[2] + 4, DR_Z[0]]) rotate([-45, 0, 0]) translate([0, -1.3, -1.3]) cube([LATCH_CH, 2.6, 2.6]);
}
module pl_hook() {   // flanc gauche, sur la paroi ; la peau extérieure du socle (1 mm) reste intacte
    translate([1.2, PL_HOOK[0], PL_H - 0.01]) {
        cube([1.2, PL_HOOK[1], 2.91]);                                                 // tige
        translate([0, PL_HOOK[1] - 0.01, 1.6]) cube([1.2, PL_HOOK[2] + 0.01, 1.31]);   // doigt vers l'arrière
    }
}
module pl_hook_cut() {   // dans la paroi du socle : entrée, puis logement du doigt sous un rebord de 1,5 mm
    y0 = PL_HOOK[0] - PL_HOOK[3] - 0.3;
    translate([1.0, y0, -1]) cube([1.6, PL_HOOK[3] + PL_HOOK[1] + 0.6, 4]);
    translate([1.0, y0, 1.5]) cube([1.6, PL_HOOK[3] + PL_HOOK[1] + PL_HOOK[2] + 0.6, 1.6]);
}
module mirror_x(m) { if (m == 1) translate([W, 0, 0]) mirror([1, 0, 0]) children(); else children(); }
module clip_tab() {   // pince souple à l'extérieur du flanc gauche, crochet vers l'intérieur
    y0 = CLIP[0] - CLIP[1] / 2;
    translate([0, y0, 0]) {
        translate([-2, 0, PL_H - CLIP[2] - 4]) cube([2.01, CLIP[1], 4]);                  // racine
        translate([-2, 0, PL_H - CLIP[2]]) cube([1.6, CLIP[1], CLIP[2] + CLIP[3]]);       // lame, 0,4 mm du flanc
        // crochet : entre dans la rainure, pente au-dessus pour s'enclencher en posant la boîte
        translate([0, 0, PL_H + GROOVE_Z[0] + 0.2]) rotate([90, 0, 0]) translate([0, 0, -CLIP[1]])
            linear_extrude(CLIP[1]) polygon([[-0.5, 0], [0.8, 0], [0.8, 0.3], [0, GROOVE_Z[1] - GROOVE_Z[0] - 0.4], [-0.5, GROOVE_Z[1] - GROOVE_Z[0] - 0.4]]);
    }
}
// prise du tiroir : une encoche au milieu de la façade, au-dessus du pare-chocs et ouverte vers le haut
// (le dessus du socle-tiroir est échancré au même endroit) : 10 mm de haut pour les doigts, aucun plafond à imprimer.
PULL = [60, 7.5, 7];   // largeur, z du bas (repère du socle-tiroir), profondeur depuis la façade
module dr_pull(g = 0) {
    translate([W / 2 - PULL[0] / 2 - g, -5, PULL[1] - g]) cube([PULL[0] + 2 * g, 5.3 + PULL[2] + g, 20]);
}
module drawer() {
    difference() {
        union() {
            // façade : la forme de la boîte entre l'avant et DR_FRONT
            translate([0, 0, DR_Z[0]]) linear_extrude(DR_Z[1] - DR_Z[0]) intersection() {
                offset(-0.3) outline();
                translate([-1, -1]) square([W + 2, DR_FRONT + 1]);
            }
            translate([DR_X[0], DR_FRONT - 0.01, DR_Z[0]]) cube([DR_X[1] - DR_X[0], DR_Y1 - DR_FRONT, DR_Z[1] - DR_Z[0]]);
        }
        // creux de la façade (allègement), fermé, sauf autour de la prise
        difference() {
            translate([0, 0, DR_Z[0] + DR_B]) linear_extrude(DR_Z[1] - DR_Z[0] - DR_B - DR_T) intersection() {
                offset(-0.3 - DR_T) outline();
                translate([-1, -1]) square([W + 2, DR_FRONT - DR_T + 1]);
            }
            dr_pull(DR_T);
        }
        dr_pull(0);
        latch_cuts();
        // compartiments
        for (i = [0 : DR_N - 1]) let(x0 = DR_X[0] + DR_T + i * (DR_CELL + DR_T)) {
            translate([x0, DR_FRONT, DR_Z[0] + DR_B]) cube([DR_CELL, CARD_SZ[1] + 1.4, 20]);
            translate([x0 + DR_CELL / 2, DR_FRONT + (CARD_SZ[1] + 1.4) / 2, DR_Z[0] - 1]) cylinder(d = 22, h = DR_B + 2);   // pousser la pile par-dessous
        }
        // élastique plat (6 mm) par compartiment, de l'avant vers l'arrière :
        // nœud derrière le fond du tiroir, et devant un nœud qui se loge dans une poche de la façade
        for (i = [0 : DR_N - 1]) let(xc = DR_X[0] + DR_T + i * (DR_CELL + DR_T) + DR_CELL / 2) {
            translate([xc - ELA_W / 2, DR_Y1 - DR_T - 1, DR_Z[0] + DR_B + ELA_Z]) cube([ELA_W, DR_T + 2, 20]);
            translate([xc - ELA_W / 2, DR_FRONT - DR_T - 0.01, DR_Z[0] + DR_B + ELA_Z]) cube([ELA_W, DR_T + 0.02, 20]);
            translate([xc - 6, DR_FRONT - DR_T - 6, DR_Z[0] + DR_B + ELA_Z - 2]) cube([12, 6, 20]);
        }
        // languettes souples des crans, dans les flancs du tiroir
        for (x = [DR_X[0] - 1, DR_X[1] - DR_T - 1]) translate([x, DR_Y1 - 32, 0]) {
            translate([0, 0, DR_MID + 3]) cube([DR_T + 2, 24, 0.6]);
            translate([0, 0, DR_MID - 3.6]) cube([DR_T + 2, 24, 0.6]);
            translate([0, 23.4, DR_MID - 3.6]) cube([DR_T + 2, 0.6, 7.2]);
        }
    }
    // crans : deux petites bosses qui retiennent le tiroir fermé
    for (x = [DR_X[0] - 0.6, DR_X[1]]) translate([x, DR_Y1 - 12, DR_MID - 1.5]) cube([0.6, 3, 3]);
}

/* ================= Essai du tiroir (environ 1 h 15, 35 g) ================= */
// Le milieu du socle-tiroir et la case du milieu du tiroir, en vrai : patins, verrou, jeu de 0,5 mm.
// Poser un livre à plat sur le cadre pour faire le plafond (le fond du socle), puis essayer.
ET_X = [DR_X[0] + DR_CELL + DR_T - 0.5, DR_X[0] + 2 * DR_CELL + 3 * DR_T + 0.5];   // intérieur du cadre
ET_D = 52;
module essai_tiroir_cadre() {
    intersection() { plinth(); translate([ET_X[0], 0, -1]) cube([ET_X[1] - ET_X[0], ET_D, PL_FLOOR + 3]); }
    for (x = [ET_X[0] - 2, ET_X[1]]) translate([x, 0, 0]) cube([2, ET_D + 2, PL_H]);
    translate([ET_X[0] - 2, ET_D, 0]) cube([ET_X[1] - ET_X[0] + 4, 2, PL_H]);
}
module essai_tiroir_tiroir() {
    difference() {
        union() {
            intersection() { drawer(); translate([ET_X[0] + 0.5, -1, 0]) cube([ET_X[1] - ET_X[0] - 1, ET_D - 3, PL_H]); }
            translate([ET_X[0] + 0.5, ET_D - 4.2, DR_Z[0]]) cube([ET_X[1] - ET_X[0] - 1, 1.2, DR_Z[1] - DR_Z[0]]);
        }
        latch_cuts();
    }
}

/* ================= Pièce d'essai (25 min) ================= */
// trou de bouton 30 mm dans 3 mm, tunnel USB-C, et une plaquette de 3,8 mm (capot 3 + fond de
// la façade 0,8) : poser une carte dessus, le RFID2 dessous, et vérifier que la carte est lue.
module test_coupon() {
    difference() {
        union() {
            cube([70, 44, SHELF_T]);
            translate([52, 0, 0]) cube([18, 17, 12]);
        }
        translate([22, 22, -1]) cylinder(d = BTN_HOLE, h = SHELF_T + 2, $fn = 96);
        translate([51, 8.5, 6.5]) rotate([0, 90, 0]) linear_extrude(20) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
    }
    // plaquette RFID : épaisseur réelle devant l'antenne, avec un rebord de 1 mm pour caler la carte
    translate([0, 48, 0]) difference() {
        cube([70, 34, WALL + FAC_T - CARD_DEPTH + 1]);
        translate([3, 3, WALL + FAC_T - CARD_DEPTH]) cube([64, 40, 2]);
    }
}

/* ================= Morceau de capot (essai, environ 2 h) ================= */
// La pente seule, avec ce qu'elle porte dessous (nervures du module, bride, conduit du
// haut-parleur, équerres du RFID2), coupée à 40 mm sous sa face. Imprimée face extérieure
// sur le plateau : les ergots et le rebord du lutrin, qui dépassent dehors, sont retirés.
// On y glisse la vraie CoreS3, on visse la bride, on pose la façade et une carte.
module capot_section() {
    difference() {
        intersection() { capot(); slope_frame() translate([-1, 0, -40]) cube([W - 8, SLOPE_L, 40]); }
        for (p = POSTS) translate([p[0], p[1], 0]) cylinder(r = 5.5, h = ZT);   // bouts de bossages isolés
        shelf_ribs();
    }
}

/* ================= Références ================= */
module m5_module_ref() {
    mod_tf() multmatrix([[1, 0, 0, MXc], [0, -1, 0, WALL + M5_Y_FRONT], [0, 0, -1, MZc], [0, 0, 0, 1]]) {
        color("silver") import("ref/cores3_top.stl");
        color("tan") import("ref/dinbase.stl");
    }
}
module units_ref() {   // encombrements pour le vérificateur
    slope_frame() translate([RFID_C[0] - RFID2_DIM[0] / 2, RFID_C[1] - RFID2_DIM[1] / 2, -WALL - RFID2_DIM[2] - 0.05]) cube(RFID2_DIM);
    translate([HUB_POS[0] + 0.2, HUB_POS[1], FLOOR + 0.05]) cube([HUB_DIM[2], HUB_DIM[0], HUB_DIM[1]]);
    translate([PBHUB_POS[0] - 0.2 - PBHUB_DIM[2], PBHUB_POS[1], FLOOR + 0.05]) cube([PBHUB_DIM[2], PBHUB_DIM[0], PBHUB_DIM[1]]);
    for (b = BTNS) {
        translate([b[0], b[1], ZS - SHELF_T - BTN_DEPTH]) cylinder(d = 26, h = BTN_DEPTH);
        translate([b[0], b[1], ZS - SHELF_T - 6]) cylinder(d = BTN_NUT, h = 6 - 0.05);
    }
    translate([W - WALL - 2.05, SPK_POS[0], SPK_POS[1]]) rotate([0, -90, 0]) cylinder(d = SPK_D, h = 16);
}

module assembly() {
    color("#f3efe8") socle();
    color("#efe9dc", 0.6) diffuser();
    color("#f3efe8") capot();
    color("#2f3337") bumper();
    color("#c9b6e4") theme_plate();
    mod_tf() { color("#777") clamp(); color("#c8553d") plunger(); color("#777") pwr_clip(); }
    if (show_ref) m5_module_ref();
    for (i = [0 : 3]) translate([BTNS[i][0], BTNS[i][1], ZS]) color(["#ff5c8a", "#ffe14d", "#5cc8ff", "#ffffff"][i]) cylinder(d = BTN_BEZEL, h = 3);
}

// éléments de présentation (rendus, vue 3D) : écran allumé, boutons, carte posée
BTN = 0;
module screen_viz() { mod_tf() translate([MXc, WALL + 0.4, MZc]) rotate([90, 0, 0]) linear_extrude(0.3) rrect_c(M5_GLASS - 1, M5_GLASS - 1, 2); }
module face_viz() {
    mod_tf() translate([MXc, WALL - 0.05, MZc]) rotate([90, 0, 0]) linear_extrude(0.3) {
        for (s = [-1, 1]) translate([s * 9, 6]) circle(r = 3.2);
        difference() { translate([0, -2]) circle(r = 11); translate([0, -2]) circle(r = 8.8); translate([-12, -2]) square([24, 14]); }
    }
}
module btn_viz(i) {
    b = BTNS[i];
    translate([b[0], b[1], ZS]) { cylinder(d = BTN_BEZEL, h = 2.5, $fn = 64); translate([0, 0, 2.5]) cylinder(d1 = 27, d2 = 25, h = 4, $fn = 64); }
}
module card_viz() {
    slope_frame() translate([CARD_X0 + (CARD[0] - 85.6) / 2, CARD_S0 + 0.5, FAC_T - CARD_DEPTH + 0.05]) {
        cube([85.6, 54, 0.85]);
        translate([42.8, 30, 0.8]) linear_extrude(0.2) scale(0.35) motif("etoiles");
    }
}

// pièces orientées pour l'impression
if (part == "assembly") assembly();
else if (part == "socle") socle();
else if (part == "capot") translate([0, 0, D]) rotate([-90, 0, 0]) capot();   // dos sur le plateau
else if (part == "capot_essai") mirror([0, 0, 1]) rotate([-TILT, 0, 0]) translate([0, -SH, -ZS]) capot_section();
else if (part == "facade") rotate([-TILT, 0, 0]) translate([0, -SH, -ZS]) facade();   // dos sur le plateau
else if (part == "diffuser") translate([0, 0, -TRAY_H]) diffuser();
else if (part == "bumper") translate([0, 0, SOCK_T]) bumper();
else if (part == "bumper_tiroir") translate([0, 0, SOCK_T]) bumper(true);
else if (part == "sleeve") translate([0, 0, SLV_T]) sleeve();
else if (part == "housse_tiroir") translate([0, 0, PL_H + SLV_T]) sleeve(true);
else if (part == "housse_tiroir_asm") sleeve(true);
else if (part == "housse_socle") sleeve(false, true);
else if (part == "bump") translate([0, 0, BUMP[2]]) rotate([0, 90, 0]) bump();
else if (part == "bumps_asm") for (b = BUMPS) bump_tf(b) bump();
else if (part == "housse_socle_asm") sleeve(false, true);
else if (part == "essai_socle_bord") translate([0, 0, -26]) intersection() { socle(); translate([-5, D - 60, 26]) cube([55, 70, 15]); }
else if (part == "essai_housse_bord") translate([0, 0, -26]) intersection() { sleeve(); translate([-5, D - 60, 26]) cube([55, 70, 15]); }
else if (part == "socle_tiroir") plinth();
else if (part == "nid_doublure") translate([0, 0, -(ZT - NEST[4] + 0.2)]) nest_liner();
else if (part == "nest_liner_asm") nest_liner();
else if (part == "trappe") trap_cover(false);
else if (part == "trappe_grove") trap_cover(true);
else if (part == "trappe_asm") translate([TRAP[0], D, TRAP[5]]) rotate([90, 0, 0]) trap_cover(false);
else if (part == "tiroir") translate([0, 0, -DR_Z[0]]) drawer();
else if (part == "essai_tiroir_cadre") essai_tiroir_cadre();
else if (part == "essai_tiroir_tiroir") translate([0, 0, -DR_Z[0]]) essai_tiroir_tiroir();
else if (part == "essai_tiroir_asm") { essai_tiroir_cadre(); essai_tiroir_tiroir(); }
else if (part == "clamp") rotate([90, 0, 0]) translate([0, -(MOD_BACK + FOAM), 0]) clamp();
else if (part == "plunger") rotate([0, -90, 0]) translate([1, -PWR_C[0], -PWR_C[1]]) plunger();
else if (part == "pwr_clip") rotate([0, 90, 0]) translate([-PWR_GROOVE[0] - 0.1 - PWR_CLIP_T, 0, 0]) pwr_clip();
else if (part == "test_coupon") test_coupon();
else if (part == "theme_plate") rotate([-90, 0, 0]) translate([0, -PLATE_D, 0]) theme_plate();
else if (part == "module_ref") m5_module_ref();
else if (part == "units_ref") units_ref();
// pièces en position d'assemblage (rendus et vérificateur)
else if (part == "capot_asm") capot();
else if (part == "diffuser_asm") diffuser();
else if (part == "bumper_asm") bumper();
else if (part == "bumper_tiroir_asm") translate([0, 0, -PL_H]) bumper(true);
else if (part == "sleeve_asm") sleeve();
else if (part == "plinth_asm") translate([0, 0, -PL_H]) plinth();
else if (part == "drawer_asm") translate([0, 0, -PL_H]) drawer();
else if (part == "cards_viz") translate([0, 0, -PL_H]) for (i = [0 : DR_N - 1]) translate([DR_X[0] + DR_T + i * (DR_CELL + DR_T) + 0.3, DR_FRONT + 0.7, DR_Z[0] + DR_B + 0.05]) cube([CARD_SZ[0], CARD_SZ[1], 10 * 0.84]);
else if (part == "clamp_asm") mod_tf() clamp();
else if (part == "plunger_asm") mod_tf() plunger();
else if (part == "pwr_clip_asm") mod_tf() pwr_clip();
else if (part == "theme_plate_asm") theme_plate();
else if (part == "facade_asm") facade();
else if (part == "facade_body") facade_body();
else if (part == "facade_frame") facade_frame();
else if (part == "screen_viz") screen_viz();
else if (part == "face_viz") face_viz();
else if (part == "btn_viz") btn_viz(BTN);
else if (part == "card_viz") card_viz();
