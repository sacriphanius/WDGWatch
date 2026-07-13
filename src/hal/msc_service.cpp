#include "msc_service.h"
#include <USB.h>
#include <USBMSC.h>
#include <SD.h>
#include <LilyGoLib.h>
#include "tusb.h"
#include <hal/usb_serial_jtag_ll.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/usb_serial_jtag_reg.h>
#include <driver/periph_ctrl.h>

#define TAG "[MSC]"

static USBMSC *msc = nullptr;
static bool msc_started = false;

// Callback for host reads (Logical Block Address to buffer)
static int32_t msc_read_callback(uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
    uint32_t sectors = bufsize / 512;
    uint8_t *buf = (uint8_t *)buffer;
    
    // Acquire SPI bus lock to avoid hardware contention with LVGL display task
    instance.lockSPI(portMAX_DELAY);
    for (uint32_t i = 0; i < sectors; i++) {
        if (!SD.readRAW(buf + i * 512, lba + i)) {
            instance.unlockSPI();
            return -1;
        }
    }
    instance.unlockSPI();
    return bufsize;
}

// Callback for host writes (buffer to Logical Block Address)
static int32_t msc_write_callback(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
    uint32_t sectors = bufsize / 512;
    uint8_t *buf = (uint8_t *)buffer;
    
    // Acquire SPI bus lock to avoid hardware contention with LVGL display task
    instance.lockSPI(portMAX_DELAY);
    for (uint32_t i = 0; i < sectors; i++) {
        if (!SD.writeRAW(buf + i * 512, lba + i)) {
            instance.unlockSPI();
            return -1;
        }
    }
    instance.unlockSPI();
    return bufsize;
}

// Callback for unit status / eject
static bool msc_start_stop_callback(uint8_t power_condition, bool start, bool load_eject) {
    return true;
}

bool msc_service_start(void) {
    if (msc_started) return true;

    // Verify SD card status
    uint32_t block_count = SD.numSectors();
    uint16_t block_size = SD.sectorSize();
    if (block_count == 0 || block_size == 0) {
        Serial.println(TAG " Error: No SD card found or not initialized");
        return false;
    }

    // Force disable USB Serial JTAG transceiver
    pinMode(19, OUTPUT_OPEN_DRAIN);
    pinMode(20, OUTPUT_OPEN_DRAIN);
    digitalWrite(19, LOW);
    digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(150));

    CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG, USB_SERIAL_JTAG_USB_PAD_ENABLE);
    usb_serial_jtag_ll_phy_disable_pull_override();

    // Route USB signals to the Internal Native PHY
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_USB_PAD_ENABLE);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);

    if (!msc) {
        periph_module_enable(PERIPH_USB_MODULE);
        msc = new USBMSC();
        msc->vendorID("LILYGO");
        msc->productID("WATCH-S3-SD");
        msc->productRevision("1.0");
        msc->onRead(msc_read_callback);
        msc->onWrite(msc_write_callback);
        msc->onStartStop(msc_start_stop_callback);
        msc->mediaPresent(true);
        msc->isWritable(true);
        
        msc->begin(block_count, block_size);
        USB.begin();
    } else {
        msc->mediaPresent(true);
    }

    pinMode(19, INPUT);
    pinMode(20, INPUT);

    msc_started = true;
    Serial.println(TAG " USB Mass Storage active");
    return true;
}

void msc_service_stop(void) {
    if (!msc_started) return;

    if (msc) {
        msc->mediaPresent(false);
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    // Force disconnect physical lines
    pinMode(19, OUTPUT_OPEN_DRAIN);
    pinMode(20, OUTPUT_OPEN_DRAIN);
    digitalWrite(19, LOW);
    digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(150));

    // Restore USB Serial/JTAG transceiver routing
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_USB_PAD_ENABLE);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);

    usb_serial_jtag_ll_phy_enable_external(false);
    usb_serial_jtag_ll_phy_enable_pad(true);

    usb_serial_jtag_pull_override_vals_t pull_vals = {
        .dp_pu = true,
        .dm_pu = false,
        .dp_pd = false,
        .dm_pd = false
    };
    usb_serial_jtag_ll_phy_enable_pull_override(&pull_vals);

    pinMode(19, INPUT);
    pinMode(20, INPUT);

    msc_started = false;
    vTaskDelay(pdMS_TO_TICKS(200));
    Serial.println(TAG " USB MSC disabled, Serial/JTAG restored");
}

bool msc_service_is_active(void) {
    return msc_started;
}
