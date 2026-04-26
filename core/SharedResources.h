#ifndef SHARED_RESOURCES_H
#define SHARED_RESOURCES_H

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// =============================================================
//  System Events — produced by sensors / button / MQTT / schedule
//                — consumed by StateMachine (inside SensorTask)
// =============================================================
typedef enum : uint8_t {
    EVT_WEIGHT_UPDATE,   // data.weight = float
    EVT_BUTTON_PRESS,    // toggle arm/disarm
    EVT_MQTT_ARM,        // data.armState = bool
    EVT_SCHEDULE_ARM,    // fired by ScheduleTask
} EventType_t;

typedef struct {
    EventType_t type;
    union {
        float weight;
        bool  armState;
    } data;
} SystemEvent_t;

// =============================================================
//  Blynk Notifications — produced by StateMachine
//                      — consumed by BlynkTask
// =============================================================
typedef enum : uint8_t {
    BLYNK_NOTIFY_STATE_CHANGE,
    BLYNK_NOTIFY_WEIGHT,
    BLYNK_NOTIFY_ALERT,
} BlynkNotifyType_t;

typedef struct {
    BlynkNotifyType_t type;
    float             weight;
    uint8_t           state;   // cast of SystemState_t
} BlynkNotify_t;

// =============================================================
//  Global queue handles — defined in main.ino
// =============================================================
extern QueueHandle_t eventQueue;
extern QueueHandle_t blynkQueue;

#endif // SHARED_RESOURCES_H
