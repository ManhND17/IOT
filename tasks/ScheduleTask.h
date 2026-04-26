#ifndef SCHEDULE_TASK_H
#define SCHEDULE_TASK_H

void scheduleTask(void* pvParameters);

// Called by MqttTask when SCH_ON / SCH_OFF / SET_TIME commands arrive
void scheduleSetActive(bool active);
void scheduleSetTime(int hour, int minute);

#endif // SCHEDULE_TASK_H
