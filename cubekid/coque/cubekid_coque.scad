// cubekid_coque.scad — coque « pupitre » de CubeKid (OpenSCAD 2021.01 ou plus récent)
//
// Usage :
//   openscad -o capot.stl -D 'part="capot"' cubekid_coque.scad
//   parties : assembly, socle, capot, diffuser, bumper, sleeve, clamp, plunger, pwr_clip,
//             pi_tray, pi_blank, test_coupon, theme_plate, sacoche, rail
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
D        = 156;   // profondeur : 2 x 2 boutons devant, module écran derrière la pente
WALL     = 3;     // parois
FLOOR    = 3;     // fond
R_OUT    = 12;    // rayon des arêtes verticales
R_FRONT  = 8;     // arrondi du bord avant de la tablette (appui des poignets)
R_TOP    = 15;    // arrondi du haut de la pente
R_BACK   = 5;     // arrondi du haut du dos
R_SIDE   = 6;     // arrondi des arêtes entre les flancs et le dessus (tablette, pente, dos)
FIT      = 0.2;   // jeu d'assemblage entre pièces imprimées

TRAY_H   = 40;    // hauteur du socle
DIFF_H   = 12;    // hauteur visible du liseré lumineux
DIFF_T   = 2;
Z_CAP    = TRAY_H + DIFF_H;   // 52 : bas du capot
ZS       = 62;    // dessus de la tablette des boutons
SH       = 86;    // profondeur de la tablette (début de la pente)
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
BTNS     = [[W / 2 - 21, 66], [W / 2 + 21, 66], [W / 2 - 21, 26], [W / 2 + 21, 26]];
SHELF_T  = WALL;                    // épaisseur de la tablette (les boutons se clipsent dans 1 à 4 mm)

/* ---------- Lutrin à carte et RFID2 ---------- */
CARD      = [87, 56];                // zone carte (carte 85,6 x 54)
CARD_X0   = 79;
CARD_S0   = 8;                       // bas de la zone, le long de la pente
CARD_DEPTH= 1.2;                     // creux : il reste 1,8 mm de plastique devant l'antenne
LEDGE     = [4, 5];                  // rebord du lutrin : épaisseur, hauteur
RFID_C    = [CARD_X0 + CARD[0] / 2, CARD_S0 + CARD[1] / 2];

/* ---------- Unités dans le socle ---------- */
HUB_POS   = [WALL, 60, FLOOR];      // répartiteur Grove, debout contre la paroi gauche
PBHUB_POS = [W - WALL, 50, FLOOR];  // PbHub, debout contre la paroi droite

/* ---------- Liseré LED ---------- */
RAIL_IN  = 11;
RAIL_T   = 1.6;
SHELF_H  = 7;

/* ---------- Raspberry Pi (option) ---------- */
PI_OPEN  = [95, 30];
PI_X0    = W / 2 - PI_OPEN[0] / 2;
PI_X1    = W / 2 + PI_OPEN[0] / 2;
PI_BOSS_X= [PI_X0 - 4.5, PI_X1 + 4.5];
PI_BOSS_Z= FLOOR + 15;
PI_BOARD = [85, 56];
PI_HOLES = [[3.5, 3.5], [61.5, 3.5], [3.5, 52.5], [61.5, 52.5]];
PI_STANDOFF = 5;

/* ---------- Haut-parleur futur (ampli I2S), flanc droit ---------- */
SPK_D    = 40;
SPK_POS  = [128, 74];  // (Y, Z)

/* ---------- Poignée creusée à l'arrière ---------- */
GRIP     = [76, 150, 96, 116, 18];   // x0, x1, z0, z1, profondeur

/* ---------- Thèmes : frise sous le liseré ---------- */
SIDE     = 0;                    // sacoche : 0 = gauche, 1 = droite
THEME    = "licorne";            // "sobre", "licorne", "etoiles", "feuilles", "vierge"
PLATE    = [W / 2 - 50, W / 2 + 50, 8];         // x0, x1, z0 de la poche (ouverte en haut du socle)
PLATE_D  = 1.6;
PLATE_UC = 0.8;
RELIEF   = 0.8;

