// =============================================================
//  Anti-Theft Scale — ESP32 FreeRTOS Edition
//  Entry Point: hardware init → queue creation → task spawn
//
//  Architecture:
//    SensorTask (P3) → eventQueue → StateMachine
//    BlynkTask  (P2) ← blynkQueue ← StateMachine
//    MqttTask   (P2) → eventQueue (arm commands)
//    ScheduleTask(P1)→ eventQueue (timed arm)
//
//  Blynk defines MUST appear before any Blynk header is pulled in.
//  They are in config/config.h which BlynkTask.cpp includes first.
// =============================================================

#include "config/config.h"
#include "core/SharedResources.h"
#include "core/StateMachine.h"
#include "core/Alarm.h"
#include "drivers/Sensor.h"
#include "drivers/Button.h"
#include "network/WifiManager.h"
#include "tasks/SensorTask.h"
#include "tasks/MqttTask.h"
#include "tasks/BlynkTask.h"
#include "tasks/ScheduleTask.h"

// ── Global FreeRTOS queues (extern'd via SharedResources.h) ───
QueueHandle_t eventQueue = nullptr;
QueueHandle_t blynkQueue = nullptr;

// ─────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    Serial.println("\n╔══════════════════════════════════════╗");
    Serial.println("║  Anti-Theft Scale v2.0 — FreeRTOS   ║");
    Serial.println("╚══════════════════════════════════════╝");

    // 1. Create queues BEFORE anything touches them
    eventQueue = xQueueCreate(EVENT_QUEUE_SIZE, sizeof(SystemEvent_t));
    blynkQueue = xQueueCreate(BLYNK_QUEUE_SIZE,  sizeof(BlynkNotify_t));
    if (!eventQueue || !blynkQueue) {
        Serial.println("[FATAL] Queue creation failed! Halting.");
        while (true) { delay(1000); }
    }
    Serial.println("[BOOT] Queues created.");

    // 2. Hardware init (safe to do before scheduler starts)
    initAlarm();
    initSensor();
    initButton(eventQueue);

    // 3. State machine (creates internal mutex)
    initStateMachine(eventQueue, blynkQueue);

    // 4. Start WiFi (non-blocking: connect happens in background)
    initWifi();

    // 5. Spawn FreeRTOS tasks
    BaseType_t ok = pdTRUE;
    ok &= xTaskCreate(sensorTask,   "SensorTask",   SENSOR_TASK_STACK,   NULL, SENSOR_TASK_PRIORITY,   NULL);
    ok &= xTaskCreate(mqttTask,     "MqttTask",     MQTT_TASK_STACK,     NULL, MQTT_TASK_PRIORITY,     NULL);
    ok &= xTaskCreate(blynkTask,    "BlynkTask",    BLYNK_TASK_STACK,    NULL, BLYNK_TASK_PRIORITY,    NULL);
    ok &= xTaskCreate(scheduleTask, "ScheduleTask", SCHEDULE_TASK_STACK, NULL, SCHEDULE_TASK_PRIORITY, NULL);

    if (ok != pdTRUE) {
        Serial.println("[FATAL] Task creation failed! Check stack sizes.");
        while (true) { delay(1000); }
    }
    Serial.println("[BOOT] All tasks spawned. FreeRTOS scheduler running.");
}

// ─────────────────────────────────────────────────────────────
void loop() {
    // Intentionally empty — FreeRTOS scheduler owns the CPU.
    // Arduino's loop() runs at idle priority (lowest).
    vTaskDelay(portMAX_DELAY);
}