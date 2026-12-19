// cubekid_coque.scad — coque imprimable de CubeKid (OpenSCAD 2021.01 ou plus récent)
//
// Usage :
//   openscad -o base.stl -D 'part="base"' cubekid_coque.scad
//   parties : assembly, base, lid, diffuser, bumper, sleeve, clamp, plunger, pwr_clip,
//             pi_tray, pi_blank, test_coupon, theme_plate, poignee, pochette,
//             pochette_capuchon, cale
//   (assembly montre aussi les modèles officiels M5Stack si ref/ est rempli,
//    voir tools/fetch_ref.sh)
//
// Repère de la boîte (mm) : X de gauche à droite vu de face, Y de l'avant vers
// l'arrière, Z vers le haut. Origine : coin avant gauche, sous le fond.
// Les cotes M5Stack viennent de m5stack_cotes.scad (relevées sur les STL officiels).

include <../m5stack_cotes.scad>

part = "assembly";
show_ref = true;      // afficher les modèles officiels dans "assembly"

/* ---------- Dimensions générales ---------- */
W        = 160;   // largeur
D        = 120;   // profondeur
H_BASE   = 68;    // hauteur de la base (PETG)
DIFF_H   = 14;    // hauteur visible du liseré lumineux (PETG naturel translucide)
LID_T    = 4;     // épaisseur du couvercle (les boutons arcade se clipsent dans 2 à 4 mm)
WALL     = 3;     // parois
FLOOR    = 3;     // fond
R_OUT    = 12;    // rayon des arêtes verticales
CHAMF    = 1.5;   // chanfrein du bord du couvercle
DIFF_T   = 2;     // épaisseur du liseré
FIT      = 0.2;   // jeu d'assemblage entre pièces imprimées

H_TOTAL  = H_BASE + DIFF_H + LID_T;   // 86 mm

/* ---------- Module CoreS3 + DinBase ---------- */
CHAMBER  = 14;    // chambre à gauche du module : prise Grove du Port A + tunnel USB-C
MOD_RAIL = 3;     // le module repose sur 2 rails (passage sous l'interrupteur)
MX0      = WALL + CHAMBER;          // face gauche du module
MZ0      = FLOOR + MOD_RAIL;        // dessous du module
MXc      = MX0 + M5_W / 2;          // centre écran
MZc      = MZ0 + M5_W / 2;
function mX(x) = MXc + x;                    // repère module -> repère boîte
function mY(y) = WALL + (M5_Y_FRONT - y);
function mZ(z) = MZc - z;
MOD_BACK = mY(M5_Y_BACK);                    // 34.5

/* ---------- Boutons, carte, unités ---------- */
BTN_HOLE = 30.0;  // trou des boutons arcade 30 mm (à valider avec test_coupon)
BTN_BEZEL= 36;    // diamètre de la collerette (pour l'encombrement)
BTN_NUT  = 36;    // écrou ou bague sous le couvercle
BTN_DEPTH= 42;    // profondeur sous le couvercle : couvre aussi les boutons lumineux 30 mm à écrou
BTN_Y    = 89;
BTN_X    = [38, 80, 122];                 // Histoire, Jeu, Créer : 6 mm entre collerettes
PARLE    = [129, 40];                     // bouton Parle, sur le dessus aussi
CARD     = [90, 56];                      // zone carte (carte 85,6 x 54)
CARD_POS = [20, 6];                       // coin avant gauche de la zone carte
CARD_DEPTH = 2.0;                         // creux de la zone carte
RFID_RECESS = 0.6;                        // logement du RFID2 sous le couvercle
// -> il reste LID_T - CARD_DEPTH - RFID_RECESS = 1.4 mm de plastique au-dessus de l'antenne

HUB_POS   = [WALL, 75, FLOOR];            // répartiteur Grove, debout contre la paroi gauche
PBHUB_POS = [WALL, 24, 31];               // PbHub, au-dessus, sur une console

/* ---------- Liseré LED ---------- */
RAIL_IN  = 11;    // retrait du rail porte-bande depuis l'extérieur
RAIL_T   = 1.6;
SHELF_H  = 7;     // console à 45° qui porte le rail

/* ---------- Raspberry Pi (option voyage) ---------- */
PI_OPEN  = [95, 30];                      // ouverture arrière (largeur, hauteur)
PI_X0    = W / 2 - PI_OPEN[0] / 2;
PI_X1    = W / 2 + PI_OPEN[0] / 2;
PI_BOSS_X= [PI_X0 - 4.5, PI_X1 + 4.5];
PI_BOSS_Z= FLOOR + 15;
PI_BOARD = [85, 56];
PI_HOLES = [[3.5, 3.5], [61.5, 3.5], [3.5, 52.5], [61.5, 52.5]];  // Pi 4 / Pi 5
PI_STANDOFF = 5;

/* ---------- Haut-parleur futur (ampli I2S) ---------- */
SPK_D    = 40;    // haut-parleur rond de 40 mm
SPK_POS  = [75, 40];  // (Y, Z) sur la paroi droite