/* ---------- Visserie ---------- */
INSERT_D = 4.0;   // insert fileté M3 à chaud
INSERT_L = 6;
M3_CLR   = 3.4;
POSTS    = [[17, 42], [W - 17, 42], [12, D - 17], [W - 30, D - 17]];   // vis M3 x 50 par-dessous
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
SIDE_N = 10;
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
            pi_bosses();
        }
        rail_slots();
        for (p = POSTS) translate([p[0], p[1], -1]) {
            cylinder(d = M3_CLR, h = Z_CAP + 2);
            cylinder(d = 6.6, h = 9);                    // lamage : vis M3 x 50
        }
        floor_vents();
        for (p = PADS) translate([p[0], p[1], -1]) cylinder(d = PAD[0], h = PAD[1] + 1);   // logements des patins
        pi_opening();
        rail_notch();
        plate_pocket(0);
        for (x = PI_BOSS_X) translate([x, D + 1, PI_BOSS_Z]) rotate([90, 0, 0]) cylinder(d = INSERT_D, h = WALL + 6);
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
module pi_bosses() {
    for (x = PI_BOSS_X) hull() {
        box_at([x - 4, D - WALL - 6, FLOOR - 0.01], [x + 4, D - WALL + 0.01, PI_BOSS_Z + 6]);
        box_at([x - 4, D - WALL - 0.5, FLOOR - 0.01], [x + 4, D - WALL + 0.01, PI_BOSS_Z + 11]);
    }
}
// Patins adhésifs : logements de 13 mm, 1 mm de creux, hors de la lèvre du pare-chocs
// et de la coque souple (7 mm), donc les mêmes patins servent avec ou sans elles.
PAD  = [13.4, 1];
PADS = [[24, 16], [W - 24, 16], [30, D - 15], [W - 45, D - 15]];
module floor_vents() {
    for (y = [96 : 6 : 140]) translate([W / 2, y, -1]) linear_extrude(FLOOR + 2) slot2d(60, 2.5);
}
module pi_opening() { box_at([PI_X0, D - WALL - 1, FLOOR], [PI_X1, D + 1, FLOOR + PI_OPEN[1]]); }

/* ================= Liseré lumineux ================= */
module diffuser() { translate([0, 0, TRAY_H]) linear_extrude(DIFF_H + 1) ring2d(0, DIFF_T); }

