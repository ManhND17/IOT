#ifndef STATE_MACHINE_H
#define STATE_MACHINE_H

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "SharedResources.h"

typedef enum : uint8_t {
    STATE_IDLE  = 0,   // Disarmed — no monitoring
    STATE_ARMED = 1,   // Monitoring — object present on scale
    STATE_ALERT = 2,   // Theft detected — alarm active
} SystemState_t;

void           initStateMachine(QueueHandle_t evtQ, QueueHandle_t blynkQ);
void           processEvents();       // Call repeatedly from SensorTask
void           armSystem(bool arm);   // Thread-safe: any task may call
SystemState_t  getState();            // Thread-safe read
const char*    getStateName();

#endif // STATE_MACHINE_H