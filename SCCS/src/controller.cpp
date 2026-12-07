/**
 * @file    controller.cpp
 *      Règles de décision du système S.C.C.S. et machine à états.
 *
 * Étapes à chaque appel de controllerUpdate() :
 *   1. chronométrer l'ouverture de la porte ;
 *   2. décider du refroidissement (hystérésis 6 °C / 4 °C) ;
 *   3. décider des alarmes (température, porte, gaz, capteur) ;
 *   4. couper le compresseur en cas de fuite de gaz (sécurité) ;
 *   5. en déduire la cause prioritaire puis l'état ALARM / DOOR_OPEN / COOLING / NORMAL.

 */
#include "controller.h"
#include "config.h"

Thresholds thresholds;                        ///< Seuils actifs

/* --- Mémoire des alarmes à hystérésis (conservée d'un appel au suivant) --- */
static bool       tempAlarm     = false;      ///< Alarme température active
static bool       gasAlarm      = false;      ///< Alarme gaz active
static bool       gasPending    = false;      ///< Le seuil de gaz est dépassé, confirmation en cours
static uint32_t   gasSince      = 0;          ///< Instant du premier dépassement du seuil de gaz (ms)
static bool       doorTiming    = false;      ///< Le chronomètre de porte tourne
static uint32_t   doorOpenSince = 0;          ///< Instant d'ouverture de la porte (ms)
static AlarmCause prevCause     = CAUSE_NONE; ///< Cause à l'appel précédent (détecte un changement)

void controllerBegin() {
  thresholds = { DEFAULT_COOL_ON, DEFAULT_COOL_OFF, DEFAULT_TEMP_CRIT,
                 DEFAULT_DOOR_MAX_S, DEFAULT_GAS_PPM };
}

void controllerUpdate(const SensorData &d, SystemStatus &s) {
  const uint32_t now = millis();

  /* ---- 1. Chronomètre de porte (non bloquant, basé sur millis()) -------- */
  if (d.doorOpen) {
    if (!doorTiming) { doorTiming = true; doorOpenSince = now; }  // début d'ouverture
    s.doorOpenSec = (now - doorOpenSince) / 1000;
  } else {
    doorTiming    = false;                                         // porte refermée : remise à zéro
    s.doorOpenSec = 0;
  }
  const bool doorAlarm = d.doorOpen && s.doorOpenSec >= thresholds.doorMaxS;

  /* ---- 2. Température : refroidissement et alarme avec hystérésis ------- */
  if (d.tempValid) {
    // Refroidissement : deux seuils distincts évitent les commutations répétées
    if (d.tempStorage >= thresholds.coolOn)       s.cooling = true;
    else if (d.tempStorage <= thresholds.coolOff) s.cooling = false;

    // Alarme : se déclenche au-dessus du seuil critique, cesse 1 °C plus bas
    if (d.tempStorage > thresholds.tempCrit)                         tempAlarm = true;
    else if (d.tempStorage < thresholds.tempCrit - TEMP_CRIT_HYST)   tempAlarm = false;
  } else {
    s.cooling = false;     // sans mesure fiable, on ne commande pas le compresseur
    tempAlarm = false;
  }

  /* ---- 3. Gaz : seuil en ppm, confirmation dans le temps, puis hystérésis ---  */
  if (d.gasReady) {
    if (d.gas >= (int)thresholds.gasPpm) {
      if (!gasPending) { gasPending = true; gasSince = now; }        // début du dépassement
      if (now - gasSince >= GAS_CONFIRM_MS) gasAlarm = true;         // dépassement confirmé
    } else {
      gasPending = false;                                            // retombé : on annule la confirmation
      if (d.gas < (int)thresholds.gasPpm * GAS_HYST_PCT / 100) gasAlarm = false;
    }
  } else {
    gasPending = false;
    gasAlarm   = false;
  }

  /* ---- Sécurité : le refroidissement est coupé tant que le gaz est présent ----  */
  if (gasAlarm) s.cooling = false;

  /* ---- 5. Cause prioritaire : gaz > capteur > température > porte ------- */
  // Le DS18B20 n'est déclaré absent qu'après un délai de grâce (première mesure lente)
  const bool sensorFault = !d.tempValid && now > SENSOR_GRACE_MS;
  if (gasAlarm)         s.cause = CAUSE_GAS;
  else if (sensorFault) s.cause = CAUSE_SENSOR;
  else if (tempAlarm)   s.cause = CAUSE_TEMP;
  else if (doorAlarm)   s.cause = CAUSE_DOOR;
  else                  s.cause = CAUSE_NONE;

  // Un acquittement ne vaut que pour la cause en cours : si elle change, il est annulé
  if (s.cause != prevCause) { s.acked = false; s.ackedBy = 0; prevCause = s.cause; }

  /* ---- 6. Machine à états : ALARM > DOOR_OPEN > COOLING > NORMAL -------- */
  if (s.cause != CAUSE_NONE) s.state = ST_ALARM;
  else if (d.doorOpen)       s.state = ST_DOOR_OPEN;
  else if (s.cooling)        s.state = ST_COOLING;
  else                       s.state = ST_NORMAL;
}

bool controllerAcknowledge(SystemStatus &s, uint8_t userId) {
  if (s.state == ST_ALARM && !s.acked) {
    s.acked   = true;
    s.ackedBy = userId;
    return true;
  }
  return false;            // rien à acquitter
}

const char *stateName(SystemState s) {
  switch (s) {
    case ST_NORMAL:    return "NORMAL";
    case ST_COOLING:   return "COOLING";
    case ST_DOOR_OPEN: return "DOOR_OPEN";
    default:           return "ALARM";
  }
}

const char *causeName(AlarmCause c) {
  switch (c) {
    case CAUSE_SENSOR: return "SENSOR";
    case CAUSE_TEMP:   return "TEMP";
    case CAUSE_DOOR:   return "DOOR";
    case CAUSE_GAS:    return "GAS";
    default:           return "-";
  }
}
