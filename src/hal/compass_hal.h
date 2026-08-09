#pragma once

void  compass_load_cal(void);
void  compass_save_cal(float offset);
float compass_get_cal_offset(void);
float compass_get_heading(float raw_yaw);
bool  compass_is_calibrated(void);

