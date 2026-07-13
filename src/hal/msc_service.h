#pragma once

#include <Arduino.h>

/**
 * @brief USBMSC nesnesini TinyUSB kurulmadan ÖNCE kaydeder.
 * main.cpp'de Serial.begin() ÖNCE çağrılmalı.
 * Bu sayede MSC arayüzü device descriptor'a dahil olur.
 */
void msc_service_init(void);

/**
 * @brief Mass Storage modunu aktif eder ve host'a SD kartı gösterir.
 */
bool msc_service_start(void);

/**
 * @brief Mass Storage modunu durdurur; SD remount yapar, CDC/HID geri gelir.
 */
void msc_service_stop(void);

/**
 * @brief Mass Storage servisinin çalışıp çalışmadığını döner.
 */
bool msc_service_is_active(void);
