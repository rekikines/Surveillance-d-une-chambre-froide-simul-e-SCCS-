/**
 * @file    netlink.cpp
 *      Transmission des données : MQTT (broker public) et ThingSpeak (HTTP).
 *

 */
#include "netlink.h"
#include "config.h"
#include "accessctl.h"

#if NET_ENABLED

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <esp_system.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <HTTPClient.h>

/**    Instantané de l'état, copié par la boucle principale puis lu par la tâche réseau. */
struct Snap {
  float    tStock, tAmb, hum;             ///< Températures et humidité
  bool     tValid, door, cooling, acked;  ///< Drapeaux d'état
  int      light, gas;                    ///< Luminosité et niveau de gaz
  uint8_t  state, cause, ackBy;           ///< État, cause d'alarme et badge d'acquittement
  uint32_t doorSec;                       ///< Durée d'ouverture de la porte (s)
};
/**    Un événement JSON prêt à être publié. */
struct EvMsg { char txt[140]; };

static Snap              snap = {};             ///< Dernier instantané
static SemaphoreHandle_t snapMtx = nullptr;     ///< Mutex qui protège `snap`
static QueueHandle_t     evQueue = nullptr;     ///< File des événements (8 messages)
static volatile bool     wifiUp = false, mqttUp = false;
static WiFiClient        wifiClient;
static PubSubClient      mqtt(wifiClient);
static char topicStatus[96], topicEvent[96], topicOnline[96];   ///< Sujets MQTT

bool netWifiUp() { return wifiUp; }
bool netMqttUp() { return mqttUp; }

void netPublish(const SensorData &d, const SystemStatus &s) {
  // Prise du mutex SANS attente : si la tâche réseau le détient, on saute ce tour
  if (!snapMtx || xSemaphoreTake(snapMtx, 0) != pdTRUE) return;
  snap.tStock = d.tempStorage; snap.tAmb = d.tempAmb; snap.hum = d.humidity;
  snap.tValid = d.tempValid;   snap.door = d.doorOpen;
  snap.light  = d.light;       snap.gas  = d.gas;
  snap.state  = (uint8_t)s.state; snap.cause = (uint8_t)s.cause;
  snap.cooling = s.cooling;    snap.acked = s.acked; snap.ackBy = s.ackedBy;
  snap.doorSec = s.doorOpenSec;
  xSemaphoreGive(snapMtx);
}

void netEvent(const char *type, const char *detail) {
  if (!evQueue) return;
  EvMsg m;
  snprintf(m.txt, sizeof(m.txt), "{\"event\":\"%s\",\"detail\":\"%s\",\"up\":%lu}",
           type, detail, (unsigned long)(millis() / 1000));
  xQueueSend(evQueue, &m, 0);                    // file pleine : l'événement est ignoré, jamais d'attente
}

/**    Copie l'instantané sous la protection du mutex (attente maximale 50 ms). */
static bool takeSnap(Snap &out) {
  if (xSemaphoreTake(snapMtx, pdMS_TO_TICKS(50)) != pdTRUE) return false;
  out = snap;
  xSemaphoreGive(snapMtx);
  return true;
}

/**    Publie l'état complet au format JSON sur le sujet « status » (trace la 1re publication). */
static void publishStatus() {
  static bool firstPublish = true;               // pour n'afficher qu'une trace au démarrage
  Snap s;
  if (!takeSnap(s)) return;

  // Une valeur absente est transmise sous la forme JSON « null »
  char t[16], ta[16], h[16];
  if (s.tValid)       snprintf(t,  sizeof(t),  "%.1f", s.tStock); else strcpy(t,  "null");
  if (isnan(s.tAmb))  strcpy(ta, "null"); else snprintf(ta, sizeof(ta), "%.1f", s.tAmb);
  if (isnan(s.hum))   strcpy(h,  "null"); else snprintf(h,  sizeof(h),  "%.0f", s.hum);

  char json[400];
  snprintf(json, sizeof(json),
    "{\"t\":%s,\"ta\":%s,\"h\":%s,\"door\":%d,\"light\":%d,\"gas\":%d,\"state\":\"%s\",\"cause\":\"%s\","
    "\"cool\":%d,\"ack\":%d,\"by\":\"%s\",\"doorSec\":%lu,\"up\":%lu}",
    t, ta, h, s.door, s.light, s.gas, stateName((SystemState)s.state), causeName((AlarmCause)s.cause),
    s.cooling, s.acked, accessUserName(s.ackBy), (unsigned long)s.doorSec, (unsigned long)(millis() / 1000));
  const bool ok = mqtt.publish(topicStatus, json, false);
  if (firstPublish || !ok) {                     // diagnostic : le sujet doit être le même que dans dashboard.html
    Serial.printf("[NET] etat %s sur %s (%d octets)\r\n", ok ? "publie" : "NON publie", topicStatus, (int)strlen(json));
    firstPublish = false;
  }
}

