#include "StateMachine.h"
#include "Alarm.h"
#include "../config/config.h"
#include <freertos/semphr.h>
#include <Arduino.h>

// ── Private state ──────────────────────────────────────────────
static SystemState_t     s_state          = STATE_IDLE;
static SemaphoreHandle_t s_mutex          = nullptr;
static QueueHandle_t     s_eventQueue     = nullptr;
static QueueHandle_t     s_blynkQueue     = nullptr;

// For ARMED → ALERT timing
static unsigned long     s_objectGoneAt   = 0;
static bool              s_objectPresent  = true;   // assume object at boot

// ── Helpers ────────────────────────────────────────────────────
static void _sendBlynkNotify(BlynkNotifyType_t type, float w = 0.0f) {
    if (!s_blynkQueue) return;
    BlynkNotify_t n = { .type = type, .weight = w, .state = (uint8_t)s_state };
    xQueueSend(s_blynkQueue, &n, 0);   // non-blocking: drop if queue full
}

static void _applyState(SystemState_t newState) {
    if (newState == s_state) return;
    s_state = newState;
    Serial.printf("[FSM] → %s\n", getStateName());

    switch (s_state) {
        case STATE_IDLE:  stopAlarm();    setIdleLEDs();  break;
        case STATE_ARMED: stopAlarm();    setArmedLEDs(); break;
        case STATE_ALERT: triggerAlarm();                 break;
    }

    BlynkNotifyType_t nt = (s_state == STATE_ALERT)
                           ? BLYNK_NOTIFY_ALERT : BLYNK_NOTIFY_STATE_CHANGE;
    _sendBlynkNotify(nt);
}

// ── Private event handlers ─────────────────────────────────────
static void _handleWeightUpdate(float weight) {
    // Always send weight to Blynk (rate-limited inside BlynkTask)
    _sendBlynkNotify(BLYNK_NOTIFY_WEIGHT, weight);

    if (s_state != STATE_ARMED) return;

    if (weight >= WEIGHT_THRESHOLD_G) {
        // Object present → reset absence timer
        s_objectPresent = true;
        s_objectGoneAt  = 0;
    } else {
        // Object absent
        if (s_objectPresent) {
            // First moment of absence: start timer
            s_objectPresent = false;
            s_objectGoneAt  = millis();
        } else {
            // Already counting absence
            if ((millis() - s_objectGoneAt) >= WEIGHT_ABSENT_DELAY_MS) {
                _applyState(STATE_ALERT);
            }
        }
    }
}

static void _handleButtonPress() {
    switch (s_state) {
        case STATE_IDLE:
            s_objectPresent = true;
            s_objectGoneAt  = 0;
            _applyState(STATE_ARMED);
            break;
        case STATE_ARMED:
        case STATE_ALERT:
            _applyState(STATE_IDLE);
            break;
    }
}

static void _handleMqttArm(bool arm) {
    if (arm) {
        if (s_state == STATE_IDLE) {
            s_objectPresent = true;
            s_objectGoneAt  = 0;
            _applyState(STATE_ARMED);
        }
    } else {
        _applyState(STATE_IDLE);
    }
}

// ── Public API ─────────────────────────────────────────────────
void initStateMachine(QueueHandle_t evtQ, QueueHandle_t blynkQ) {
    s_eventQueue = evtQ;
    s_blynkQueue = blynkQ;
    s_mutex      = xSemaphoreCreateMutex();

    // System starts ARMED (matching original sketch behaviour)
    _applyState(STATE_ARMED);
}

void processEvents() {
    SystemEvent_t evt;
    // Drain the entire queue in one pass
    while (xQueueReceive(s_eventQueue, &evt, 0) == pdTRUE) {
        switch (evt.type) {
            case EVT_WEIGHT_UPDATE: _handleWeightUpdate(evt.data.weight);  break;
            case EVT_BUTTON_PRESS:  _handleButtonPress();                  break;
            case EVT_MQTT_ARM:      _handleMqttArm(evt.data.armState);     break;
            case EVT_SCHEDULE_ARM:  _handleMqttArm(true);                  break;
        }
    }
}

void armSystem(bool arm) {
    // Thread-safe wrapper — usable from any task or ISR (via queue)
    SystemEvent_t evt;
    evt.type           = EVT_MQTT_ARM;
    evt.data.armState  = arm;
    if (s_eventQueue) xQueueSend(s_eventQueue, &evt, 0);
}

SystemState_t getState() {
    return s_state;   // uint8_t read is atomic on Xtensa
}

const char* getStateName() {
    switch (s_state) {
        case STATE_IDLE:  return "IDLE";
        case STATE_ARMED: return "ARMED";
        case STATE_ALERT: return "ALERT";
        default:          return "UNKNOWN";
    }
}