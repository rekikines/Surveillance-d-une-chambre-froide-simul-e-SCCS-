/**
 * @file    main.cpp
 *      Programme principal du système S.C.C.S.
 *          (Smart Cold Chain & Storage Monitoring System)
 
 */
#include <Arduino.h>
#include "config.h"
#include "sensors.h"
#include "controller.h"
#include "alarm.h"
#include "display.h"
#include "accessctl.h"
#include "alertlog.h"
#include "netlink.h"
#include "settings.h"

/* --- État partagé entre les modules ------------------------------------- */
static SensorData   data;                      ///< Dernières mesures
static SystemStatus status;                    ///< Décision courante

/* --- Suivi pour le journal série ---------------------------------------- */
static SystemState  lastState = ST_NORMAL;     ///< État au tour précédent
static AlarmCause   lastCause = CAUSE_NONE;    ///< Cause au tour précédent
static uint32_t     lastLog   = 0;             ///< Instant de la dernière ligne [MES]

/**    Affiche l'état complet du système (commande « status »). */
static void printStatus() {
  Serial.printf("[STA] etat=%s cause=%s froid=%d gaz=%dppm (%dmV) acq=%s porte=%s (%lus) wifi=%d mqtt=%d\r\n",
                stateName(status.state), causeName(status.cause), status.cooling, data.gas, data.gasMv,
                status.acked ? accessUserName(status.ackedBy) : "non",
                data.doorOpen ? "OUVERTE" : "fermee", (unsigned long)status.doorOpenSec,
                netWifiUp(), netMqttUp());
}

/**    Affiche les seuils actifs (commande « show »). */
static void printThresholds() {
  Serial.printf("[CFG] on=%.1f off=%.1f crit=%.1f door=%lus gas=%uppm\r\n", thresholds.coolOn,
                thresholds.coolOff, thresholds.tempCrit, (unsigned long)thresholds.doorMaxS,
                (unsigned)thresholds.gasPpm);
}

/**
 *    Lit et exécute une commande reçue sur la liaison série (non bloquant).
 */
static void handleSerial() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  /* ---- Commandes sans argument ----------------------------------------- */
  if (cmd == "show")   { printThresholds(); return; }
  if (cmd == "status") { printStatus();     return; }
  if (cmd == "log")    { logPrint();        return; }
  if (cmd == "clearlog") { logClear(); Serial.print("[LOG] journal efface\r\n"); return; }
  if (cmd == "gascal") {                         // nouvelle calibration du capteur de gaz
    sensorsRecalibrateGas();
    Serial.print("[GAZ] etalonnage en cours (3 s), remettez le curseur du MQ-2 a 400 ppm\r\n");
    return;
  }
  if (cmd == "defaults") {                       // retour aux valeurs d'usine
    settingsReset();
    Serial.print("[CFG] valeurs par defaut restaurees et sauvegardees\r\n");
    printThresholds();
    return;
  }
  if (cmd == "reboot") {                         // utile pour vérifier la persistance EEPROM
    Serial.print("[SCCS] redemarrage...\r\n");
    Serial.flush();
    ESP.restart();
  }

  /* ---- Commandes de réglage « nom=valeur » ------------------------------ */
  const int eq = cmd.indexOf('=');
  if (eq < 0) {
    Serial.print("[CFG] commandes: show | status | log | clearlog | defaults | reboot | gascal | on= | off= | crit= | door= | gas=\r\n");
    return;
  }
  const String key = cmd.substring(0, eq);
  const float  v   = cmd.substring(eq + 1).toFloat();

  // Chaque réglage est refusé s'il rend les seuils incohérents (ex. arrêt >= démarrage)
  if      (key == "on"   && v > thresholds.coolOff)  thresholds.coolOn   = v;
  else if (key == "off"  && v < thresholds.coolOn)   thresholds.coolOff  = v;
  else if (key == "crit" && v > thresholds.coolOn)   thresholds.tempCrit = v;
  else if (key == "door" && v >= 1)                  thresholds.doorMaxS = (uint32_t)v;
  else if (key == "gas"  && v >= GAS_PPM_MIN_SET && v <= GAS_PPM_MAX) thresholds.gasPpm = (uint16_t)v;
  else { Serial.print("[CFG] valeur refusee\r\n"); return; }

  settingsSave();                                // le réglage survit désormais au redémarrage
  Serial.print("[CFG] OK (sauvegarde en EEPROM)\r\n");
}