/* ================= Capot ================= */
module capot() {
    difference() {
        union() {
            intersection() {
                difference() {
                    difference() { outer_solid(); grip_box(0); }
                    difference() { inner_solid(); grip_box(2.5); }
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
            rfid_guides();
            spk_ring();
            shelf_ribs();
            // symboles en relief (10 mm, 0,8 mm) : on les reconnaît au toucher sans savoir lire
            for (i = [0 : 3]) let(b = BTNS[i], sx = b[0] < W / 2 ? -1 : 1)
                translate([b[0] + sx * (BTN_BEZEL / 2 + 7), b[1], ZS - 0.01]) linear_extrude(ICON_H + 0.01) scale(ICON_S) icon(i);
        }
        translate([0, 0, Z_CAP - 1]) linear_extrude(2) ring2d(-1, DIFF_T + FIT);
        for (p = POSTS) translate([p[0], p[1], Z_CAP - 1]) cylinder(d = INSERT_D, h = INSERT_L + 1);
        for (b = BTNS) translate([b[0], b[1], ZS - SHELF_T - 1]) cylinder(d = BTN_HOLE, h = SHELF_T + 2, $fn = 96);
        mod_tf() { screen_window(); mic_slots(); duct_grille(); usb_opening(); plunger_hole(); power_icon_cut(); clamp_holes(); }
        card_zone();
        spk_grille();
        back_vents();
        // trait gravé sous la poignée : « on porte ici »
        translate([(GRIP[0] + GRIP[1]) / 2, D - 0.6, GRIP[2] - 6]) rotate([-90, 0, 0]) linear_extrude(1) slot2d(40, 2);
    }
}
module card_zone() {
    slope_frame() {
        translate([CARD_X0, CARD_S0, -CARD_DEPTH]) linear_extrude(CARD_DEPTH + 1) rrect(CARD[0], CARD[1], 3);
        // encoche en haut pour reprendre la carte
        translate([RFID_C[0], CARD_S0 + CARD[1], -CARD_DEPTH - 0.6]) scale([1.6, 1, 1]) cylinder(r = 7, h = 3);
    }
}
module card_ledge() {   // rebord du lutrin : la carte s'y pose, le bas de la carte ne glisse pas
    slope_frame() translate([CARD_X0 - 1, CARD_S0 - LEDGE[0], -0.5])
        hull() { cube([CARD[0] + 2, LEDGE[0], 0.5 + LEDGE[1] - 1]); translate([0, 1, 0]) cube([CARD[0] + 2, LEDGE[0] - 1, 0.5 + LEDGE[1]]); }
}
module rfid_guides() {   // 4 équerres qui calent le RFID2, face antenne contre la pente
    slope_frame() translate([RFID_C[0], RFID_C[1], -WALL]) for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * (RFID2_DIM[0] / 2 + 0.3), sy * (RFID2_DIM[1] / 2 + 0.3), -4]) mirror([sx < 0 ? 1 : 0, 0, 0]) mirror([0, sy < 0 ? 1 : 0, 0])
            difference() { translate([-6, -6, 0]) cube([7.5, 7.5, 4.01]); translate([-7, -7, -1]) cube([7, 7, 6]); }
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
module back_vents() {   // derrière le module
    for (z = [66 : 6 : 108]) translate([42, D + 1, z]) rotate([90, 0, 0]) linear_extrude(WALL + 2) slot2d(40, 2.4);
}
// Nervures en croix sous la tablette : elles passent entre les écrous des boutons
// (1 mm de jeu de chaque côté) et la raidissent quand on tape fort.
RIB = [2, 6];   // épaisseur, hauteur
ICON_S = 1.45;  // symboles de 7 mm portés à 10 mm
ICON_H = 0.8;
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
        difference() { translate([0, 0.9]) rrect_c(3.2, 4.8, 1.6); translate([0, 0.9]) rrect_c(1.4, 3.0, 0.7); }
        difference() { circle(r = 2.6); circle(r = 1.8); translate([-3, -0.2]) square([6, 3]); }
        translate([-0.4, -3.6]) square([0.8, 1.2]);
    }
}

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

