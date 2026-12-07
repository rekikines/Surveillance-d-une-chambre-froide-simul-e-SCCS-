/**
 * @file    config.h
 *      Configuration centralisée du projet S.C.C.S.
 *
 * Ce fichier regroupe, en un seul endroit, toutes les constantes du système :
 *  - le brochage de l'ESP32 (doit correspondre exactement à diagram.json) ;
 *  - les seuils de décision et les temporisations ;
 *  - les paramètres réseau et du journal.
 *
 * Modifier une valeur ici suffit : aucun nombre « magique » n'est écrit ailleurs
 * dans le programme.
 */
#pragma once

/* ===========================================================================
 *  1. BROCHAGE DE L'ESP32  
 * ======================================================================== */
#define PIN_DS18B20    15   ///< Bus OneWire du DS18B20 (température de stockage)
#define PIN_DHT22       4   ///< Données du DHT22 (température/humidité ambiantes)
#define PIN_DOOR       14   ///< Interrupteur de porte : INPUT_PULLUP, HIGH = ouverte
#define PIN_LDR        34   ///< Sortie analogique du module LDR (entrée seule)
#define PIN_MQ2        35   ///< Sortie analogique AOUT du MQ-2, alimenté en 3,3 V (entrée seule)

#define PIN_LED_OK     32   ///< LED verte  : fonctionnement normal
#define PIN_LED_COOL   26   ///< LED bleue  : compresseur simulé (refroidissement)
#define PIN_LED_ALARM  27   ///< LED rouge  : alarme (clignote via le timer matériel)
#define PIN_BUZZER     25   ///< Buzzer     : alarme sonore (tonalité par PWM matériel)

#define PIN_RGB_R      13   ///< LED RGB : composante rouge
#define PIN_RGB_G      33   ///< LED RGB : composante verte
#define PIN_RGB_B      17   ///< LED RGB : composante bleue

#define RFID_SS         5   ///< Lecteur MFRC522 : sélection de puce (SPI : SCK 18, MISO 19, MOSI 23)
#define RFID_RST       16   ///< Lecteur MFRC522 : broche de remise à zéro
#define LCD_ADDR     0x27   ///< Adresse I2C de l'afficheur LCD 16x2 (SDA 21, SCL 22)

/* ===========================================================================
 *  2. CANAL PWM DU BUZZER (LEDC)
 * ======================================================================== */
#define CH_BUZZER       0   ///< Canal LEDC utilisé pour générer la tonalité du buzzer

/* ===========================================================================
 *  3. SEUILS PAR DÉFAUT  
 * ======================================================================== */
#define DEFAULT_COOL_ON      6.0f   ///< Température de démarrage du refroidissement (°C)
#define DEFAULT_COOL_OFF     4.0f   ///< Température d'arrêt du refroidissement (°C)
#define DEFAULT_TEMP_CRIT    8.0f   ///< Température critique : déclenche l'alarme (°C)
#define DEFAULT_DOOR_MAX_S   30     ///< Durée maximale d'ouverture de la porte (s)
#define DEFAULT_GAS_PPM      1000   ///< Alarme gaz : concentration estimée à partir de laquelle l'alarme se déclenche (ppm)

#define TEMP_CRIT_HYST       1.0f   ///< Hystérésis : l'alarme cesse sous (critique - 1 °C)
#define SENSOR_GRACE_MS      6000   ///< Délai avant de déclarer le DS18B20 absent (1re mesure lente)


