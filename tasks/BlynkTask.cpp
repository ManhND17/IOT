// ─────────────────────────────────────────────────────────────
//  BlynkTask — Priority 2
//
//  ISOLATION RULE: Blynk.run() is called ONLY here.
//  All other tasks communicate with Blynk via blynkQueue.
//  This prevents race conditions on the TCP connection.
//
//  Blynk.config() is used instead of Blynk.begin() so that
//  this task controls the connection timing (non-blocking).
// ─────────────────────────────────────────────────────────────

// Blynk macros MUST be defined before the include
#include "../config/config.h"   // defines BLYNK_TEMPLATE_ID, etc.
#include <BlynkSimpleEsp32.h>

#include "BlynkTask.h"
#include "../core/SharedResources.h"
#include <WiFi.h>
#include <Arduino.h>

// ── Blynk V0 handler: Arm switch from Blynk app ───────────────
BLYNK_WRITE(V0) {
    int val = param.asInt();
    // Forward command to state machine via eventQueue
    SystemEvent_t evt;
    evt.type          = EVT_MQTT_ARM;
    evt.data.armState = (val == 1);
    xQueueSend(eventQueue, &evt, 0);
}

// ── Task ───────────────────────────────────────────────────────
void blynkTask(void* pvParameters) {
    // Use config() so we control when to connect (non-blocking)
    Blynk.config(BLYNK_AUTH_TOKEN);

    bool blynkConnected = false;
    unsigned long lastWeightSend = 0;
    const unsigned long WEIGHT_INTERVAL = 1000UL;   // Send weight every 1s

    Serial.println("[BlynkTask] Started.");

    for (;;) {
        // 1. Connect only when WiFi is ready
        if (WiFi.status() == WL_CONNECTED) {
            if (!Blynk.connected()) {
                Serial.println("[Blynk] Connecting...");
                Blynk.connect(3000);    // 3s timeout, non-blocking retry
                blynkConnected = Blynk.connected();
                if (blynkConnected) Serial.println("[Blynk] Connected.");
            } else {
                Blynk.run();
            }
        }

        // 2. Read blynkQueue and act on notifications
        BlynkNotify_t notify;
        while (xQueueReceive(blynkQueue, &notify, 0) == pdTRUE) {
            if (!Blynk.connected()) break;   // Skip if offline

            switch (notify.type) {
                case BLYNK_NOTIFY_ALERT:
                    Blynk.logEvent("thief_alert", "Canh bao! Vat da bi lay!");
                    Blynk.virtualWrite(VPIN_STATUS_TEXT, "BI TROM!");
                    break;

                case BLYNK_NOTIFY_STATE_CHANGE: {
                    const char* stateNames[] = { "IDLE", "ARMED", "ALERT" };
                    const char* name = (notify.state < 3)
                                       ? stateNames[notify.state] : "UNKNOWN";
                    Blynk.virtualWrite(VPIN_STATUS_TEXT, name);
                    // Sync arm switch widget
                    Blynk.virtualWrite(VPIN_ARM_SWITCH,
                                       (notify.state != 0) ? 1 : 0);
                    break;
                }

                case BLYNK_NOTIFY_WEIGHT:
                    // Rate-limit weight updates to Blynk
                    if (millis() - lastWeightSend >= WEIGHT_INTERVAL) {
                        Blynk.virtualWrite(VPIN_WEIGHT, notify.weight);
                        lastWeightSend = millis();
                    }
                    break;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