/* ---------- Thèmes ---------- */
// Plaque de façade interchangeable, glissée par le haut dans une queue d'aronde
// (couvercle et liseré retirés), relief de 0,8 mm à imprimer dans une 2e couleur.
THEME    = "licorne";            // "sobre", "licorne", "etoiles", "feuilles", "vierge"
PLATE    = [95, 145, 12];        // x0, x1, z0 de la poche (elle monte jusqu'au haut de la base)
PLATE_D  = 1.6;                  // profondeur de la poche
PLATE_UC = 0.8;                  // contre-dépouille de chaque côté
RELIEF   = 0.8;

/* ---------- Divers ---------- */
INSERT_D = 4.0;   // insert fileté M3 à chaud
INSERT_L = 6;
M3_CLR   = 3.4;
POSTS    = [[12, 12], [W - 17, 17], [17, D - 17], [W - 17, D - 17]];
CLAMP_X  = [12.5, 76];   // tours de la bride du module (hors du chemin d'insertion)
FOAM     = 1.5;   // mousse adhésive derrière la DinBase
$fn      = 48;

/* ================= Outils ================= */
module rrect(w, d, r) {
    offset(r) offset(-r) square([w, d]);
}
module outline(inset = 0) {
    offset(-inset) rrect(W, D, R_OUT);
}
module ring2d(a, b) { difference() { outline(a); outline(b); } }
module slot2d(l, w) {           // fente à bouts ronds, horizontale, centrée
    hull() { for (s = [-1, 1]) translate([s * (l - w) / 2, 0]) circle(d = w); }
}
module box_at(p0, p1) { translate(p0) cube(p1 - p0); }

/* ================= Base ================= */
module base() {
    difference() {
        union() {
            linear_extrude(FLOOR) outline();
            linear_extrude(H_BASE) ring2d(0, WALL);
            // rebord intérieur qui centre le liseré
            translate([0, 0, H_BASE]) linear_extrude(1.5) ring2d(DIFF_T + FIT, WALL + 0.6);
            led_shelf_and_rail();
            posts();
            usb_tube();
            plunger_guide();
            module_rails();
            speaker_duct();
            clamp_towers();
            hub_cradle();
            pbhub_cradle();
            pi_bosses();
            spk_ring();
        }
        screen_window();
        duct_grille();
        mic_slots();
        usb_opening();
        plunger_hole();
        switch_access();
        floor_vents();
        pi_opening();
        back_vents();
        spk_grille();
        rail_notch();
        plate_pocket(0);
        power_icon_cut();
        // trous pour inserts
        for (p = POSTS) translate([p[0], p[1], H_BASE + DIFF_H - INSERT_L]) cylinder(d = INSERT_D, h = INSERT_L + 1);
        for (x = CLAMP_X) translate([x, 40, 22 - INSERT_L]) cylinder(d = INSERT_D, h = INSERT_L + 1);
        for (x = PI_BOSS_X) translate([x, D + 1, PI_BOSS_Z]) rotate([90, 0, 0]) cylinder(d = INSERT_D, h = WALL + 6);
    }
}

module led_shelf_and_rail() {
    // console en marches de 1 mm (45°) du haut de la paroi jusqu'au rail
    steps = RAIL_IN + RAIL_T - WALL;
    for (i = [0 : steps - 1])
        translate([0, 0, H_BASE - SHELF_H + i * SHELF_H / steps])
            linear_extrude(SHELF_H - i * SHELF_H / steps)
                ring2d(WALL - 0.01, WALL + i + 1);
    // rail vertical : la bande est collée sur sa face extérieure, LEDs vers le liseré
    translate([0, 0, H_BASE]) linear_extrude(DIFF_H - 0.5) ring2d(RAIL_IN, RAIL_IN + RAIL_T);
}

module posts() {
    for (i = [0 : 3]) {
        p = POSTS[i];
        z0 = (i == 0) ? 60.5 : 0;   // avant gauche : au-dessus du module seulement
        translate([p[0], p[1], 0]) {
            if (i == 0) {
                translate([0, 0, z0]) cylinder(r1 = 0.1, r2 = 4.5, h = 4.4);
                translate([0, 0, z0 + 4.4]) cylinder(r = 4.5, h = H_BASE + DIFF_H - z0 - 4.4);
            } else cylinder(r = 4.5, h = H_BASE + DIFF_H);
        }
        // voile reliant le poteau au rail
        hull() {
            translate([p[0], p[1], max(z0 + 4.4, H_BASE)]) cylinder(r = 1, h = DIFF_H - (max(z0 + 4.4, H_BASE) - H_BASE));
            translate([p[0] < W / 2 ? RAIL_IN : W - RAIL_IN, p[1] < D / 2 ? RAIL_IN : D - RAIL_IN, H_BASE])
                cylinder(r = 1, h = DIFF_H - 0.5);
        }
    }
}

USB_C = [mY(mean(M5_USBC_Y)), mZ(mean(M5_USBC_Z))];   // (Y, Z) du centre de la prise
PWR_C = [mY(mean(M5_PWR_Y)), mZ(mean(M5_PWR_Z))];
function mean(v) = (v[0] + v[1]) / 2;
USB_HOLE = [14, 8];   // section du tunnel : passe la plupart des surmoulages de câble