#define ADC_FULL_SCALE_MV    3300   ///< Tension pleine échelle de l'ADC de l'ESP32 (mV)
#define GAS_VCC_MV           3300   ///< Tension d'alimentation du MQ-2 (mV)
#define GAS_DIV_NUM          1      ///< Rapport du diviseur éventuel entre AOUT et l'ADC (1/1 = connexion directe)
#define GAS_DIV_DEN          1
#define GAS_MIN_REF_MV       100    ///< En dessous, la sortie est jugée absente (capteur non alimenté ou non relié)
#define GAS_PPM_AIR          400    ///< Concentration de référence en air sain = valeur initiale du curseur Wokwi (ppm)
#define GAS_CURVE_B          (-2.2f)///< Pente de la courbe de sensibilité du MQ-2 (propane / GPL), fiche technique
#define GAS_PPM_MAX          9999   ///< Valeur maximale affichée (ppm)
#define GAS_SETTLE_MS        2000   ///< Attente après le démarrage avant l'étalonnage : le temps de stabiliser le filtre
#define GAS_CALIB_MS         3000   ///< Durée de l'étalonnage (moyenne de la tension en air sain)
#define GAS_FILTER_TAU_MS    500    ///< Constante de temps du filtre de la tension (lisse le bruit de mesure)
#define GAS_CONFIRM_MS       1000   ///< Durée pendant laquelle le seuil doit rester dépassé avant l'alarme
#define GAS_HYST_PCT         80     ///< L'alarme cesse sous 80 % du seuil (hystérésis)
#define GAS_PPM_MIN_SET      200    ///< Plus petit seuil accepté par la commande « gas= » (ppm)

/* ===========================================================================
 *  4. CONTRÔLE D'ACCÈS PAR BADGE RFID
 * ======================================================================== */
#define RFID_POLL_MS         200    ///< Période de scrutation du lecteur (ms)
#define ACCESS_MAX_FAILS     3      ///< Badges refusés consécutifs avant verrouillage
#define ACCESS_LOCK_MS       10000  ///< Durée du verrouillage du lecteur (ms)
#define ACCESS_MSG_MS        2500   ///< Durée d'affichage d'un message de badge sur le LCD (ms)

/* ===========================================================================
 *  5. TEMPORISATIONS (ms) — toutes gérées avec millis(), 
 * ======================================================================== */
#define PERIOD_TEMP_MS       1000   ///< Période de demande de mesure du DS18B20
#define PERIOD_DHT_MS        2000   ///< Période de lecture du DHT22 (2 s minimum imposées par le capteur)
#define PERIOD_DISPLAY_MS    500    ///< Période de rafraîchissement du LCD
#define DEBOUNCE_MS          50     ///< Durée de filtrage des rebonds de la porte

/* Périodes de clignotement de l'alarme (µs), générées par le timer matériel.
 * Chaque cause d'alarme a son propre rythme pour être reconnue sans lire l'écran. */
#define BLINK_TEMP_US        200000   ///< 2,5 Hz : température critique (le plus urgent)
#define BLINK_GAS_US         150000   ///< 3,3 Hz : fuite de gaz ou fumée
#define BLINK_DOOR_US        500000   ///< 1 Hz   : porte ouverte trop longtemps
#define BLINK_SENSOR_US      1000000  ///< 0,5 Hz : capteur de température indisponible

/* ===========================================================================
 *  6. MÉMOIRES NON VOLATILES
 * ======================================================================== */
#define LOG_SIZE             8      ///< Nombre d'alertes conservées dans le journal NVS
#define EEPROM_SIZE          64     ///< Taille réservée à l'EEPROM émulée (octets)

/* ===========================================================================
 *  7. RÉSEAU : WiFi + MQTT + ThingSpeak (tâche séparée, ne bloque jamais loop())
 * ======================================================================== */
#define NET_ENABLED          1                    ///< 0 = désactive tout le réseau
#define WIFI_SSID            "Wokwi-GUEST"        ///< Réseau WiFi virtuel du simulateur Wokwi
#define WIFI_PASS            ""                   ///< Pas de mot de passe sur Wokwi-GUEST
#define WIFI_CHANNEL         6                    ///< Canal imposé par Wokwi-GUEST
#define MQTT_BROKER          "broker.hivemq.com"  ///< Broker MQTT public
#define MQTT_PORT            1883
/** MQTT . */
#define MQTT_TOPIC_BASE      "enetcom/2gii/sccs/rekik"
#define NET_PUBLISH_MS       5000                 ///< Période de publication de l'état
#define THINGSPEAK_KEY       ""                   ///< Clé d'écriture ThingSpeak ("" = désactivé)
#define THINGSPEAK_MS        20000                ///< Période d'envoi (>= 15 s sur compte gratuit)
