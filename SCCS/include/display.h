/**
 * @file    display.h
 * @brief   Interface du module d'affichage sur le LCD 16x2.
 */
#pragma once
#include "sensors.h"
#include "controller.h"

/** @brief Initialise le LCD, son rétroéclairage et le caractère personnalisé « ° ». */
void displayBegin();

/**
 * @brief Rafraîchit l'écran (au plus toutes les 500 ms).
 * @param d  Mesures courantes.
 * @param s  État du système.
 */
void displayUpdate(const SensorData &d, const SystemStatus &s);