/**    Envoie les mesures à ThingSpeak par une requête HTTP GET (7 champs au maximum). */
static void sendThingSpeak() {
  Snap s;
  if (!takeSnap(s)) return;
  char url[280];
  int n = snprintf(url, sizeof(url), "http://api.thingspeak.com/update?api_key=%s", THINGSPEAK_KEY);
  if (s.tValid)       n += snprintf(url + n, sizeof(url) - n, "&field1=%.1f", s.tStock);
  if (!isnan(s.tAmb)) n += snprintf(url + n, sizeof(url) - n, "&field2=%.1f", s.tAmb);
  if (!isnan(s.hum))  n += snprintf(url + n, sizeof(url) - n, "&field3=%.0f", s.hum);
  n += snprintf(url + n, sizeof(url) - n, "&field4=%d&field5=%d&field6=%d&field7=%d", s.door, s.state, s.cooling, s.gas);

  HTTPClient http;
  http.setTimeout(4000);                         // la tâche réseau peut attendre, pas loop()
  http.begin(String(url));
  const int code = http.GET();
  Serial.printf("[NET] ThingSpeak code=%d\r\n", code);
  http.end();
}

/**    Corps de la tâche réseau : WiFi, puis MQTT, puis publication périodique. */
static void netTask(void *) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS, WIFI_CHANNEL);
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setBufferSize(512);
  uint32_t lastMqtt = 0, lastPub = 0, lastTs = 0, lastWifi = 0;
  bool wasWifi = false, triedMqtt = false;

  for (;;) {
    const uint32_t now = millis();
    wifiUp = (WiFi.status() == WL_CONNECTED);
    if (wifiUp && !wasWifi) Serial.printf("[NET] WiFi connecte, IP %s\r\n", WiFi.localIP().toString().c_str());
    wasWifi = wifiUp;

    /* ---- Étape 1 : attendre le WiFi, en relançant la connexion toutes les 15 s */
    if (!wifiUp) {
      mqttUp = false;
      if (now - lastWifi > 15000) { lastWifi = now; WiFi.reconnect(); }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    /* ---- Étape 2 : connexion MQTT (nouvelle tentative toutes les 5 s) ---- */
    if (!mqtt.connected()) {
      mqttUp = false;
      if (!triedMqtt || now - lastMqtt > 5000) {
        triedMqtt = true; lastMqtt = now;
        char cid[32];
        snprintf(cid, sizeof(cid), "sccs-%08X", (unsigned)esp_random());   // identifiant unique
        // Message « offline » retenu : publié par le broker si la carte disparaît
        if (mqtt.connect(cid, nullptr, nullptr, topicOnline, 0, true, "offline")) {
          mqtt.publish(topicOnline, "online", true);
          mqttUp = true;
          Serial.printf("[NET] MQTT connecte (%s), sujet = %s\r\n", MQTT_BROKER, MQTT_TOPIC_BASE);
        } else {
          Serial.printf("[NET] MQTT echec, code=%d\r\n", mqtt.state());
        }
      }
    } else {
      /* ---- Étape 3 : connecté : événements immédiats puis état périodique - */
      mqttUp = true;
      mqtt.loop();
      EvMsg m;
      while (xQueueReceive(evQueue, &m, 0) == pdTRUE) mqtt.publish(topicEvent, m.txt, false);
      if (now - lastPub >= NET_PUBLISH_MS) { lastPub = now; publishStatus(); }
    }

    /* ---- ThingSpeak : uniquement si une clé d'écriture est renseignée ----- */
    if (THINGSPEAK_KEY[0] != 0 && now - lastTs >= THINGSPEAK_MS) { lastTs = now; sendThingSpeak(); }
    vTaskDelay(pdMS_TO_TICKS(50));               // laisse la main aux autres tâches
  }
}

void netBegin() {
  snapMtx = xSemaphoreCreateMutex();
  evQueue = xQueueCreate(8, sizeof(EvMsg));
  snprintf(topicStatus, sizeof(topicStatus), "%s/status", MQTT_TOPIC_BASE);
  snprintf(topicEvent,  sizeof(topicEvent),  "%s/event",  MQTT_TOPIC_BASE);
  snprintf(topicOnline, sizeof(topicOnline), "%s/online", MQTT_TOPIC_BASE);
  xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 1, nullptr, 0);   // pile 8 Ko, priorité 1, cœur 0
}

#else   // Réseau désactivé (NET_ENABLED = 0) : fonctions vides pour que le reste compile

void netBegin() {}
void netPublish(const SensorData &, const SystemStatus &) {}
void netEvent(const char *, const char *) {}
bool netWifiUp() { return false; }
bool netMqttUp() { return false; }

#endif
