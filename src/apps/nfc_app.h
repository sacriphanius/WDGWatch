#pragma once
#include <lvgl.h>

void nfc_app_create(lv_obj_t *parent);
void nfc_app_update(void);
void nfc_app_destroy(void);
void nfc_app_set_initial_tab(int tab_idx);


