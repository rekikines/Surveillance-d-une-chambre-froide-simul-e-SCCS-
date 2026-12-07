/**
 * @file    accessctl.cpp
 *      Contrôle d'accès par badge RFID (lecteur MFRC522 en SPI).
 *

 */
#include "accessctl.h"
#include "config.h"
#include <SPI.h>
#include <MFRC522.h>

static MFRC522 rfid(RFID_SS, RFID_RST);   ///< Pilote du lecteur

/**    Un utilisateur autorisé : un nom et l'UID de 4 octets de son badge. */
struct User { const char *name; byte uid[4]; };

/** Liste blanche des badges (cartes de démonstration de Wokwi). */
static const User users[] = {
  { "Responsable", {0x01, 0x02, 0x03, 0x04} },   // « Blue Card »
  { "Technicien",  {0x11, 0x22, 0x33, 0x44} },   // « Green Card » ; tout autre badge est refusé
};
static const uint8_t NUSERS = sizeof(users) / sizeof(users[0]);

/* --- État interne -------------------------------------------------------- */
static uint8_t  lastUser  = 0;      ///< Dernier badge autorisé (0 = inconnu)
static char     lastUid[24] = "";   ///< Dernier UID lu, en texte
static uint8_t  fails     = 0;      ///< Nombre de refus consécutifs
static uint32_t lockUntil = 0;      ///< Fin du verrouillage (ms)
static uint32_t msgUntil  = 0;      ///< Fin de l'affichage du message courant (ms)
static uint32_t lastPoll  = 0;      ///< Dernière scrutation (ms)
static char     msg[20]   = "";     ///< Message affiché sur le LCD

/**    Mémorise un message pour le LCD pendant ACCESS_MSG_MS. */
static void setMsg(const char *t) {
  snprintf(msg, sizeof(msg), "%s", t);
  msgUntil = millis() + ACCESS_MSG_MS;
}

void accessBegin() {
  SPI.begin();          // broches SPI par défaut : SCK 18, MISO 19, MOSI 23
  rfid.PCD_Init();
}

AccessEvent accessUpdate() {
  const uint32_t now = millis();
  if (now - lastPoll < RFID_POLL_MS) return ACC_NONE;   // scrutation périodique, pas à chaque tour
  lastPoll = now;

  // Aucun nouveau badge dans le champ du lecteur
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return ACC_NONE;

  /* ---- Conversion de l'UID en texte « 01:02:03:04 » --------------------- */
  lastUid[0] = 0;
  for (byte i = 0; i < rfid.uid.size && i < 7; i++) {
    char b[4];
    snprintf(b, sizeof(b), "%s%02X", i ? ":" : "", rfid.uid.uidByte[i]);
    strncat(lastUid, b, sizeof(lastUid) - strlen(lastUid) - 1);
  }

  /* ---- Recherche dans la liste blanche ---------------------------------- */
  lastUser = 0;
  if (rfid.uid.size == 4) {
    for (uint8_t i = 0; i < NUSERS; i++)
      if (memcmp(rfid.uid.uidByte, users[i].uid, 4) == 0) lastUser = i + 1;
  }
  rfid.PICC_HaltA();          
  rfid.PCD_StopCrypto1();

  /* ---- Décision --------------------------------------------------------- */
  if (now < lockUntil) { setMsg("VERROUILLE"); return ACC_LOCKED; }

  if (lastUser) {                                   // badge autorisé
    fails = 0;
    char buf[20];
    snprintf(buf, sizeof(buf), "OK: %s", users[lastUser - 1].name);
    setMsg(buf);
    return ACC_GRANTED;
  }
  if (++fails >= ACCESS_MAX_FAILS) {                // trop de badges inconnus : verrouillage
    fails = 0;
    lockUntil = now + ACCESS_LOCK_MS;
    setMsg("VERROUILLE 10s");
    return ACC_LOCKED;
  }
  setMsg("ACCES REFUSE");
  return ACC_DENIED;
}

uint8_t accessLastUser()        { return lastUser; }
const char *accessLastUid()     { return lastUid; }
const char *accessMessage()     { return (millis() < msgUntil) ? msg : nullptr; }

const char *accessUserName(uint8_t id) {
  if (id == 0) return "-";
  if (id <= NUSERS) return users[id - 1].name;
  return "?";
}