/**
 *    Traite un passage de badge : acquittement, refus ou verrouillage.
 * @param ev  Événement renvoyé par accessUpdate().
 */
static void handleBadge(AccessEvent ev) {
  char detail[64];
  if (ev == ACC_GRANTED) {
    const char *who = accessUserName(accessLastUser());
    if (controllerAcknowledge(status, accessLastUser())) {
      Serial.printf("[ACC] alarme acquittee par %s (%s)\r\n", who, accessLastUid());
      snprintf(detail, sizeof(detail), "acquittee par %s", who);
      netEvent("alarm_ack", detail);
    } else {
      Serial.printf("[ACC] badge %s valide (aucune alarme a acquitter)\r\n", who);
      snprintf(detail, sizeof(detail), "badge %s", who);
      netEvent("access_ok", detail);
    }
  } else if (ev == ACC_DENIED) {
    Serial.printf("[ACC] badge inconnu %s : acces refuse\r\n", accessLastUid());
    snprintf(detail, sizeof(detail), "badge inconnu %s", accessLastUid());
    netEvent("access_denied", detail);
  } else if (ev == ACC_LOCKED) {
    Serial.print("[ACC] lecteur verrouille temporairement\r\n");
    netEvent("access_locked", "trop de badges refuses");
  }
}

/**    Initialisation unique au démarrage de la carte. */
void setup() {
  Serial.begin(115200);
  controllerBegin();                             // seuils par défaut...
  const bool fromEeprom = settingsBegin();       // ...remplacés par ceux de l'EEPROM s'ils sont valides
  sensorsBegin();
  alarmBegin();
  displayBegin();
  accessBegin();
  logBegin();
  Serial.print("[SCCS] demarrage\r\n");
  Serial.printf("[CFG] seuils charges depuis %s\r\n", fromEeprom ? "l'EEPROM" : "les valeurs par defaut");
  printThresholds();
  logPrint();                                    // alertes conservées depuis les démarrages précédents
  netBegin();                                    // WiFi / MQTT / ThingSpeak dans une tâche séparée
}

/**    Boucle principale : s'exécute en continu, sans jamais attendre. */
void loop() {
  sensorsUpdate(data);                           // 1. acquisition des capteurs
  controllerUpdate(data, status);                // 2. décision (seuils, états, alarmes)

  const AccessEvent ev = accessUpdate();         // 3. badge RFID éventuel
  if (ev != ACC_NONE) handleBadge(ev);

  logUpdate(data, status);                       // 4. journal des alertes (NVS)
  alarmUpdate(status);                           // 5. LED, LED RGB et buzzer
  displayUpdate(data, status);                   // 6. afficheur LCD
  netPublish(data, status);                      // 7. instantané pour la tâche réseau (non bloquant)
  handleSerial();                                // 8. commandes de l'utilisateur

  // Journal série : une ligne à chaque changement d'état, et une mesure toutes les 2 s
  if (status.state != lastState || status.cause != lastCause || millis() - lastLog > 2000) {
    lastLog = millis();
    if (status.state != lastState || status.cause != lastCause) {
      Serial.printf("[EVT] %s -> %s (cause %s)\r\n", stateName(lastState), stateName(status.state), causeName(status.cause));
      char detail[64];
      snprintf(detail, sizeof(detail), "%s -> %s (%s)", stateName(lastState), stateName(status.state), causeName(status.cause));
      netEvent("state", detail);                 // publié aussi sur MQTT
    }
    Serial.printf("[MES] Tstock=%.1f Tamb=%.1f H=%.0f%% porte=%s lum=%d gaz=%dppm (%dmV) froid=%d\r\n",
                  data.tempStorage, data.tempAmb, data.humidity,
                  data.doorOpen ? "OUVERTE" : "fermee", data.light, data.gas, data.gasMv, status.cooling);
    lastState = status.state;
    lastCause = status.cause;
  }
}