/* ================= Sacoches à cartes (flancs gauche et droit) ================= */
// 15 cartes debout dans chaque sacoche, glissées par le haut (elles dépassent de 8 mm).
// La sacoche s'enfile par le haut sur 2 rails en queue d'aronde, glissés de l'intérieur
// dans 2 fentes de chaque flanc du socle (des rails moulés feraient 183 mm de large, trop
// pour un plateau de 180) : la semelle intérieure les retient. Elle s'enlève pour le transport. Elle laisse 2,2 mm au flanc : la coque souple
// (2 mm) peut rester en place, les rails passent par ses fenêtres.
PK_IN   = [14.5, 89, 46];        // intérieur : épaisseur (X), longueur (Y), profondeur (Z)
PK_T    = 1.8;                   // paroi extérieure
PK_WALL = 4;                     // paroi côté boîte, qui porte les rainures
PK_GAP  = 2.2;
PK_Y0   = 50;                    // vers l'arrière : les mains restent libres devant
PK_Z0   = 2;
PK_RAIL = [110, 134];            // Y des rails : en arrière des unités posées contre les flancs
PK_RZ   = [PK_Z0 + 2, 30];       // les rails : bas (butée de la sacoche) et haut
function pk_len() = PK_IN[1] + 2 * PK_T;
function pk_th() = PK_GAP + PK_WALL + PK_IN[0] + PK_T;      // 22,5 mm
module rail2d(clr) {   // queue d'aronde, de la paroi (x = 0) vers l'extérieur (x < 0)
    polygon([[0.5, -3 - clr], [0.5, 3 + clr], [-5 - clr, 4.5 + clr], [-5 - clr, -4.5 - clr]]);
}
RAIL_SLOT = [9.4, PK_RZ[1] - PK_RZ[0] + 0.4];     // fente dans la paroi (Y, Z)
RAIL_FLANGE = [16, 2];                             // semelle intérieure : largeur (Y), épaisseur (X)
DETENT = [4, 1.0, 0.25];   // cran : hauteur au-dessus du bas du rail, rayon, saillie dans la rainure
module detent(r) { translate([-5.25 - DETENT[2] + DETENT[1], 0, PK_RZ[0] + DETENT[0]]) sphere(r = r, $fn = 24); }
module rail_piece_left(y) {   // une glissière, posée sur le flanc gauche
    h = PK_RZ[1] - PK_RZ[0];
    translate([0, y, 0]) detent(DETENT[1]);   // la sacoche « clique » en bas de course
    translate([0, y, PK_RZ[0]]) {
        linear_extrude(h) rail2d(0);              // tête en queue d'aronde
        translate([-0.5, -4.5, 0]) cube([WALL + 0.6, 9, h]);             // tenon dans la fente
        translate([WALL + 0.1, -RAIL_FLANGE[0] / 2, 0]) cube([RAIL_FLANGE[1], RAIL_FLANGE[0], h + 2]);
    }
}
module rail_slots() {
    for (sd = [0, 1]) translate([sd == 0 ? 0 : W, 0, 0]) mirror([sd, 0, 0])
        for (y = PK_RAIL) translate([-1, y - RAIL_SLOT[0] / 2, PK_RZ[0] - 0.2]) cube([WALL + 2, RAIL_SLOT[0], RAIL_SLOT[1]]);
}
module rails_asm() {
    for (sd = [0, 1]) translate([sd == 0 ? 0 : W, 0, 0]) mirror([sd, 0, 0]) for (y = PK_RAIL) rail_piece_left(y);
}
module sacoche_left() {
    x1 = -PK_GAP; x0 = -pk_th();
    difference() {
        translate([x0, PK_Y0, PK_Z0]) cube([x1 - x0, pk_len(), PK_IN[2] + PK_T]);
        translate([x0 + PK_T, PK_Y0 + PK_T, PK_Z0 + PK_T]) cube([PK_IN[0], PK_IN[1], PK_IN[2] + 1]);
        for (y = PK_RAIL) translate([0, y, PK_RZ[0] - 0.01]) linear_extrude(PK_IN[2] + 2) rail2d(0.25);
        for (y = PK_RAIL) translate([0, y, 0]) detent(DETENT[1] + 0.25);
        // encoche pour le pouce, sur la face extérieure
        translate([x0 - 1, PK_Y0 + pk_len() / 2, PK_Z0 + PK_IN[2] + PK_T]) rotate([0, 90, 0]) scale([1, 1.6, 1]) cylinder(r = 11, h = PK_T + 2);
    }
    // motif du thème en relief sur la face extérieure (2e couleur)
    if (THEME != "vierge")
        translate([x0 + 0.01, PK_Y0 + pk_len() / 2, PK_Z0 + 20]) rotate([90, 0, -90]) linear_extrude(RELIEF + 0.01)
            intersection() { square([pk_len() - 8, 34], center = true); scale(0.62) motif(THEME); }
}
module pk_cards_left() {   // visuel : 15 cartes debout, en 5 paquets
    for (i = [0 : 4]) translate([-pk_th() + PK_T + 0.6 + i * 2.6, PK_Y0 + PK_T + 1.5, PK_Z0 + PK_T]) cube([2.2, CARD[0] - 1.4, CARD[1] - 2]);
}
module sacoche(side) {   // 0 = gauche, 1 = droite : pièce symétrique (le motif regarde vers l'avant des deux côtés)
    if (side == 0) sacoche_left(); else translate([W, 0, 0]) mirror([1, 0, 0]) sacoche_left();
}
module pocket_cuts_sleeve() {   // fenêtres de la coque souple et du pare-chocs autour des rails
    for (sd = [0, 1]) translate([sd == 0 ? 0 : W, 0, 0]) mirror([sd, 0, 0])
        for (y = PK_RAIL) translate([-6, y - 5.5, PK_RZ[0] - 0.5]) cube([6.5, 11, PK_RZ[1] - PK_RZ[0] + 1]);
}

