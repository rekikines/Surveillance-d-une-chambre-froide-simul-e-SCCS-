/**
 * @file    settings.cpp
 *      Conservation des seuils de décision dans l'EEPROM.
 *

 */
#include "settings.h"
#include "config.h"
#include "controller.h"
#include <EEPROM.h>
#include <stddef.h>

/**    Image des seuils telle qu'elle est écrite en EEPROM. */
struct Stored {
  uint16_t magic;      ///< Marqueur de validité (0x5CC6)
  float    coolOn;     ///< Démarrage du refroidissement
  float    coolOff;    ///< Arrêt du refroidissement
  float    tempCrit;   ///< Température critique
  uint16_t doorMaxS;   ///< Durée maximale d'ouverture de la porte
  uint16_t gasPpm;     ///< Seuil d'alarme gaz (ppm)
  uint16_t checksum;   ///< Somme de contrôle des octets précédents
};

static const uint16_t MAGIC = 0x5CC7;   // changé à chaque évolution du format : invalide les anciennes données

/**    Calcule la somme de contrôle d'une image (tous les octets sauf le champ checksum). */
static uint16_t checksumOf(const Stored &s) {
  const uint8_t *p = (const uint8_t *)&s;
  uint16_t sum = 0;
  for (size_t i = 0; i < offsetof(Stored, checksum); i++) sum += p[i];
  return sum;
}

bool settingsBegin() {
  EEPROM.begin(EEPROM_SIZE);                 // réserve et charge la zone EEPROM
  Stored s;
  EEPROM.get(0, s);                          // lecture de la structure à l'adresse 0
  if (s.magic != MAGIC || s.checksum != checksumOf(s)) return false;   // vierge ou corrompue

  // Les valeurs lues doivent aussi être cohérentes entre elles avant d'être adoptées
  if (!(s.coolOff < s.coolOn && s.coolOn < s.tempCrit && s.doorMaxS >= 1 && s.gasPpm >= GAS_PPM_MIN_SET)) return false;

  thresholds.coolOn   = s.coolOn;
  thresholds.coolOff  = s.coolOff;
  thresholds.tempCrit = s.tempCrit;
  thresholds.doorMaxS = s.doorMaxS;
  thresholds.gasPpm   = s.gasPpm;
  return true;
}

void settingsSave() {
  Stored s;
  memset(&s, 0, sizeof(s));                  // met aussi à zéro les octets de remplissage
  s.magic    = MAGIC;
  s.coolOn   = thresholds.coolOn;
  s.coolOff  = thresholds.coolOff;
  s.tempCrit = thresholds.tempCrit;
  s.doorMaxS = (uint16_t)thresholds.doorMaxS;
  s.gasPpm   = thresholds.gasPpm;
  s.checksum = checksumOf(s);
  EEPROM.put(0, s);                          // copie la structure en RAM
  EEPROM.commit();                           // écrit réellement en mémoire non volatile
}

void settingsReset() {
  controllerBegin();                         // retour aux valeurs par défaut de config.h
  settingsSave();
}
