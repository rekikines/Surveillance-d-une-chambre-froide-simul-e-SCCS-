/**
 * @file    sensors.cpp
 *      Acquisition non bloquante des capteurs.
 *

 */
#include "sensors.h"
#include "config.h"
#include <OneWire.h>
#include <DallasTemperature.h>
#include <DHT.h>
#include <math.h>

/* --- Objets des bibliothèques ------------------------------------------- */
static OneWire           oneWire(PIN_DS18B20);   ///< Bus 1-Wire du DS18B20
static DallasTemperature ds18(&oneWire);         ///< Pilote du DS18B20
static DHT               dht(PIN_DHT22, DHT22);  ///< Pilote du DHT22

/* --- État interne du DS18B20 / DHT22 ------------------------------------ */
static uint32_t lastTempReq = 0;     ///< Instant de la dernière demande de conversion
static uint32_t lastDht     = 0;     ///< Instant de la dernière lecture du DHT22
static bool     convPending = false; ///< true : une conversion DS18B20 est en cours

/* --- Détection de la porte par interruption ----------------------------- *
 * Les variables écrites dans l'ISR et lues dans loop() sont déclarées
 * « volatile » pour éviter que le compilateur les garde dans un registre.   */
static volatile bool     doorEdge     = false; ///< Un front a été détecté
static volatile uint32_t doorEdgeTime = 0;     ///< Instant du dernier front (ms)
static bool              doorState    = false; ///< État stable de la porte

/* --- Capteur de gaz : filtre, étalonnage et conversion ------------------ */
static float    gasMvFiltered = 0.0f;           ///< Tension du MQ-2 filtrée (mV)
static bool     gasInit       = false;          ///< Le filtre a reçu sa première mesure
static uint32_t gasLastMs     = 0;              ///< Instant du dernier calcul du filtre
static uint32_t gasCalibStart = GAS_SETTLE_MS;  ///< Début de la fenêtre d'étalonnage (ms)
static float    gasCalibSum   = 0.0f;           ///< Somme des tensions pendant l'étalonnage
static uint32_t gasCalibCnt   = 0;              ///< Nombre de mesures pendant l'étalonnage
static bool     gasCalibrated = false;          ///< true une fois la tension de référence connue
static float    gasRefMv      = 0.0f;           ///< Tension du MQ-2 en air sain (mV)

/**
 *    Routine d'interruption de la porte (front montant ou descendant).
 *
 * Elle reste volontairement minimale : elle note l'instant du front et
 * lève un drapeau. Le filtrage des rebonds est fait dans sensorsUpdate().
 */
static void IRAM_ATTR isrDoor() {
  doorEdgeTime = millis();
  doorEdge = true;
}

void sensorsBegin() {
  pinMode(PIN_DOOR, INPUT_PULLUP);              // contact ouvert = niveau haut
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_MQ2, INPUT);

  doorState = (digitalRead(PIN_DOOR) == HIGH);  // état initial de la porte
  attachInterrupt(digitalPinToInterrupt(PIN_DOOR), isrDoor, CHANGE);

  ds18.begin();
  ds18.setWaitForConversion(false);             // lecture asynchrone : jamais d'attente
  dht.begin();
}

void sensorsRecalibrateGas() {
  gasCalibrated = false;                 // l'alarme gaz est suspendue pendant l'étalonnage
  gasCalibSum   = 0.0f;
  gasCalibCnt   = 0;
  gasCalibStart = millis() + GAS_SETTLE_MS;  // pause pour laisser le filtre se stabiliser
}

/**
 *    Estime la concentration de gaz à partir de la tension à la sortie du MQ-2.
 */
static int gasPpmFromMv(float mv) {
  // On évite les divisions par zéro quand la tension est collée à 0 V ou à Vcc
  const float v    = constrain(mv,       50.0f, (float)GAS_VCC_MV - 50.0f);
  const float vRef = constrain(gasRefMv, 50.0f, (float)GAS_VCC_MV - 50.0f);
  const float rsRatio = ((GAS_VCC_MV - v) / v) / ((GAS_VCC_MV - vRef) / vRef);   // Rs / Rs_air
  const float ppm = GAS_PPM_AIR * powf(rsRatio, GAS_CURVE_B);
  return (int)constrain(ppm, 0.0f, (float)GAS_PPM_MAX);
}

