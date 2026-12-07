/**
 * @file    controller.h
 * @brief   Interface du contrôleur : règles de décision et machine à états.
 */
#pragma once
#include "sensors.h"

/** @brief États du système, par ordre croissant de priorité d'affichage. */
enum SystemState { ST_NORMAL, ST_COOLING, ST_DOOR_OPEN, ST_ALARM };

/** @brief Causes possibles de l'état ALARM. */
enum AlarmCause { CAUSE_NONE, CAUSE_SENSOR, CAUSE_TEMP, CAUSE_DOOR, CAUSE_GAS };

/** @brief Seuils de décision, modifiables à l'exécution (liaison série) et sauvegardés en EEPROM. */
struct Thresholds {
  float    coolOn;    ///< Démarrage du refroidissement (°C)
  float    coolOff;   ///< Arrêt du refroidissement (°C)
  float    tempCrit;  ///< Température critique (°C)
  uint32_t doorMaxS;  ///< Durée maximale d'ouverture de la porte (s)
  uint16_t gasPpm;    ///< Alarme gaz : concentration estimée déclenchant l'alarme (ppm)
};

/** @brief Résultat de la décision, lu par les modules de sortie. */
struct SystemStatus {
  SystemState state       = ST_NORMAL;   ///< État courant
  AlarmCause  cause       = CAUSE_NONE;  ///< Cause de l'alarme (CAUSE_NONE hors alarme)
  bool        cooling     = false;       ///< Compresseur simulé en marche
  bool        acked       = false;       ///< Alarme acquittée par un badge (buzzer coupé)
  uint8_t     ackedBy     = 0;           ///< Numéro du badge qui a acquitté (0 = personne)
  uint32_t    doorOpenSec = 0;           ///< Durée d'ouverture courante de la porte (s)
};

/** @brief Seuils actifs (définie dans controller.cpp). */
extern Thresholds thresholds;

/** @brief Charge les seuils par défaut de config.h. */
void controllerBegin();

/**
 * @brief Applique les règles de décision.
 * @param d  Mesures courantes (entrée).
 * @param s  État, cause et sorties à commander (sortie).
 */
void controllerUpdate(const SensorData &d, SystemStatus &s);

/**
 * @brief Acquitte l'alarme en cours (coupe le buzzer).
 * @param s       État du système.
 * @param userId  Numéro du badge qui acquitte.
 * @return true si une alarme a effectivement été acquittée.
 */
bool controllerAcknowledge(SystemStatus &s, uint8_t userId);

/** @brief Nom lisible d'un état (pour les journaux série et MQTT). */
const char *stateName(SystemState s);

/** @brief Nom lisible d'une cause d'alarme. */
const char *causeName(AlarmCause c);
