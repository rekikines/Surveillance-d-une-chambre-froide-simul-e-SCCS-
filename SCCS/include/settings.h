/**
 * @file    settings.h
 * @brief   Interface de la sauvegarde des seuils en EEPROM.
 */
#pragma once
#include <Arduino.h>

/**
 * @brief Charge les seuils depuis l'EEPROM.
 * @return true si des seuils valides ont été trouvés, false si les valeurs par défaut sont conservées.
 */
bool settingsBegin();

/** @brief Enregistre les seuils actifs (variable `thresholds`) en EEPROM. */
void settingsSave();

/** @brief Restaure les valeurs par défaut de config.h et les enregistre. */
void settingsReset();
