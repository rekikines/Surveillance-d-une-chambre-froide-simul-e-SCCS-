/**
 * @file    alertlog.h
 * @brief   Interface du journal des alertes en mémoire non volatile (NVS).
 */
#pragma once
#include "controller.h"
#include "sensors.h"

/** @brief Ouvre la mémoire NVS, compte le démarrage et recharge le journal. */
void logBegin();

/**
 * @brief Ouvre ou ferme les entrées du journal quand la cause d'alarme change.
 * @param d  Mesures (pour retenir la valeur maximale atteinte).
 * @param s  État du système.
 */
void logUpdate(const SensorData &d, const SystemStatus &s);

/** @brief Affiche le journal sur la liaison série, de la plus récente à la plus ancienne. */
void logPrint();

/** @brief Efface le journal. */
void logClear();
