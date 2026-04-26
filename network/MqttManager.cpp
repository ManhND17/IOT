#include "MqttManager.h"
#include "WifiManager.h"
#include "../config/config.h"
#include "../core/SharedResources.h"
#include <WiFi.h>
#include <Arduino.h>

// ── Private state ──────────────────────────────────────────────
static WiFiClient      s_wifiClient;
static PubSubClient    s_client(s_wifiClient);
static MqttCommandCb   s_userCb       = nullptr;
static unsigned long   s_lastReconnect = 0;

// Topics derived from MAC address
static char s_topicControl[64];
static char s_topicStatus[64];
static char s_clientId[32];

// ── Internal MQTT raw callback ─────────────────────────────────
static void _rawCallback(char* topic, byte* payload, unsigned int len) {
    // Null-terminate payload safely
    char msg[len + 1];
    memcpy(msg, payload, len);
    msg[len] = '\0';

    Serial.printf("[MQTT] RX [%s]: %s\n", topic, msg);

    if (s_userCb) s_userCb(topic, msg);
}

// ── Public API ─────────────────────────────────────────────────
void initMqtt(MqttCommandCb cb) {
    s_userCb = cb;

    // Build unique client ID and topics from MAC address
    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(s_clientId,      sizeof(s_clientId),
             "ESP32_%02X%02X%02X", mac[3], mac[4], mac[5]);
    snprintf(s_topicControl,  sizeof(s_topicControl),
             "chongtrom/%02X%02X%02X/control", mac[3], mac[4], mac[5]);
    snprintf(s_topicStatus,   sizeof(s_topicStatus),
             "chongtrom/%02X%02X%02X/status",  mac[3], mac[4], mac[5]);

    Serial.printf("[MQTT] ClientID : %s\n",  s_clientId);
    Serial.printf("[MQTT] Sub topic: %s\n",  s_topicControl);
    Serial.printf("[MQTT] Pub topic: %s\n",  s_topicStatus);

    s_client.setServer(MQTT_BROKER, MQTT_PORT);
    s_client.setCallback(_rawCallback);
}

void ensureMqtt() {
    if (WiFi.status() != WL_CONNECTED) return;   // WiFi must be up first
    if (s_client.connected()) {
        s_client.loop();
        return;
    }

    // Non-blocking: only attempt every MQTT_RECONNECT_INTERVAL_MS
    unsigned long now = millis();
    if (now - s_lastReconnect < MQTT_RECONNECT_INTERVAL_MS) return;
    s_lastReconnect = now;

    Serial.printf("[MQTT] Connecting to %s...\n", MQTT_BROKER);
    if (s_client.connect(s_clientId)) {
        s_client.subscribe(s_topicControl);
        Serial.println("[MQTT] Connected and subscribed.");
    } else {
        Serial.printf("[MQTT] Failed (rc=%d). Will retry in %lus.\n",
                      s_client.state(),
                      MQTT_RECONNECT_INTERVAL_MS / 1000);
    }
}

void mqttPublish(const char* suffix, const char* payload) {
    if (!s_client.connected()) return;

    char topic[80];
    if (strcmp(suffix, "status") == 0) {
        strncpy(topic, s_topicStatus, sizeof(topic));
    } else {
        snprintf(topic, sizeof(topic), "%s/%s", s_topicStatus, suffix);
    }
    s_client.publish(topic, payload);
}

bool isMqttConnected() {
    return s_client.connected();
}
