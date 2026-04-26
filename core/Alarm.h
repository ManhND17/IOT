#ifndef ALARM_H
#define ALARM_H

void initAlarm();
void triggerAlarm();   // RED LED + Buzzer ON
void stopAlarm();      // Buzzer OFF, RED OFF, GREEN ON
void setArmedLEDs();   // GREEN ON, RED OFF
void setIdleLEDs();    // All LEDs OFF

#endif // ALARM_H