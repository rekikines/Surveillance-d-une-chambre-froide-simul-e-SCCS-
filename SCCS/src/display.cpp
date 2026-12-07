/**
 * @file    display.cpp
 *      Affichage des mesures et de l'état sur le LCD 16x2 (bus I2C).

 */
#include "display.h"
#include "config.h"
#include "accessctl.h"
#include <LiquidCrystal_I2C.h>

static LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);   ///< Afficheur 16 colonnes x 2 lignes
static uint32_t lastDraw = 0;                    ///< Instant du dernier rafraîchissement

/** Motif 5x8 du symbole degré, stocké dans la CGRAM du LCD à l'emplacement 1. */
static uint8_t degreeChar[8] = {0x06, 0x09, 0x09, 0x06, 0x00, 0x00, 0x00, 0x00};
#define DEG "\x01"   // code du caractère personnalisé dans les chaînes formatées

/**
 *    Écrit un texte sur une ligne en le complétant par des espaces (efface l'ancien contenu).
 * @param row  Numéro de ligne (0 ou 1).
 * @param txt  Texte à afficher (tronqué à 16 caractères).
 */
static void printLine(uint8_t row, const char *txt) {
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", txt);      // « %-16s » complète à droite avec des espaces
  lcd.setCursor(0, row);
  for (int i = 0; i < 16; i++) lcd.write((uint8_t)buf[i]);
}

void displayBegin() {
  lcd.init();
  lcd.backlight();
  lcd.createChar(1, degreeChar);                 // enregistre le symbole « ° »
  printLine(0, "S.C.C.S. demarre");
  printLine(1, "ESP32 / Wokwi");
}

void displayUpdate(const SensorData &d, const SystemStatus &s) {
  if (millis() - lastDraw < PERIOD_DISPLAY_MS) return;   // limite la fréquence de rafraîchissement
  lastDraw = millis();

  char l1[24], l2[24];
  const float amb = isnan(d.tempAmb)  ? 0.0f : d.tempAmb;
  float hum = isnan(d.humidity) ? 0.0f : d.humidity;
  if (hum > 99.0f) hum = 99.0f;                 // 2 chiffres maximum pour tenir sur 16 colonnes

  /* ---- Ligne 1 : températures, ou état d'initialisation / capteur absent -- */
  if (d.tempValid) snprintf(l1, sizeof(l1), "S:%4.1f" DEG "C A:%3.0f" DEG "C", d.tempStorage, amb);
  else             snprintf(l1, sizeof(l1), millis() < SENSOR_GRACE_MS ? "S:--.-C  INIT..." : "S:--.-C CAPTEUR?");

  /* ---- Ligne 2 : état du système ---------------------------------------- */
  switch (s.state) {
    case ST_NORMAL:
      if (d.gasReady) snprintf(l2, sizeof(l2), "NORMAL H%2.0f G%d", hum, d.gas);   // gaz en ppm estimés
      else if (d.gasFault) snprintf(l2, sizeof(l2), "NORMAL H%2.0f G--", hum);    // MQ-2 sans signal : câblage à vérifier
      else            snprintf(l2, sizeof(l2), "NORMAL H%2.0f G..", hum);         // étalonnage du MQ-2 en cours
      break;
    case ST_COOLING:   snprintf(l2, sizeof(l2), "REFROIDISSEMENT"); break;
    case ST_DOOR_OPEN: snprintf(l2, sizeof(l2), "PORTE OUV. %lus", (unsigned long)s.doorOpenSec); break;
    default:           // ST_ALARM : message selon la cause, « ACQUITTE » une fois le badge présenté
      switch (s.cause) {
        case CAUSE_TEMP: snprintf(l2, sizeof(l2), s.acked ? "ACQUITTE: TEMP"  : "ALARME:TEMP HAUT"); break;
        case CAUSE_DOOR: snprintf(l2, sizeof(l2), s.acked ? "ACQUITTE: PORTE" : "ALARME: PORTE");    break;
        case CAUSE_GAS:  snprintf(l2, sizeof(l2), s.acked ? "ACQUITTE: GAZ"   : "ALARME: GAZ");      break;
        default:         snprintf(l2, sizeof(l2), s.acked ? "ACQUITTE: CAPT." : "ALARME: CAPTEUR");  break;
      }
  }

  // Un message récent du lecteur RFID (badge accepté, refusé, verrouillage) a la priorité
  const char *badgeMsg = accessMessage();
  printLine(0, l1);
  printLine(1, badgeMsg ? badgeMsg : l2);
}