/* ================= Pare-chocs TPU (dessous) ================= */
SOCK_T = 2; SOCK_H = 9; SOCK_LIP = 7;
module bumper() {
    translate([0, 0, -SOCK_T]) difference() {
        linear_extrude(SOCK_H) offset(SOCK_T) outline();
        translate([0, 0, SOCK_T]) linear_extrude(SOCK_H) offset(0.1) outline();
        translate([0, 0, -1]) linear_extrude(SOCK_T + 2) outline(SOCK_LIP);
        translate([PI_X0 - 9.5, D - 5, SOCK_T]) cube([PI_OPEN[0] + 19, 10, SOCK_H]);
        for (p = POSTS) translate([p[0], p[1], -1]) cylinder(d = 8, h = SOCK_T + 2);   // accès aux vis
        translate([0, 0, SOCK_T]) pocket_cuts_sleeve();
    }
}

/* ================= Coque souple (option) ================= */
// TPU souple (85A de préférence) enfilé sur le socle, coins renforcés, lèvre sous le fond.
// Remplace le pare-chocs. Le liseré et le capot restent dégagés.
SLV_T = 2; SLV_CORNER = 3; SLV_LIP = 7;   // W + 6 = 179 mm : tient sur un plateau de 180
module sleeve() {
    difference() {
        union() {
            translate([0, 0, -SLV_T]) linear_extrude(TRAY_H + SLV_T) offset(SLV_T) outline();
            for (c = [[R_OUT, R_OUT, -1, -1], [W - R_OUT, R_OUT, 1, -1], [R_OUT, D - R_OUT, -1, 1], [W - R_OUT, D - R_OUT, 1, 1]])
                translate([c[0], c[1], -SLV_T]) intersection() {
                    cylinder(r = R_OUT + SLV_CORNER, h = TRAY_H + SLV_T, $fn = 96);
                    translate([c[2] < 0 ? -50 : 0, c[3] < 0 ? -50 : 0, 0]) cube([50, 50, TRAY_H + SLV_T]);
                }
        }
        linear_extrude(TRAY_H + 1) offset(0.2) outline();
        translate([0, 0, -SLV_T - 1]) linear_extrude(SLV_T + 2) outline(SLV_LIP);
        // frise de thème, tiroir du Pi
        translate([PLATE[0] - 2, -10, PLATE[2] - 2]) cube([PLATE[1] - PLATE[0] + 4, 14, TRAY_H]);
        translate([PI_X0 - 10, D - 4, -SLV_T - 1]) cube([PI_OPEN[0] + 20, 14, FLOOR + PI_OPEN[1] + 5 + SLV_T + 1]);
        pocket_cuts_sleeve();
    }
}