void sensorsUpdate(SensorData &d) {
  const uint32_t now = millis();

  /* ---- 1. DS18B20 : demande de conversion puis lecture différée --------- */
  if (!convPending && now - lastTempReq >= PERIOD_TEMP_MS) {
    ds18.requestTemperatures();                 // lance la conversion (~750 ms)
    lastTempReq = now;
    convPending = true;
  } else if (convPending && now - lastTempReq >= 800) {
    const float t = ds18.getTempCByIndex(0);
    // -127 °C = capteur déconnecté ; on rejette aussi toute valeur hors plage du composant
    d.tempValid   = (t != DEVICE_DISCONNECTED_C && t > -55.0f && t < 125.0f);
    d.tempStorage = d.tempValid ? t : NAN;
    convPending   = false;
  }

  /* ---- 2. DHT22 : une lecture toutes les 2 s ---------------------------- */
  if (now - lastDht >= PERIOD_DHT_MS) {
    lastDht = now;
    const float t = dht.readTemperature();
    const float h = dht.readHumidity();
    if (!isnan(t)) d.tempAmb  = t;              // on garde l'ancienne valeur si la lecture échoue
    if (!isnan(h)) d.humidity = h;
  }

  /* ---- 3. Porte : après un front, attendre la fin des rebonds ----------- */
  if (doorEdge && (now - doorEdgeTime >= DEBOUNCE_MS)) {
    doorEdge  = false;
    doorState = (digitalRead(PIN_DOOR) == HIGH);  // HIGH = contact ouvert = porte ouverte
  }
  d.doorOpen = doorState;

  /* ---- 4. LDR : luminosité brute (information de contexte, non utilisée pour décider) ---- */
  d.light = analogRead(PIN_LDR);

  /* ---- 5. MQ-2 : tension filtrée, étalonnage en air sain, puis conversion en ppm ----      */
  const float adcMv = (float)analogRead(PIN_MQ2) * (float)ADC_FULL_SCALE_MV / 4095.0f;
  const float rawMv = adcMv * GAS_DIV_NUM / GAS_DIV_DEN;
  if (!gasInit) { gasMvFiltered = rawMv; gasInit = true; gasLastMs = now; }
  float alpha = (float)(now - gasLastMs) / (float)GAS_FILTER_TAU_MS;
  if (alpha > 1.0f) alpha = 1.0f;
  gasLastMs      = now;
  gasMvFiltered += (rawMv - gasMvFiltered) * alpha;
  d.gasMv = (int)gasMvFiltered;

  if (!gasCalibrated && now >= gasCalibStart) {
    if (now < gasCalibStart + GAS_CALIB_MS) {            // fenêtre d'étalonnage : on moyenne
      gasCalibSum += gasMvFiltered;
      gasCalibCnt++;
    } else if (gasCalibCnt > 0) {                        // fin : la tension de référence est connue
      const float ref = gasCalibSum / (float)gasCalibCnt;
      if (ref < GAS_MIN_REF_MV) {                        // sortie à ~0 V : alimentation ou câblage défectueux
        Serial.printf("[GAZ] ERREUR : sortie du MQ-2 = %d mV. Verifier VCC sur 3V3 et AOUT sur GPIO35.\r\n", (int)ref);
        d.gasFault = true;
        sensorsRecalibrateGas();                         // on réessaie : le câblage a peut-être été corrigé
      } else {
        gasRefMv      = ref;
        gasCalibrated = true;
        Serial.printf("[GAZ] etalonnage termine : reference = %d mV (= %d ppm)\r\n", (int)gasRefMv, GAS_PPM_AIR);
      }
    }
  }
  if (gasCalibrated) d.gasFault = false;
  d.gasReady = gasCalibrated;                            // alarme gaz possible seulement ensuite
  d.gas      = gasCalibrated ? gasPpmFromMv(gasMvFiltered) : GAS_PPM_AIR;
}