module usb_tube() {
    translate([WALL - 0.01, USB_C[0], USB_C[1]]) rotate([0, 90, 0])
        linear_extrude(CHAMBER - 0.4) offset(1.2) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
}
module usb_opening() {
    translate([-1, USB_C[0], USB_C[1]]) rotate([0, 90, 0])
        linear_extrude(WALL + CHAMBER) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);
    // entonnoir extérieur
    translate([-0.01, USB_C[0], USB_C[1]]) rotate([0, 90, 0])
        linear_extrude(1.5, scale = [USB_HOLE[1] / (USB_HOLE[1] + 3), USB_HOLE[0] / (USB_HOLE[0] + 3)])
            rrect_c(USB_HOLE[1] + 3, USB_HOLE[0] + 3, 4);
}
module rrect_c(a, b, r) { translate([-a / 2, -b / 2]) rrect(a, b, r); }   // centré

module plunger_guide() {
    translate([WALL - 0.01, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = 10, h = 9.5);
}
module plunger_hole() {
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = 6.6, h = WALL + 12);
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) cylinder(d = PWR_CAP + 1, h = 1 + 2);
}

module module_rails() {
    for (x = [20, 62]) box_at([x, 6, FLOOR - 0.01], [x + 6, MOD_BACK - 2, MZ0]);
    // nervures latérales de guidage (sous la prise Grove)
    box_at([MX0 - 1.6, 6, FLOOR - 0.01], [MX0 - 0.4, MOD_BACK - 3, MZ0 + 6]);
    box_at([MX0 + M5_W + 0.4, 6, FLOOR - 0.01], [MX0 + M5_W + 1.6, MOD_BACK - 3, MZ0 + 6]);
}

// conduit acoustique : le son du haut-parleur (face droite du module) ressort en façade
DUCT = [MX0 + M5_W + 0.4, 91.5, 19.5, 55.5];   // x0, x1, y1, z1
module speaker_duct() {
    box_at([DUCT[1] - 1.5, WALL - 0.01, FLOOR - 0.01], [DUCT[1], DUCT[2], DUCT[3]]);
    box_at([DUCT[0], DUCT[2] - 1.5, FLOOR - 0.01], [DUCT[1], DUCT[2], DUCT[3]]);
    box_at([DUCT[0], WALL - 0.01, DUCT[3] - 1.5], [DUCT[1], DUCT[2], DUCT[3]]);
}
module duct_grille() {
    for (x = [74.5, 78, 81.5, 85, 88.5])
        translate([x, -1, 27]) rotate([-90, 0, 0]) linear_extrude(WALL + 2)
            rotate(90) slot2d(24, 1.6);
}
module mic_slots() {   // à valider : position exacte des micros non relevée
    for (x = [mX(-14), mX(-6), mX(2), mX(10)])
        translate([x, -1, MZ0 + M5_W + 1.1]) rotate([-90, 0, 0]) linear_extrude(WALL + 2) slot2d(5, 1.2);
}

module screen_window() {
    translate([MXc, -1, MZc]) rotate([-90, 0, 0]) linear_extrude(WALL + 2) rrect_c(M5_GLASS, M5_GLASS, 2.5);
    // chanfrein extérieur : écran en retrait de 3 mm, bord adouci
    translate([MXc, -0.01, MZc]) rotate([-90, 0, 0])
        linear_extrude(1.2, scale = M5_GLASS / (M5_GLASS + 2.4)) rrect_c(M5_GLASS + 2.4, M5_GLASS + 2.4, 3.5);
}

module switch_access() {
    sx = [mX(M5_SW_X[0]) - 3, mX(M5_SW_X[1]) + 3];
    sy = [mY(M5_SW_Y[1]) - 4, mY(M5_SW_Y[0]) + 4];
    box_at([sx[0], sy[0], -1], [sx[1], sy[1], FLOOR + 1]);
}

module floor_vents() {
    for (y = [62 : 6 : 100]) translate([W / 2, y, -1]) linear_extrude(FLOOR + 2) slot2d(60, 2.5);
}

