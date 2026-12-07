/**
 * @file    netlink.h
 * @brief   Interface de la supervision à distance (WiFi, MQTT, ThingSpeak).
 *
 * Tout le réseau s'exécute dans une tâche FreeRTOS séparée ; ces fonctions ne
 * font que copier des données ou en mettre en file, sans jamais attendre.
 */
#pragma once
#include "sensors.h"
#include "controller.h"

/** @brief Crée la file d'événements et lance la tâche réseau (cœur 0). */
void netBegin();

/**
 * @brief Copie l'état courant pour la tâche réseau (non bloquant).
 * @param d  Mesures courantes.
 * @param s  État du système.
 */
void netPublish(const SensorData &d, const SystemStatus &s);

/**
 * @brief Met un événement en file pour publication immédiate sur MQTT.
 * @param type    Type d'événement (« state », « alarm_ack », « access_denied »…).
 * @param detail  Description libre.
 */
void netEvent(const char *type, const char *detail);

/** @brief true si le WiFi est connecté. */
bool netWifiUp();

/** @brief true si la connexion MQTT est établie. */
bool netMqttUp();
