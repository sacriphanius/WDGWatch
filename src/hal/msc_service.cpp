#include "msc_service.h"
#include <USB.h>
#include <USBMSC.h>
#include <SD.h>
#include <SPI.h>
#include <LilyGoLib.h>
#include "tusb.h"
#include <hal/usb_serial_jtag_ll.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/usb_serial_jtag_reg.h>
#include <driver/periph_ctrl.h>

#define TAG      "[MSC]"
#define WDG_SD_CS    21
#define WDG_SD_FREQ  4000000U

static USBMSC *msc        = nullptr;
static bool    msc_started = false;
static bool    usb_began   = false;

// ── Raw SD okuma (SPI kilitli) ────────────────────────────────────────────
static int32_t wdg_msc_read(uint32_t lba, uint32_t offset,
                             void *buffer, uint32_t bufsize)
{
    uint32_t sectors = bufsize / 512;
    uint8_t *buf = (uint8_t *)buffer;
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

// ── Raw SD yazma (SPI kilitli) ────────────────────────────────────────────
static int32_t wdg_msc_write(uint32_t lba, uint32_t offset,
                              uint8_t *buffer, uint32_t bufsize)
{
    uint32_t sectors = bufsize / 512;
    uint8_t *buf = (uint8_t *)buffer;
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

static bool wdg_msc_start_stop(uint8_t power_condition,
                                bool start, bool load_eject)
{
    return true;
}

// ── PHY: Serial/JTAG → OTG Native ────────────────────────────────────────
static void phy_to_otg(void)
{
    CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG,
                        USB_SERIAL_JTAG_USB_PAD_ENABLE);
    usb_serial_jtag_ll_phy_disable_pull_override();

    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_USB_PAD_ENABLE);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
}

// ── PHY: OTG Native → Serial/JTAG ────────────────────────────────────────
static void phy_to_serial(void)
{
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);

    usb_serial_jtag_ll_phy_enable_external(false);
    usb_serial_jtag_ll_phy_enable_pad(true);

    usb_serial_jtag_pull_override_vals_t pull = {
        .dp_pu = true, .dm_pu = false,
        .dp_pd = false, .dm_pd = false
    };
    usb_serial_jtag_ll_phy_enable_pull_override(&pull);
    SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG,
                      USB_SERIAL_JTAG_USB_PAD_ENABLE);
}

// ── SD yeniden bağla (installSD bypass — EXPANDS_SD_DET atlıyoruz) ────────
static bool sd_remount(void)
{
    SD.end();
    vTaskDelay(pdMS_TO_TICKS(300));
    // SD.begin doğrudan çağırıyoruz; EXPANDS_SD_DET IO-expander okuyup
    // yanlış HIGH dönme ihtimali olan instance.installSD()'yi atlıyoruz.
    if (!SD.begin(WDG_SD_CS, SPI, WDG_SD_FREQ, "/sd")) {
        vTaskDelay(pdMS_TO_TICKS(400));
        if (!SD.begin(WDG_SD_CS, SPI, WDG_SD_FREQ, "/sd")) {
            Serial.println(TAG " SD remount failed!");
            return false;
        }
    }
    Serial.printf(TAG " SD remounted – %llu MB\n",
                  SD.cardSize() / (1024ULL * 1024ULL));
    return true;
}

// ── MSC başlat ────────────────────────────────────────────────────────────
bool msc_service_start(void)
{
    if (msc_started) return true;

    uint32_t block_count = SD.numSectors();
    uint16_t block_size  = SD.sectorSize();
    if (block_count == 0 || block_size == 0) {
        Serial.println(TAG " Error: SD not ready");
        return false;
    }

    // USB hatlarını düşür
    pinMode(19, OUTPUT_OPEN_DRAIN); digitalWrite(19, LOW);
    pinMode(20, OUTPUT_OPEN_DRAIN); digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(150));

    // PHY → OTG
    phy_to_otg();
    vTaskDelay(pdMS_TO_TICKS(150));

    if (!msc) {
        // İlk aktivasyon
        periph_module_enable(PERIPH_USB_MODULE);
        msc = new USBMSC();
        msc->vendorID("LILYGO");
        msc->productID("WATCH-S3-SD");
        msc->productRevision("1.0");
        msc->onRead(wdg_msc_read);
        msc->onWrite(wdg_msc_write);
        msc->onStartStop(wdg_msc_start_stop);
        msc->mediaPresent(true);
        msc->isWritable(true);
        msc->begin(block_count, block_size);

        USB.firmwareVersion(0x0100);
        USB.begin();
        usb_began = true;
        vTaskDelay(pdMS_TO_TICKS(300));
    } else {
        // Sonraki aktivasyonlar – MSC arayüzünü taze blok sayısıyla yenile
        msc->mediaPresent(false);
        vTaskDelay(pdMS_TO_TICKS(50));
        msc->begin(block_count, block_size);   // TinyUSB descriptor yenile
        msc->mediaPresent(true);
        tud_connect();                          // D+ pull-up aç
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    // USB hatlarını serbest bırak (OTG sürücüsü yönetir)
    pinMode(19, INPUT);
    pinMode(20, INPUT);

    msc_started = true;
    Serial.printf(TAG " Active – %lu blocks x %u B\n",
                  block_count, block_size);
    return true;
}

// ── MSC durdur ────────────────────────────────────────────────────────────
void msc_service_stop(void)
{
    if (!msc_started) return;

    // 1. Host'a medyayı çıkar — OS'un flush yapmasına zaman ver
    if (msc) msc->mediaPresent(false);
    vTaskDelay(pdMS_TO_TICKS(800));

    // 2. USB bağlantısını düzgün kes
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(200));

    // 3. USB hatlarını fiziksel olarak düşür
    pinMode(19, OUTPUT_OPEN_DRAIN); digitalWrite(19, LOW);
    pinMode(20, OUTPUT_OPEN_DRAIN); digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(150));

    // 4. PHY → Serial/JTAG
    phy_to_serial();
    pinMode(19, INPUT);
    pinMode(20, INPUT);

    // 5. SD sürücüsünü yeniden başlat
    sd_remount();

    msc_started = false;
    Serial.println(TAG " Stopped, SD remounted");
}

bool msc_service_is_active(void)
{
    return msc_started;
}
