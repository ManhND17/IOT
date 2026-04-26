#include "MqttTask.h"
#include "ScheduleTask.h"
#include "../network/WifiManager.h"
#include "../network/MqttManager.h"
#include "../core/StateMachine.h"
#include "../core/SharedResources.h"
#include "../config/config.h"
#include <Arduino.h>

// ── MQTT command dispatcher (called from MqttManager callback) ──
static void onMqttCommand(const char* topic, const char* payload) {
    String msg(payload);

    if (msg == "ON") {
        armSystem(true);
    } else if (msg == "OFF") {
        armSystem(false);
    } else if (msg == "SCH_ON") {
        scheduleSetActive(true);
    } else if (msg == "SCH_OFF") {
        scheduleSetActive(false);
    } else if (msg.startsWith("SET_TIME:")) {
        // Format: SET_TIME:HH:MM
        String t   = msg.substring(9);
        int    col = t.indexOf(':');
        if (col != -1) {
            int h = t.substring(0, col).toInt();
            int m = t.substring(col + 1).toInt();
            scheduleSetTime(h, m);
        }
    } else {
        Serial.printf("[MqttTask] Unknown command: %s\n", payload);
    }
}

// ─────────────────────────────────────────────────────────────
//  MqttTask — Priority 2
//
//  Responsibilities:
//    1. Maintain WiFi connection (ensureWifi)
//    2. Maintain MQTT connection (ensureMqtt) — non-blocking
//    3. Run PubSubClient loop (inside ensureMqtt)
//    4. Periodically publish system state
// ─────────────────────────────────────────────────────────────
void mqttTask(void* pvParameters) {
    // Wait for WiFi to be started (initWifi called in setup)
    vTaskDelay(pdMS_TO_TICKS(1000));

    // Init MQTT client (builds MAC-based topics)
    initMqtt(onMqttCommand);

    unsigned long lastPublish = 0;
    const unsigned long PUBLISH_INTERVAL = 10000UL;   // 10 s

    Serial.println("[MqttTask] Started.");

    for (;;) {
        // 1. Ensure WiFi is up
        ensureWifi();

        // 2. Ensure MQTT is connected + run loop
        ensureMqtt();

        // 3. Periodic state publish
        unsigned long now = millis();
        if (now - lastPublish >= PUBLISH_INTERVAL) {
            lastPublish = now;
            mqttPublish("status", getStateName());
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
