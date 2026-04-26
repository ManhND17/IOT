#include "SensorTask.h"
#include "../core/StateMachine.h"
#include "../core/SharedResources.h"
#include "../drivers/Sensor.h"
#include "../config/config.h"
#include <Arduino.h>

// ─────────────────────────────────────────────────────────────
//  SensorTask — Priority 3 (highest)
//
//  Responsibilities:
//    1. Read HX711 weight every 200ms (EMA filtered)
//    2. Send EVT_WEIGHT_UPDATE to eventQueue
//    3. Drain and process ALL pending events via processEvents()
//       (button press, MQTT arm commands also land in this queue)
//
//  Why single task for processing?
//    StateMachine is NOT thread-safe by design — all transitions
//    happen in this task context, eliminating need for extra locking.
// ─────────────────────────────────────────────────────────────
void sensorTask(void* pvParameters) {
    const TickType_t period = pdMS_TO_TICKS(200);
    TickType_t       lastWake = xTaskGetTickCount();

    Serial.println("[SensorTask] Started.");

    for (;;) {
        // 1. Process all queued events FIRST (button, MQTT, schedule)
        processEvents();

        // 2. Read sensor and enqueue weight event
        float w = readWeightEMA();
        if (w >= 0.0f) {
            SystemEvent_t evt;
            evt.type        = EVT_WEIGHT_UPDATE;
            evt.data.weight = w;
            xQueueSend(eventQueue, &evt, 0);    // drop if queue full

            // 3. Process immediately so weight event is not stale
            processEvents();
        }

        // 4. Precise 200 ms period (accounts for execution time)
        vTaskDelayUntil(&lastWake, period);
    }
}