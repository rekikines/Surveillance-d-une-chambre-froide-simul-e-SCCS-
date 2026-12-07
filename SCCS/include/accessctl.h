/**
 * @file    accessctl.h
 * @brief   Interface du contrôle d'accès par badge RFID.
 */
#pragma once
#include <Arduino.h>

/** @brief Résultat d'un passage de badge. */
enum AccessEvent {
  ACC_NONE,      ///< Aucun badge présenté
  ACC_GRANTED,   ///< Badge autorisé
  ACC_DENIED,    ///< Badge inconnu
  ACC_LOCKED     ///< Lecteur verrouillé (trop d'échecs) ou verrouillage qui vient de commencer
};

/** @brief Initialise le bus SPI et le lecteur MFRC522. */
void accessBegin();

/**
 * @brief Scrute le lecteur (non bloquant, une lecture toutes les 200 ms).
 * @return L'événement correspondant au badge éventuellement présenté.
 */
AccessEvent accessUpdate();

/** @brief Numéro (1..n) du dernier badge autorisé présenté, 0 s'il était inconnu. */
uint8_t accessLastUser();

/** @brief UID du dernier badge présenté, sous la forme « 01:02:03:04 ». */
const char *accessLastUid();

/** @brief Nom de l'utilisateur associé à un numéro (« - » pour 0). */
const char *accessUserName(uint8_t id);

/** @brief Message à afficher sur le LCD (ligne 2), ou nullptr s'il a expiré. */
const char *accessMessage();
