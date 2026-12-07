/**
 * @file    alertlog.cpp
 * @brief   Journal des 8 dernières alertes, conservé en mémoire non volatile (NVS).
 *
 * Une entrée est créée au début de chaque alarme et finalisée quand sa cause
 * disparaît. Le journal est un tampon circulaire : la plus ancienne alerte est
 * écrasée quand il est plein. Il est relu au démarrage.
 */
#include "alertlog.h"
#include "config.h"
#include "accessctl.h"
#include <Preferences.h>

/** @brief Une alerte enregistrée (20 octets). */
struct LogEntry {
  uint32_t seq;        ///< Numéro d'ordre de l'alerte
  uint32_t startSec;   ///< Début de l'alarme (secondes depuis le démarrage)
  uint32_t durSec;     ///< Durée de l'alarme (s)
  float    value;      ///< TEMP : température maxi ; PORTE : durée d'ouverture ; GAZ : concentration maxi (ppm)
  uint8_t  cause;      ///< AlarmCause
  uint8_t  ackBy;      ///< 0 = non acquittée, sinon numéro du badge qui a acquitté
  uint16_t boot;       ///< Numéro du démarrage de la carte pendant lequel l'alerte a eu lieu
};

static Preferences prefs;                 ///< Accès à l'espace NVS « sccs »
static LogEntry    entries[LOG_SIZE];     ///< Copie du journal en RAM
static uint8_t     head = 0;              ///< Prochaine case à écrire
static uint8_t     cnt  = 0;              ///< Nombre d'entrées valides
static uint32_t    seqNo  = 0;            ///< Dernier numéro d'ordre attribué
static uint16_t    bootNo = 0;            ///< Numéro du démarrage courant
static int         openIdx = -1;          ///< Entrée de l'alarme en cours (-1 si aucune)
static AlarmCause  prevCause = CAUSE_NONE;///< Cause à l'appel précédent

/** @brief Écrit le journal complet et ses index en mémoire NVS. */
static void save() {
  prefs.putBytes("log", entries, sizeof(entries));
  prefs.putUChar("head", head);
  prefs.putUChar("cnt", cnt);
  prefs.putULong("seq", seqNo);
}

void logBegin() {
  prefs.begin("sccs", false);
  bootNo = prefs.getUShort("boot", 0) + 1;       // compteur de démarrages
  prefs.putUShort("boot", bootNo);

  memset(entries, 0, sizeof(entries));
  head  = prefs.getUChar("head", 0);
  cnt   = prefs.getUChar("cnt", 0);
  seqNo = prefs.getULong("seq", 0);

  // Le journal n'est repris que s'il a la taille attendue et des index cohérents
  const bool ok = (prefs.getBytesLength("log") == sizeof(entries)) && head < LOG_SIZE && cnt <= LOG_SIZE;
  if (ok) prefs.getBytes("log", entries, sizeof(entries));
  else    { head = 0; cnt = 0; seqNo = 0; }       // mémoire vide ou invalide : on repart de zéro
}

void logUpdate(const SensorData &d, const SystemStatus &s) {
  const uint32_t nowS = millis() / 1000;

  /* ---- La cause d'alarme a changé : fermer l'ancienne entrée, ouvrir la nouvelle */
  if (s.cause != prevCause) {
    if (openIdx >= 0) {                           // l'ancienne cause disparaît
      entries[openIdx].durSec = nowS - entries[openIdx].startSec;
      save();
      openIdx = -1;
    }
    if (s.cause != CAUSE_NONE) {                  // une nouvelle alarme commence
      openIdx = head;
      entries[openIdx] = LogEntry{ ++seqNo, nowS, 0, 0.0f, (uint8_t)s.cause, 0, bootNo };
      head = (head + 1) % LOG_SIZE;
      if (cnt < LOG_SIZE) cnt++;
      save();
    }
    prevCause = s.cause;
  }

  /* ---- Alarme en cours : mettre à jour la valeur maximale et l'acquittement */
  if (openIdx >= 0) {
    LogEntry &e = entries[openIdx];
    if (s.cause == CAUSE_TEMP && d.tempValid && d.tempStorage > e.value) e.value = d.tempStorage;
    if (s.cause == CAUSE_GAS  && (float)d.gas > e.value)                 e.value = (float)d.gas;
    if (s.cause == CAUSE_DOOR) e.value = (float)s.doorOpenSec;
    if (s.acked && !e.ackBy) { e.ackBy = s.ackedBy ? s.ackedBy : 255; save(); }
  }
}

void logPrint() {
  Serial.printf("[LOG] %u alerte(s) en memoire (demarrage n%u)\r\n", cnt, bootNo);
  for (uint8_t i = 0; i < cnt; i++) {            // de la plus récente à la plus ancienne
    const int idx = (head + LOG_SIZE - 1 - i) % LOG_SIZE;
    const LogEntry &e = entries[idx];
    char extra[24] = "";
    if (e.cause == CAUSE_TEMP) snprintf(extra, sizeof(extra), "Tmax=%.1fC", e.value);
    if (e.cause == CAUSE_DOOR) snprintf(extra, sizeof(extra), "porte=%lus", (unsigned long)e.value);
    if (e.cause == CAUSE_GAS)  snprintf(extra, sizeof(extra), "gazmax=%dppm", (int)e.value);
    Serial.printf("[LOG] #%lu boot%u t=%lus cause=%s duree=%lus %s acq=%s%s\r\n",
                  (unsigned long)e.seq, e.boot, (unsigned long)e.startSec, causeName((AlarmCause)e.cause),
                  (unsigned long)e.durSec, extra, e.ackBy ? accessUserName(e.ackBy) : "non",
                  (idx == openIdx) ? " (en cours)" : "");
  }
}

void logClear() {
  memset(entries, 0, sizeof(entries));
  head = 0; cnt = 0; seqNo = 0; openIdx = -1;
  save();
}
