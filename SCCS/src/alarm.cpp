/**
 * @file    alarm.cpp
 *      Signalisation lumineuse et sonore du système.
 *

 */
#include "alarm.h"
#include "config.h"


#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  #define CORE3 1
#else
  #define CORE3 0
#endif

/* --- Timer matériel de clignotement ------------------------------------- */
static hw_timer_t   *blinkTimer = nullptr;   ///< Timer 0 de l'ESP32
static volatile bool blinkPhase = false;     ///< Alterne à chaque interruption du timer
static AlarmCause    lastCause  = CAUSE_NONE;///< Cause à l'appel précédent

/**    ISR du timer : inverse la phase de clignotement (volontairement minimale). */
static void IRAM_ATTR onBlinkTimer() { blinkPhase = !blinkPhase; }

/**
 *    Donne la demi-période de clignotement associée à une cause d'alarme.
 * @param c  Cause de l'alarme.
 * @return   Durée en microsecondes.
 */
static uint32_t blinkPeriod(AlarmCause c) {
  switch (c) {
    case CAUSE_TEMP:   return BLINK_TEMP_US;
    case CAUSE_GAS:    return BLINK_GAS_US;
    case CAUSE_SENSOR: return BLINK_SENSOR_US;
    default:           return BLINK_DOOR_US;
  }
}

/**    Programme une nouvelle période du timer et le remet à zéro. */
static void setBlinkPeriod(uint32_t us) {
#if CORE3
  timerAlarm(blinkTimer, us, true, 0);
#else
  timerAlarmWrite(blinkTimer, us, true);
#endif
  timerWrite(blinkTimer, 0);
}

/**    Active ou coupe la tonalité de 2 kHz du buzzer (PWM matériel LEDC). */
static void buzzer(bool on) {
#if CORE3
  ledcWriteTone(PIN_BUZZER, on ? 2000 : 0);
#else
  ledcWriteTone(CH_BUZZER, on ? 2000 : 0);
#endif
}

/**    Allume la LED RGB avec les composantes données (couleurs primaires et mélanges). */
static void rgbSet(bool r, bool g, bool b) {
  digitalWrite(PIN_RGB_R, r);
  digitalWrite(PIN_RGB_G, g);
  digitalWrite(PIN_RGB_B, b);
}

/**
 *    Choisit la couleur de la LED RGB.
 *
 *  Hors alarme (couleur fixe)         : NORMAL vert, COOLING cyan, DOOR_OPEN jaune.
 *  En alarme (couleur clignotante)    : TEMP rouge, GAZ blanc, PORTE jaune, CAPTEUR magenta.
 *
 * @param s  État courant du système.
 */
static void rgbColor(const SystemStatus &s) {
  if (s.state != ST_ALARM) {
    switch (s.state) {
      case ST_NORMAL:    rgbSet(0, 1, 0); break;   // vert
      case ST_COOLING:   rgbSet(0, 1, 1); break;   // cyan
      default:           rgbSet(1, 1, 0); break;   // jaune fixe : porte ouverte
    }
    return;
  }
  if (!blinkPhase) { rgbSet(0, 0, 0); return; }    // phase « éteinte » du clignotement
  switch (s.cause) {
    case CAUSE_TEMP:   rgbSet(1, 0, 0); break;     // rouge
    case CAUSE_GAS:    rgbSet(1, 1, 1); break;     // blanc
    case CAUSE_DOOR:   rgbSet(1, 1, 0); break;     // jaune clignotant
    default:           rgbSet(1, 0, 1); break;     // magenta : capteur indisponible
  }
}

void alarmBegin() {
  pinMode(PIN_LED_OK, OUTPUT);
  pinMode(PIN_LED_COOL, OUTPUT);
  pinMode(PIN_LED_ALARM, OUTPUT);
  pinMode(PIN_RGB_R, OUTPUT);
  pinMode(PIN_RGB_G, OUTPUT);
  pinMode(PIN_RGB_B, OUTPUT);

  // PWM matériel (LEDC) : uniquement pour générer la tonalité du buzzer
#if CORE3
  ledcAttach(PIN_BUZZER, 2000, 8);
#else
  ledcSetup(CH_BUZZER, 2000, 8);
  ledcAttachPin(PIN_BUZZER, CH_BUZZER);
#endif
  buzzer(false);

  // Timer matériel dont le tick vaut 1 µs ; période initiale = alarme de porte
#if CORE3
  blinkTimer = timerBegin(1000000);
  timerAttachInterrupt(blinkTimer, &onBlinkTimer);
  timerAlarm(blinkTimer, BLINK_DOOR_US, true, 0);
#else
  blinkTimer = timerBegin(0, 80, true);                // prescaler 80 : 80 MHz / 80 = 1 MHz
  timerAttachInterrupt(blinkTimer, &onBlinkTimer, true);
  timerAlarmWrite(blinkTimer, BLINK_DOOR_US, true);    // true = rechargement automatique
  timerAlarmEnable(blinkTimer);
#endif
}

void alarmUpdate(const SystemStatus &s) {
  // Rythme de clignotement adapté à la cause (n'est reprogrammé qu'en cas de changement)
  if (s.cause != lastCause) {
    lastCause = s.cause;
    if (s.cause != CAUSE_NONE) setBlinkPeriod(blinkPeriod(s.cause));
  }

  const bool alarm = (s.state == ST_ALARM);

  // LED d'état : verte (normal), bleue (compresseur), rouge clignotante (alarme)
  digitalWrite(PIN_LED_OK,    s.state == ST_NORMAL);
  digitalWrite(PIN_LED_COOL,  s.cooling);
  digitalWrite(PIN_LED_ALARM, alarm ? blinkPhase : LOW);

  // LED RGB : couleur selon l'état ou la cause
  rgbColor(s);

  // Buzzer : intermittent, coupé dès que l'alarme est acquittée par un badge
  buzzer(alarm && !s.acked && blinkPhase);
}