/* ================= Tiroir Raspberry Pi ================= */
PI_TRAY_D = PI_BOARD[1] + 8;
module pi_plate(with_ports) {
    difference() {
        union() {
            box_at([PI_X0 + FIT, D - WALL, FLOOR + FIT], [PI_X1 - FIT, D, FLOOR + PI_OPEN[1] - FIT]);
            box_at([PI_X0 - 9, D, FLOOR + 2], [PI_X1 + 9, D + 2.5, FLOOR + PI_OPEN[1] + 5]);
        }
        for (x = PI_BOSS_X) translate([x, D + 3, PI_BOSS_Z]) rotate([90, 0, 0]) cylinder(d = M3_CLR, h = 10);
        if (with_ports)
            translate([PI_X0 + 2.5 + 3, D - WALL - 1, FLOOR + 2 + PI_STANDOFF - 1.5]) cube([44, WALL + 5, 10]);
        for (z = [FLOOR + 21, FLOOR + 26]) translate([W / 2 + (with_ports ? 14 : 0), D + 3, z]) rotate([90, 0, 0])
            linear_extrude(10) slot2d(with_ports ? 50 : 76, 2.2);
    }
}
module pi_tray() {
    pi_plate(true);
    difference() {
        union() {
            box_at([PI_X0 + FIT, D - WALL - PI_TRAY_D, FLOOR], [PI_X1 - FIT, D - WALL + 0.01, FLOOR + 2]);
            for (x = [PI_X0 + FIT, PI_X1 - FIT - 2]) box_at([x, D - WALL - PI_TRAY_D, FLOOR], [x + 2, D - WALL + 0.01, FLOOR + 8]);
        }
        for (y = [D - WALL - PI_TRAY_D + 10 : 6 : D - WALL - 8]) translate([W / 2, y, FLOOR - 1]) linear_extrude(4) slot2d(60, 2.5);
    }
    for (h = PI_HOLES) translate([PI_X0 + 2.5 + h[0], D - WALL - 1 - h[1], FLOOR + 2 - 0.01])
        difference() { cylinder(d = 6, h = PI_STANDOFF); cylinder(d = 2.5, h = PI_STANDOFF + 1); }
}
module pi_blank() { pi_plate(false); }