module pi_opening() {
    box_at([PI_X0, D - WALL - 1, FLOOR], [PI_X1, D + 1, FLOOR + PI_OPEN[1]]);
}
module back_vents() {
    for (z = [46 : 5 : 61]) translate([W / 2, D + 1, z]) rotate([90, 0, 0]) linear_extrude(WALL + 2) slot2d(70, 2.2);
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

module rail_notch() {   // passage du câble de la bande (Port B) à travers le rail
    box_at([mX(M5_PORTB_X[0]) - 2, RAIL_IN - 1, H_BASE - 0.01], [mX(M5_PORTB_X[1]) + 2, RAIL_IN + RAIL_T + 1, H_BASE + 6]);
}

module clamp_towers() {
    for (x = CLAMP_X) box_at([x - 4, 36, FLOOR - 0.01], [x + 4, 44, 22]);
}

module hub_cradle() {   // répartiteur Grove debout, glissé par le haut
    p = HUB_POS; L = HUB_DIM[0]; Hh = HUB_DIM[1]; T = HUB_DIM[2] + 0.4;
    for (y = [p[1] - 2, p[1] + L]) box_at([p[0] - 0.01, y, FLOOR - 0.01], [p[0] + T + 1.4, y + 2, p[2] + Hh]);
    for (y = [p[1], p[1] + L - 1.5]) box_at([p[0] + T, y, FLOOR - 0.01], [p[0] + T + 1.4, y + 1.5, p[2] + Hh]);
}
module pbhub_cradle() {   // PbHub debout sur une console à 45°
    p = PBHUB_POS; L = PBHUB_DIM[0]; Hh = PBHUB_DIM[1]; T = PBHUB_DIM[2] + 0.4;
    for (i = [0 : 8]) box_at([p[0] - 0.01, p[1] - 1.5, p[2] - 9 + i], [p[0] + 1 + i * (T + 0.4) / 8, p[1] + L + 1.5, p[2] - 8 + i]);
    for (y = [p[1] - 1.5, p[1] + L]) box_at([p[0] - 0.01, y, p[2] - 1], [p[0] + T + 1.4, y + 1.5, p[2] + Hh]);
    for (y = [p[1], p[1] + L - 1.5]) box_at([p[0] + T, y, p[2] - 1], [p[0] + T + 1.4, y + 1.5, p[2] + Hh]);
}

module pi_bosses() {
    for (x = PI_BOSS_X) hull() {
        box_at([x - 4, D - WALL - 6, FLOOR - 0.01], [x + 4, D - WALL + 0.01, PI_BOSS_Z + 6]);
        box_at([x - 4, D - WALL - 0.5, FLOOR - 0.01], [x + 4, D - WALL + 0.01, PI_BOSS_Z + 11]);
    }
}

/* ================= Plaque de thème ================= */
module plate_section(clr) {   // queue d'aronde : plus large au fond de la poche
    w0 = PLATE[1] - PLATE[0] - 2 * clr;
    polygon([[-w0 / 2 - PLATE_UC, PLATE_D - clr], [w0 / 2 + PLATE_UC, PLATE_D - clr], [w0 / 2, 0], [-w0 / 2, 0]]);
}
module plate_pocket(clr) {
    translate([(PLATE[0] + PLATE[1]) / 2, -0.01, PLATE[2] + clr]) linear_extrude(H_BASE + 1) plate_section(clr);
}
module theme_plate() {
    h = H_BASE - PLATE[2] - 0.3;
    w = PLATE[1] - PLATE[0] - 2 * FIT;
    cx = (PLATE[0] + PLATE[1]) / 2;
    translate([cx, 0, PLATE[2] + FIT]) {
        linear_extrude(h) plate_section(FIT);
        if (THEME != "vierge")
            translate([0, 0.01, h / 2]) rotate([90, 0, 0]) linear_extrude(RELIEF + 0.01)
                intersection() { square([w - 4, h - 4], center = true); motif(THEME); }
    }
}
module star(r, n = 5, ri = 0.45) {
    polygon([for (i = [0 : 2 * n - 1]) let(a = 90 + i * 180 / n, rr = i % 2 == 0 ? r : r * ri) [rr * cos(a), rr * sin(a)]]);
}
module motif(t) {   // dessins originaux, environ 46 x 52 mm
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
// pictogramme marche/arrêt gravé à côté du poussoir
module power_icon_cut() {
    translate([-0.01, PWR_C[0] + 10, PWR_C[1]]) rotate([90, 0, 90]) linear_extrude(0.7) {
        difference() { circle(r = 3.4); circle(r = 2.4); translate([-1.3, 0]) square([2.6, 4]); }
        translate([-0.5, -0.4]) square([1, 4.2]);
    }
}

/* ================= Couvercle ================= */
module lid() {
    z0 = H_BASE + DIFF_H;
    translate([0, 0, z0]) difference() {
        union() {
            linear_extrude(LID_T - CHAMF) outline();
            translate([0, 0, LID_T - CHAMF]) for (i = [0 : 2])
                linear_extrude(CHAMF / 3 * (3 - i)) outline(CHAMF / 3 * (i + 1));
        }
        // marche qui reçoit le haut du liseré
        translate([0, 0, -1]) linear_extrude(2) ring2d(-1, DIFF_T + FIT);
        for (p = POSTS) translate([p[0], p[1], -1]) {
            cylinder(d = M3_CLR, h = LID_T + 2);
            translate([0, 0, LID_T + 1 - 1.8]) cylinder(d1 = M3_CLR, d2 = 6.4, h = 1.81);
        }
        for (x = BTN_X) translate([x, BTN_Y, -1]) cylinder(d = BTN_HOLE, h = LID_T + 2, $fn = 96);
        translate([PARLE[0], PARLE[1], -1]) cylinder(d = BTN_HOLE, h = LID_T + 2, $fn = 96);
        // zone carte + encoche pour reprendre la carte
        translate([CARD_POS[0], CARD_POS[1], LID_T - CARD_DEPTH]) linear_extrude(CARD_DEPTH + 1) rrect(CARD[0], CARD[1], 4);
        translate([CARD_POS[0] + CARD[0] / 2, CARD_POS[1] + 1, LID_T - CARD_DEPTH - 0.8])
            scale([1.6, 1, 1]) cylinder(r = 7, h = 3);
        // logement du RFID2, face antenne contre le couvercle
        translate([RFID_X() - RFID2_DIM[0] / 2 - 0.3, RFID_Y() - RFID2_DIM[1] / 2 - 0.3, -1])
            cube([RFID2_DIM[0] + 0.6, RFID2_DIM[1] + 0.6, RFID_RECESS + 1]);
        // pictogrammes gravés (0,6 mm)
        for (i = [0 : 2]) translate([BTN_X[i], BTN_Y - BTN_BEZEL / 2 - 4.5, LID_T - 0.6]) linear_extrude(1) icon(i);
        translate([PARLE[0], PARLE[1] + BTN_BEZEL / 2 + 5.5, LID_T - 0.6]) linear_extrude(1) icon(3);
    }
}
function RFID_X() = CARD_POS[0] + CARD[0] / 2;
function RFID_Y() = CARD_POS[1] + CARD[1] / 2;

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

/* ================= Liseré lumineux ================= */
module diffuser() {
    translate([0, 0, H_BASE]) linear_extrude(DIFF_H + 1) ring2d(0, DIFF_T);
}

/* ================= Pare-chocs TPU (dessous) ================= */
SOCK_T = 2; SOCK_H = 9; SOCK_LIP = 7;
module bumper() {
    translate([0, 0, -SOCK_T]) difference() {
        linear_extrude(SOCK_H) offset(SOCK_T) outline();
        translate([0, 0, SOCK_T]) linear_extrude(SOCK_H) offset(0.1) outline();
        translate([0, 0, -1]) linear_extrude(SOCK_T + 2) outline(SOCK_LIP);
        // encoche pour le tiroir du Raspberry Pi et sa collerette
        translate([PI_X0 - 9.5, D - 5, SOCK_T]) cube([PI_OPEN[0] + 19, 10, SOCK_H]);
        // accès à l'interrupteur (au cas où la lèvre le gênerait)
    }
}

/* ================= Coque souple intégrale (option) ================= */
// Comme une coque de téléphone : TPU souple (85A de préférence) enfilé sur la base,
// coins renforcés, lèvre sous le fond. Remplace le pare-chocs (bumper).
SLV_T = 2; SLV_CORNER = 3.5; SLV_LIP = 7;
module sleeve() {
    difference() {
        union() {
            translate([0, 0, -SLV_T]) linear_extrude(H_BASE + SLV_T) offset(SLV_T) outline();
            for (c = [[R_OUT, R_OUT, -1, -1], [W - R_OUT, R_OUT, 1, -1], [R_OUT, D - R_OUT, -1, 1], [W - R_OUT, D - R_OUT, 1, 1]])
                translate([c[0], c[1], -SLV_T]) intersection() {
                    cylinder(r = R_OUT + SLV_CORNER, h = H_BASE + SLV_T, $fn = 96);
                    translate([c[2] < 0 ? -50 : 0, c[3] < 0 ? -50 : 0, 0]) cube([50, 50, H_BASE + SLV_T]);
                }
            for (x = LUG_X) sleeve_lug(x);
        }
        translate([0, 0, 0]) linear_extrude(H_BASE + 1) offset(0.2) outline();       // la base (serrage par l'élasticité)
        translate([0, 0, -SLV_T - 1]) linear_extrude(SLV_T + 2) outline(SLV_LIP);    // grande ouverture sous le fond
        // façade : écran, grille, micros, plaque de thème
        sl_cut_y(-10, [MXc - M5_GLASS / 2 - 3.5, MZc - M5_GLASS / 2 - 3.5], [MXc + M5_GLASS / 2 + 3.5, MZc + M5_GLASS / 2 + 3.5], 6);
        sl_cut_y(-10, [72, 13], [91, 41], 3);
        sl_cut_y(-10, [mX(-18), MZ0 + M5_W - 1], [mX(14), MZ0 + M5_W + 4], 1.5);
        sl_cut_y(-10, [PLATE[0] - 2, PLATE[2] - 2], [PLATE[1] + 2, H_BASE + 5], 4);
        // côté gauche : USB-C, bouton marche et son pictogramme
        translate([-10, 0, 0]) rotate([90, 0, 90]) linear_extrude(14) translate([2, 24]) rrect(25, 31, 6);
        // côté droit : haut-parleur
        translate([W - 4, SPK_POS[0], SPK_POS[1]]) rotate([0, 90, 0]) cylinder(r = 15, h = 14);
        // arrière : tiroir du Pi et aérations
        translate([PI_X0 - 10, D - 4, -SLV_T - 1]) cube([PI_OPEN[0] + 20, 14, FLOOR + PI_OPEN[1] + 7 + SLV_T + 1]);
        translate([38, D - 4, 42]) cube([W - 76, 14, 22]);
    }
}
// Passants de la poignée, au dos, de part et d'autre des aérations (hors du tiroir du Pi).
// La sangle (poignee) traverse chaque passant, fait le tour de son bout et se bloque par un
// picot qui traverse la paroi du passant et la sangle.
LUG_X   = [25, W - 25];        // centres des passants
LUG_L   = 24;                  // longueur (X)
STRAP   = [20, 2.4];           // sangle : largeur, épaisseur
LUG_TUN = [STRAP[0] + 1, STRAP[1] + 1.1];   // tunnel : hauteur (Z), épaisseur (Y)
LUG_Z0  = 40;                  // bas du chanfrein à 45° (au-dessus de l'ouverture du tiroir)
PEG_D   = 3.6;                 // picot de la sangle ; trous à 3,8
function lug_y0() = D + SLV_T;
function lug_zc() = H_BASE - 1.5 - LUG_TUN[0] / 2;
module sleeve_lug(xc) {
    y0 = lug_y0(); ye = y0 + LUG_TUN[1] + 3;
    translate([xc - LUG_L / 2, 0, 0]) difference() {
        rotate([90, 0, 90]) linear_extrude(LUG_L)
            polygon([[y0 - 0.8, LUG_Z0], [ye, LUG_Z0 + (ye - y0 + 0.8)], [ye, H_BASE], [y0 - 0.8, H_BASE]]);
        translate([-1, y0, lug_zc() - LUG_TUN[0] / 2]) cube([LUG_L + 2, LUG_TUN[1], LUG_TUN[0]]);
        translate([LUG_L / 2, y0 + LUG_TUN[1] - 0.1, lug_zc()]) rotate([-90, 0, 0]) cylinder(d = PEG_D + 0.2, h = 5);
    }
}

/* ================= Poignée (sangle TPU, à plat) ================= */
// Longueur entre les trous centraux : écart des passants + mou pour la main.
HANDLE_SLACK = 20;
STRAP_TAIL   = 4 + LUG_L / 2 + (LUG_TUN[1] + 3 + STRAP[1]) + 3 + LUG_L / 2;   // du picot au trou
function strap_mid() = (LUG_X[1] - LUG_X[0]) + HANDLE_SLACK;
function strap_len() = strap_mid() + 2 * (STRAP_TAIL + 4);
module poignee() {
    L = strap_len();
    difference() {
        translate([0, -STRAP[0] / 2]) linear_extrude(STRAP[1]) rrect(L, STRAP[0], 4);
        // 3 trous de réglage de chaque côté (pas de 6 mm)
        for (e = [0, 1], k = [-1 : 1]) translate([e == 0 ? 4 + STRAP_TAIL + 6 * k : L - 4 - STRAP_TAIL - 6 * k, 0, -1])
            cylinder(d = PEG_D + 0.2, h = STRAP[1] + 2);
    }
    // picots aux deux bouts (traversent la paroi du passant puis la sangle)
    for (x = [4, L - 4]) translate([x, 0, STRAP[1] - 0.01]) {
        cylinder(d = PEG_D, h = 3 + STRAP[1] - 0.4);
        translate([0, 0, 3 + STRAP[1] - 0.4]) cylinder(d1 = PEG_D, d2 = PEG_D - 0.8, h = 0.4);
    }
}

/* ================= Pochette à cartes (TPU) ================= */
// 30 cartes NTAG215 au format carte bancaire (85,6 x 54, environ 0,9 mm chacune).
// Les cartes dépassent de 8 mm pour être saisies ; un capuchon s'emboîte par-dessus.
// Un passant au dos se glisse sur la poignée : les cartes voyagent avec la boîte.
POUCH_IN = [89, 29, 46];       // intérieur (X, Y, Z)
POUCH_T  = 2;
function pouch_out() = [POUCH_IN[0] + 2 * POUCH_T, POUCH_IN[1] + 2 * POUCH_T, POUCH_IN[2] + POUCH_T];
module pochette() {
    o = pouch_out();
    difference() {
        union() {
            linear_extrude(o[2]) rrect(o[0], o[1], 4);
            // passant pour la sangle, au dos
            translate([6, o[1] - 0.01, 0]) cube([o[0] - 12, LUG_TUN[1] + 2, 8 + LUG_TUN[0] + 2]);
        }
        translate([POUCH_T, POUCH_T, POUCH_T]) linear_extrude(o[2]) rrect(POUCH_IN[0], POUCH_IN[1], 2);
        translate([0, o[1], 8]) cube([o[0], LUG_TUN[1], LUG_TUN[0]]);
        // encoche pour le pouce, devant
        translate([o[0] / 2, -1, o[2]]) rotate([-90, 0, 0]) scale([1.4, 1, 1]) cylinder(r = 12, h = POUCH_T + 2);
    }
}
module pochette_capuchon() {
    o = pouch_out();
    h = 14 + 8 + 2;    // 14 mm d'emboîtement, 8 mm de cartes, 2 mm de marge
    difference() {
        linear_extrude(h + POUCH_T) offset(0.15 + POUCH_T) rrect(o[0], o[1], 4);
        translate([0, 0, POUCH_T]) linear_extrude(h + 1) offset(0.15) rrect(o[0], o[1], 4);
    }
}

/* ================= Cale d'inclinaison (sous la boîte, avant relevé) ================= */
// Incline la boîte de CALE_TILT vers l'arrière : l'écran regarde vers le visage de l'enfant.
// Prévue pour la coque souple (le pare-chocs y entre aussi, avec 2 mm de jeu).
// Le centre est ouvert : accès à l'interrupteur de la DinBase et aux aérations du fond.
CALE_TILT = 12;
CALE_MIN  = 2.5;       // épaisseur à l'arrière
CALE_RIM  = 8;         // hauteur du rebord au-dessus de l'assise
CALE_FIT  = SLV_CORNER + 0.5;   // poche à 4 mm de la base : coque souple + 0,5 mm de jeu
CALE_PIV  = D + CALE_FIT + 3;
module cale_frame() {   // repère boîte -> repère cale (assise sous la coque souple)
    translate([0, CALE_PIV, CALE_MIN]) rotate([-CALE_TILT, 0, 0]) translate([0, -CALE_PIV, SLV_T]) children();
}
module cale() {
    difference() {
        intersection() {
            cale_frame() translate([0, 0, -200]) linear_extrude(200 - SLV_T + CALE_RIM) offset(CALE_FIT + 3) outline();
            translate([-50, -50, 0]) cube([W + 100, D + 100, 100]);
        }
        cale_frame() translate([0, 0, -SLV_T]) linear_extrude(100) offset(CALE_FIT) outline();
        cale_frame() translate([0, 0, -300]) linear_extrude(400) outline(16);
        // évidement par-dessous : parois et assise de 3 mm (ponts de 23 mm au plus)
        intersection() {
            cale_frame() translate([0, 0, -300]) linear_extrude(300 - SLV_T - 3) difference() { offset(CALE_FIT) outline(); outline(19); }
            translate([-50, -50, -1]) cube([W + 100, D + 100, 100]);
        }
    }
}

module sl_cut_y(y0, p0, p1, r) {   // ouverture rectangulaire arrondie dans une face avant/arrière
    translate([0, y0, 0]) rotate([-90, 0, 0]) mirror([0, 1, 0]) linear_extrude(14) translate([p0[0], p0[1]]) rrect(p1[0] - p0[0], p1[1] - p0[1], r);
}

/* ================= Bride du module ================= */
module clamp() {
    difference() {
        union() {
            box_at([CLAMP_X[0] - 4, 36, 22.2], [80, 44, 26.2]);
            box_at([mX(-14), MOD_BACK + FOAM, 12], [mX(14), MOD_BACK + FOAM + 2.4, 50]);
            box_at([mX(-14), MOD_BACK + FOAM, 22.2], [mX(14), 44, 26.2]);
        }
        for (x = CLAMP_X) translate([x, 40, 20]) cylinder(d = M3_CLR, h = 10);
    }
}

/* ================= Poussoir du bouton d'alimentation ================= */
// Gros bouton marche : chapeau de 12 mm qui dépasse de 1 mm, tige glissée par l'extérieur,
// pointe à 0,5 mm du bouton de la CoreS3. Imperdable : une fourchette (pwr_clip) se clipse
// dans la gorge de la tige, à l'intérieur de la boîte (couvercle retiré). Elle bute contre
// le guide et empêche d'arracher le chapeau ; on ne la démonte qu'en ouvrant la boîte.
PWR_CAP = 12;
PWR_GROOVE = [12.6, 14.4];   // gorge (X) qui reçoit la fourchette
PWR_CLIP_T = 1.6;
module plunger() {
    translate([-1, PWR_C[0], PWR_C[1]]) rotate([0, 90, 0]) difference() {
        union() {
            cylinder(d = PWR_CAP, h = 2.2);                                          // chapeau (X -1 .. 1.2)
            cylinder(d = 6.0, h = PWR_GROOVE[0] + 1);                                // tige dans le guide
            translate([0, 0, PWR_GROOVE[0] + 1]) cylinder(d = 3.6, h = PWR_GROOVE[1] - PWR_GROOVE[0]);   // gorge
            translate([0, 0, PWR_GROOVE[1] + 1]) cylinder(d = 6.0, h = 0.6);         // épaulement
            translate([0, 0, PWR_GROOVE[1] + 1.6]) cylinder(d = 3.5, h = MX0 - 0.5 - PWR_GROOVE[1] - 0.6);
        }
        translate([0, 0, -0.01]) linear_extrude(0.5) {                               // pictogramme marche/arrêt
            difference() { circle(r = 3.4); circle(r = 2.5); translate([-1.2, 0]) square([2.4, 4]); }
            translate([-0.45, -0.3]) square([0.9, 4.0]);
        }
    }
}
// fourchette en U ouverte vers le bas, posée par le haut sur la gorge (PETG ou TPU 95A)
module pwr_clip() {
    translate([PWR_GROOVE[0] + 0.1, PWR_C[0], PWR_C[1]]) rotate([90, 0, 90]) linear_extrude(PWR_CLIP_T)
        difference() {
            translate([-5, -3.2]) rrect(10, 9.2, 1.5);
            translate([-1.6, -4]) square([3.2, 4]);               // entrée plus étroite : clipsage sur la gorge 3,6
            circle(d = 3.7, $fn = 32);
            polygon([[-2.6, -3.3], [2.6, -3.3], [1.6, -2.3], [-1.6, -2.3]]);   // chanfrein d'entrée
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
        if (with_ports)   // USB-C et 2 micro-HDMI, bord long du Pi tourné vers l'arrière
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

/* ================= Pièce d'essai (20 min) ================= */
module test_coupon() {
    difference() {
        union() {
            cube([70, 44, LID_T]);
            translate([52, 0, 0]) cube([18, 17, 12]);
        }
        translate([22, 22, -1]) cylinder(d = BTN_HOLE, h = LID_T + 2, $fn = 96);          // clip du bouton
        translate([42, 6, LID_T - CARD_DEPTH]) cube([8, 32, 3]);                      // épaisseur au-dessus du RFID
        translate([42, 6, -1]) cube([8, 32, RFID_RECESS + 1]);
        translate([51, 8.5, 6.5]) rotate([0, 90, 0]) linear_extrude(20) rrect_c(USB_HOLE[1], USB_HOLE[0], 3);  // tunnel USB-C
    }
}

/* ================= Références M5Stack ================= */
module m5_module_ref() {
    // repère module -> boîte : x -> X, y -> -Y, z -> -Z (rotation de 180° autour de X)
    multmatrix([[1, 0, 0, MXc], [0, -1, 0, WALL + M5_Y_FRONT], [0, 0, -1, MZc], [0, 0, 0, 1]]) {
        color("silver") import("ref/cores3_top.stl");
        color("tan") import("ref/dinbase.stl");
    }
}
module units_ref() {
    color("orange") translate([RFID_X() - RFID2_DIM[0] / 2, RFID_Y() - RFID2_DIM[1] / 2, H_BASE + DIFF_H - RFID_RECESS - RFID2_DIM[2] + RFID_RECESS])
        translate([0, 0, -0]) cube(RFID2_DIM);
    color("orange") translate(HUB_POS + [0.2, 0, 0]) cube([HUB_DIM[2], HUB_DIM[0], HUB_DIM[1]]);
    color("orange") translate(PBHUB_POS + [0.2, 0, 0]) cube([PBHUB_DIM[2], PBHUB_DIM[0], PBHUB_DIM[1]]);
    for (x = BTN_X) color("dimgray") translate([x, BTN_Y, H_BASE + DIFF_H - BTN_DEPTH]) cylinder(d = 26, h = BTN_DEPTH);
    color("dimgray") translate([PARLE[0], PARLE[1], H_BASE + DIFF_H - BTN_DEPTH]) cylinder(d = 26, h = BTN_DEPTH);
    for (p = concat([for (x = BTN_X) [x, BTN_Y]], [PARLE])) color("dimgray") translate([p[0], p[1], H_BASE + DIFF_H - 6]) cylinder(d = BTN_NUT, h = 6);
    for (x = BTN_X) color("#3b6e8f") translate([x, BTN_Y, H_TOTAL]) cylinder(d = BTN_BEZEL, h = 3);
    color("#c8553d") translate([PARLE[0], PARLE[1], H_TOTAL]) cylinder(d = BTN_BEZEL, h = 3);
    // Raspberry Pi (carte seule + radiateur)
    color("green") translate([PI_X0 + 2.5, D - WALL - 1 - PI_BOARD[1], FLOOR + 2 + PI_STANDOFF]) cube([PI_BOARD[0], PI_BOARD[1], 1.6]);
    color("#888") translate([PI_X0 + 20, D - WALL - 45, FLOOR + 2 + PI_STANDOFF + 1.6]) cube([40, 35, 14]);
    // haut-parleur 40 mm
    color("#444") translate([W - WALL - 2, SPK_POS[0], SPK_POS[1]]) rotate([0, -90, 0]) cylinder(d = SPK_D, h = 16);
}

module assembly() {
    color("#4a4f55") base();
    color("#e8e4da", 0.55) diffuser();
    color("#5c636b") lid();
    color("#2f3337") bumper();
    color("#777") clamp();
    color("#777") plunger();
    color("#777") pwr_clip();
    color("#777") pi_tray();
    color("#c9b6e4") theme_plate();
    if (show_ref) { m5_module_ref(); units_ref(); }
}

/* ================= Sélection (orientations d'impression) ================= */
if (part == "assembly") assembly();
else if (part == "base") base();
else if (part == "lid") translate([0, 0, -(H_BASE + DIFF_H)]) lid();
else if (part == "diffuser") translate([0, 0, -H_BASE]) diffuser();
else if (part == "bumper") translate([0, 0, SOCK_T]) bumper();
else if (part == "clamp") rotate([90, 0, 0]) translate([0, -(MOD_BACK + FOAM), 0]) clamp();
else if (part == "plunger") rotate([0, -90, 0]) translate([1, -PWR_C[0], -PWR_C[1]]) plunger();
else if (part == "pi_tray") rotate([-90, 0, 0]) translate([0, -(D + 2.5), 0]) pi_tray();
else if (part == "pi_blank") rotate([-90, 0, 0]) translate([0, -(D + 2.5), 0]) pi_blank();
else if (part == "test_coupon") test_coupon();
else if (part == "sleeve") translate([0, 0, SLV_T]) sleeve();
else if (part == "pwr_clip") rotate([0, 90, 0]) translate([-PWR_GROOVE[0] - 0.1 - PWR_CLIP_T, 0, 0]) pwr_clip();
else if (part == "poignee") poignee();
else if (part == "pochette") pochette();
else if (part == "pochette_capuchon") pochette_capuchon();
else if (part == "cale") cale();
else if (part == "theme_plate") rotate([-90, 0, 0]) translate([0, -PLATE_D, 0]) theme_plate();
else if (part == "module_ref") m5_module_ref();
else if (part == "units_ref") units_ref();
// pièces dans le repère de la boîte (pour vérifier les collisions)
else if (part == "lid_asm") lid();
else if (part == "diffuser_asm") diffuser();
else if (part == "bumper_asm") bumper();
else if (part == "clamp_asm") clamp();
else if (part == "plunger_asm") plunger();
else if (part == "pi_tray_asm") pi_tray();
else if (part == "theme_plate_asm") theme_plate();
else if (part == "sleeve_asm") sleeve();
else if (part == "pwr_clip_asm") pwr_clip();
