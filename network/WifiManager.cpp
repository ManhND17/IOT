#include "WifiManager.h"
#include "../config/config.h"
#include <WiFi.h>
#include <Arduino.h>

static bool s_started = false;

void initWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    s_started = true;
    Serial.printf("[WiFi] Connecting to \"%s\"...\n", WIFI_SSID);
}

void ensureWifi() {
    if (!s_started) { initWifi(); return; }

    if (WiFi.status() == WL_CONNECTED) return;

    // Connection dropped — attempt reconnect
    Serial.println("[WiFi] Lost connection. Reconnecting...");
    WiFi.disconnect(false);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    // Wait up to 10 s in 500 ms increments (non-blocking for other tasks
    // since this runs inside MqttTask which uses vTaskDelay in its loop)
    for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) {
        vTaskDelay(500 / portTICK_PERIOD_MS);
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[WiFi] Reconnected. IP: %s\n",
                      WiFi.localIP().toString().c_str());
    } else {
        Serial.println("[WiFi] Reconnect attempt failed — will retry.");
    }
}