// m5stack_cotes.scad — cotes relevées sur les modèles 3D officiels M5Stack
//
// Source : https://github.com/m5stack/M5_Hardware (commit 1f54026, 15/12/2026)
//   Products/K128_CoreS3/Structures/CoreS3.stl   (coque CoreS3 + DinBase assemblées)
//   Products/U031-B_Unit_RFID2/Structures/*.stl
//   Products/U041-B_Unit_PbHub_v1.1/Structures/*.stl
//   Products/U006_Unit_Hub/Structures/*.stl
// Les ouvertures ont été mesurées par lancer de rayons sur ces maillages
// (script tools/relever_ouvertures.py), pas recopiées d'une photo.
//
// Repère « module » (celui des STL officiels, en mm) :
//   x : de gauche (-27) à droite (+27), écran vu de face
//   y : épaisseur ; +11.2 = face avant (verre), -20.3 = dos de la DinBase
//   z : de haut (-27) en bas (+27) de l'écran
// Le nom des faces (gauche, bas…) suit la doc M5Stack : bouton d'alimentation
// « à gauche », bouton reset « en bas », caméra sous l'écran.

M5_W        = 54.0;   // largeur et hauteur de la CoreS3 (et de la DinBase)
M5_Y_FRONT  = 11.2;   // face avant (verre)
M5_Y_BACK   = -20.3;  // dos de la DinBase
M5_DEPTH    = M5_Y_FRONT - M5_Y_BACK;   // 31.5 mm, comme la fiche « 69 x 54 x 31.5 »
M5_RIM      = 1.6;    // largeur du bord plastique autour du verre (25.4 -> 27.0)
M5_GLASS    = 50.8;   // ouverture du bord avant : verre visible (écran, caméra, capteur)

// Pattes DIN : 4 pattes coulissantes dépassent de 7.6 mm en haut et en bas
// (z = ±34.6) à l'arrière (y -20.3 .. -14.8). Elles doivent être rentrées.
M5_DIN_EAR  = 7.6;

// Ouvertures, [x0, x1] ou [z0, z1] sur la face, puis [y0, y1].
// Face GAUCHE (x = -27) : bouton d'alimentation, USB-C, Port A (rouge, I2C)
M5_PWR_Z    = [-16.6, -9.2];  M5_PWR_Y  = [-1.8, 7.0];   // languette souple en U
M5_USBC_Z   = [-4.4, 4.6];    M5_USBC_Y = [1.6, 4.8];    // 9.0 x 3.2 (prise USB-C)
M5_PORTA_Z  = [9.0, 19.2];    M5_PORTA_Y= [-0.4, 4.8];   // 10.2 x 5.2 (Grove)
// Face DROITE (x = +27) : grille du haut-parleur 1 W (3 rangées de trous de 1 mm)
M5_SPK_Z    = [-16.0, 6.5];   M5_SPK_Y  = [1.8, 4.8];
// Face HAUT (z = -27) : Port B (noir) et Port C (bleu) de la DinBase
M5_PORTB_X  = [-16.0, -5.8];  M5_PORTC_X= [6.0, 16.2];  M5_PORTBC_Y = [-9.4, -4.2];
M5_TOP_ROUND_X = [-9.2, -2.6]; M5_TOP_ROUND_Y = [-2.4, 3.8]; // pièce ronde (micro ? à vérifier)
// Face BAS (z = +27) : microSD, reset, prise DC 9-24 V, interrupteur, trous LEGO
M5_SD_X     = [-12.8, -0.2];  M5_SD_Y   = [2.4, 4.2];
M5_RST_X    = [10.6, 17.6];   M5_RST_Y  = [0.6, 7.2];    // languette souple en C
M5_SLOTS_X  = [5.2, 8.2];     M5_SLOTS_Y= [-2.2, 0.8];   // 2 fentes 1 x 3 (micro ? à vérifier)
M5_DC_X     = [-15.0, -4.8];  M5_DC_Y   = [-11.2, -4.2]; // prise DC5521
M5_SW_X     = [8.0, 12.2];    M5_SW_Y   = [-8.2, -6.0];  // interrupteur général de la DinBase

// Unités M5Stack (boîtiers complets)
RFID2_DIM   = [48, 24, 8];    // U031-B, lit à moins de 2 cm, face « logo » = antenne
PBHUB_DIM   = [48, 24, 8];    // U041-B v1.1
HUB_DIM     = [32, 24, 8];    // U006 (répartiteur Grove 1 -> 3)
