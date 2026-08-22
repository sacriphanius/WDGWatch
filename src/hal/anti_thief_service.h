#ifndef ANTI_THIEF_SERVICE_H
#define ANTI_THIEF_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ANTI_THIEF_STATE_IDLE = 0,
    ANTI_THIEF_STATE_COUNTDOWN,
    ANTI_THIEF_STATE_ARMED,
    ANTI_THIEF_STATE_TRIGGERED
} anti_thief_state_t;

void anti_thief_init(void);
void anti_thief_start_countdown(void);
void anti_thief_arm(void);
void anti_thief_disarm(void);
bool anti_thief_is_armed(void);
bool anti_thief_is_triggered(void);
bool anti_thief_is_countdown(void);
anti_thief_state_t anti_thief_get_state(void);
void anti_thief_loop(void);

#ifdef __cplusplus
}
#endif

#endif // ANTI_THIEF_SERVICE_H
