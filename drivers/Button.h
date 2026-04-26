#ifndef BUTTON_H
#define BUTTON_H

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

void initButton(QueueHandle_t evtQ);   // Attaches ISR, stores queue handle

#endif // BUTTON_H