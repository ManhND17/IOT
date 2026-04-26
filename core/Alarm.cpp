#include "Alarm.h"
#include "../config/config.h"
#include <Arduino.h>

void initAlarm() {
    pinMode(PIN_LED_RED,   OUTPUT);
    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_BUZZER,    OUTPUT);
    setIdleLEDs();
}

void triggerAlarm() {
    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED,   HIGH);
    digitalWrite(PIN_BUZZER,    HIGH);
}

void stopAlarm() {
    digitalWrite(PIN_BUZZER,  LOW);
    digitalWrite(PIN_LED_RED, LOW);
}

void setArmedLEDs() {
    digitalWrite(PIN_LED_GREEN, HIGH);
    digitalWrite(PIN_LED_RED,   LOW);
}

void setIdleLEDs() {
    digitalWrite(PIN_LED_GREEN, LOW);
    digitalWrite(PIN_LED_RED,   LOW);
    digitalWrite(PIN_BUZZER,    LOW);
}