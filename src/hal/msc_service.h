#pragma once

#include <Arduino.h>

/**
 * @brief Starts the USB Mass Storage Class service.
 * Disables the USB Serial JTAG PHY and switches pins 19/20 to the native USB OTG PHY.
 * @return true on success, false if SD card is missing or initialization fails.
 */
bool msc_service_start(void);

/**
 * @brief Stops the USB MSC service and restores the USB Serial JTAG PHY for programming.
 */
void msc_service_stop(void);

/**
 * @brief Checks if the Mass Storage service is currently running.
 */
bool msc_service_is_active(void);