/* ================= Pièce d'essai (25 min) ================= */
// trou de bouton 30 mm dans 3 mm, 1,8 mm de plastique devant le RFID2, tunnel USB-C,
// et un bout de rainure de sacoche avec son cran, plus un bout de glissière à y glisser
module test_coupon() {
    difference() {
        union() {
            cube([70, 44, SHELF_T]);
            translate([52, 0, 0]) cube([18, 17, 12]);
        }
        translate([22, 22, -1]) cylinder(d = BTN_HOLE, h = SHELF_T + 2, $fn = 96);
        translate([42, 6, SHELF_T - CARD_DEPTH]) cube([8, 32, 3]);
        translate([51, 8.5, 6.5]) rotate([0, 90, 0]) linear_extrude(20) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
    }
    // rainure de sacoche, même jeu et même cran ; face ouverte en x = 10 (= face intérieure de la sacoche)
    translate([0, 48, 0]) difference() {
        cube([10, 14, 16]);
        translate([10 + PK_GAP, 7, 0]) {
            translate([0, 0, -1]) linear_extrude(18) rail2d(0.25);
            translate([0, 0, 8 - PK_RZ[0] - DETENT[0]]) detent(DETENT[1] + 0.25);
        }
    }
    // bout de glissière (14 mm) avec son cran, semelle sur le plateau
    translate([24, 55, 0]) {
        translate([-6, -8, 0]) cube([12, 16, 2]);
        translate([0, 0, 2]) rotate([0, 0, 90]) { linear_extrude(14) rail2d(0); translate([0, 0, 7 - PK_RZ[0] - DETENT[0]]) detent(DETENT[1]); }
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
    color("green") translate([PI_X0 + 2.5, D - WALL - 1 - PI_BOARD[1], FLOOR + 2 + PI_STANDOFF]) cube([PI_BOARD[0], PI_BOARD[1], 1.6]);
    color("#888") translate([PI_X0 + 20, D - WALL - 45, FLOOR + 2 + PI_STANDOFF + 1.6]) cube([40, 35, 14]);
    translate([W - WALL - 2.05, SPK_POS[0], SPK_POS[1]]) rotate([0, -90, 0]) cylinder(d = SPK_D, h = 16);
}

module assembly() {
    color("#f3efe8") socle();
    color("#efe9dc", 0.6) diffuser();
    color("#f3efe8") capot();
    color("#2f3337") bumper();
    color("#c9b6e4") theme_plate();
    mod_tf() { color("#777") clamp(); color("#c8553d") plunger(); color("#777") pwr_clip(); }
    color("#777") pi_tray();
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
    slope_frame() translate([CARD_X0 + (CARD[0] - 85.6) / 2, CARD_S0 + 0.5, -CARD_DEPTH + 0.05]) {
        cube([85.6, 54, 0.85]);
        translate([42.8, 30, 0.8]) linear_extrude(0.2) scale(0.35) motif("etoiles");
    }
}

// pièces orientées pour l'impression
if (part == "assembly") assembly();
else if (part == "socle") socle();
else if (part == "capot") translate([0, 0, D]) rotate([-90, 0, 0]) capot();   // dos sur le plateau
else if (part == "diffuser") translate([0, 0, -TRAY_H]) diffuser();
else if (part == "bumper") translate([0, 0, SOCK_T]) bumper();
else if (part == "sleeve") translate([0, 0, SLV_T]) sleeve();
else if (part == "clamp") rotate([90, 0, 0]) translate([0, -(MOD_BACK + FOAM), 0]) clamp();
else if (part == "plunger") rotate([0, -90, 0]) translate([1, -PWR_C[0], -PWR_C[1]]) plunger();
else if (part == "pwr_clip") rotate([0, 90, 0]) translate([-PWR_GROOVE[0] - 0.1 - PWR_CLIP_T, 0, 0]) pwr_clip();
else if (part == "pi_tray") rotate([-90, 0, 0]) translate([0, -(D + 2.5), 0]) pi_tray();
else if (part == "pi_blank") rotate([-90, 0, 0]) translate([0, -(D + 2.5), 0]) pi_blank();
else if (part == "test_coupon") test_coupon();
else if (part == "theme_plate") rotate([-90, 0, 0]) translate([0, -PLATE_D, 0]) theme_plate();
else if (part == "sacoche") translate([0, -PK_Y0, -PK_Z0])    // fond sur le plateau ; SIDE = 0 gauche, 1 droite
    if (SIDE == 0) translate([pk_th(), 0, 0]) sacoche_left(); else mirror([1, 0, 0]) translate([pk_th(), 0, 0]) sacoche_left();
else if (part == "rail") for (i = [0 : 3]) translate([0, i * 20, 0])   // les 4 glissières, semelle sur le plateau
    rotate([0, 90, 0]) translate([-WALL - 2.1, 0, -PK_RZ[0]]) rail_piece_left(0);
else if (part == "module_ref") m5_module_ref();
else if (part == "units_ref") units_ref();
// pièces en position d'assemblage (rendus et vérificateur)
else if (part == "capot_asm") capot();
else if (part == "diffuser_asm") diffuser();
else if (part == "bumper_asm") bumper();
else if (part == "sleeve_asm") sleeve();
else if (part == "sacoche_g_asm") sacoche(0);
else if (part == "rails_asm") rails_asm();
else if (part == "pk_cards") { if (SIDE == 0) pk_cards_left(); else translate([W, 0, 0]) mirror([1, 0, 0]) pk_cards_left(); }
else if (part == "sacoche_d_asm") sacoche(1);
else if (part == "clamp_asm") mod_tf() clamp();
else if (part == "plunger_asm") mod_tf() plunger();
else if (part == "pwr_clip_asm") mod_tf() pwr_clip();
else if (part == "pi_tray_asm") pi_tray();
else if (part == "theme_plate_asm") theme_plate();
else if (part == "screen_viz") screen_viz();
else if (part == "face_viz") face_viz();
else if (part == "btn_viz") btn_viz(BTN);
else if (part == "card_viz") card_viz();
