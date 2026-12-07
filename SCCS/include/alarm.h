/**
 * @file    alarm.h
 * @brief   Interface du module de signalisation (LED, LED RGB, buzzer).
 */
#pragma once
#include "controller.h"

/** @brief Configure les sorties, le canal PWM du buzzer et le timer matériel de clignotement. */
void alarmBegin();

/**
 * @brief Commande toutes les sorties de signalisation selon l'état du système.
 * @param s  État courant (non bloquant, appelé à chaque tour de loop()).
 */
void alarmUpdate(const SystemStatus &s);
