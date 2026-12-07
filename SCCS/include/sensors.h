/**
 * @file    sensors.h
 * @brief   Interface du module d'acquisition des capteurs.
 *
 * Le module lit les cinq entrées du système (DS18B20, DHT22, porte, LDR, MQ-2)
 * sans jamais bloquer : chaque capteur est interrogé à sa propre cadence.
 */
#pragma once
#include <Arduino.h>

/** @brief Dernières mesures disponibles, partagées avec les autres modules. */
struct SensorData {
  float tempStorage = NAN;   ///< Température de stockage DS18B20 (°C) : mesure de référence
  bool  tempValid   = false; ///< false si le capteur est absent ou la valeur incohérente
  float tempAmb     = NAN;   ///< Température ambiante DHT22 (°C)
  float humidity    = NAN;   ///< Humidité ambiante DHT22 (%)
  bool  doorOpen    = false; ///< true si la porte est ouverte (après anti-rebond)
  int   light       = 0;     ///< Luminosité brute du LDR (0..4095), information de contexte
  int   gas         = 0;     ///< Concentration de gaz estimée (ppm) ; vaut GAS_PPM_AIR au repos
  int   gasMv       = 0;     ///< Tension filtrée à la sortie du MQ-2, (mV)
  bool  gasReady    = false; ///< true une fois l'étalonnage en air sain terminé
  bool  gasFault    = false; ///< true si la sortie du MQ-2 reste à ~0 V (capteur non alimenté ou non relié)
};

/** @brief Configure les broches, l'interruption de la porte et les bibliothèques des capteurs. */
void sensorsBegin();

/**
 * @brief Met à jour les mesures (appel à chaque tour de loop()).
 * @param d  Structure remplie avec les mesures les plus récentes.
 */
void sensorsUpdate(SensorData &d);

/** @brief Relance l'étalonnage du MQ-2 en air sain (commande série « gascal »). */
void sensorsRecalibrateGas();
