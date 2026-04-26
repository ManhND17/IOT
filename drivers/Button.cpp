#include "Button.h"
#include "../config/config.h"
#include "../core/SharedResources.h"
#include <Arduino.h>

static QueueHandle_t s_evtQueue = nullptr;

// ISR runs in IRAM — must be fast, no heap allocation
static void IRAM_ATTR buttonISR() {
    static unsigned long lastPress = 0;
    unsigned long now = millis();

    // Hardware debounce: ignore presses within 300ms
    if (now - lastPress < 300) return;
    lastPress = now;

    SystemEvent_t evt;
    evt.type = EVT_BUTTON_PRESS;

    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(s_evtQueue, &evt, &woken);
    if (woken) portYIELD_FROM_ISR();
}

void initButton(QueueHandle_t evtQ) {
    s_evtQueue = evtQ;
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_BUTTON), buttonISR, FALLING);
    Serial.printf("[BUTTON] Interrupt attached on GPIO%d\n", PIN_BUTTON);
}