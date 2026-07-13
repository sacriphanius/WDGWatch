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

static USBMSC *msc         = nullptr;
static bool    msc_started  = false;
static bool    usb_began    = false;   // USB.begin() sadece bir kez çağrılır

// ── SPI kilitli raw okuma ──────────────────────────────────────────────────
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

// ── SPI kilitli raw yazma ──────────────────────────────────────────────────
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

// ── PHY geçişi: USB Serial/JTAG → OTG Native ──────────────────────────────
static void phy_switch_to_otg(void)
{
    // Serial/JTAG transceiver'ı devre dışı bırak
    CLEAR_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG,
                        USB_SERIAL_JTAG_USB_PAD_ENABLE);
    usb_serial_jtag_ll_phy_disable_pull_override();

    // Native OTG PHY'ı etkinleştir
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_USB_PAD_ENABLE);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);
    SET_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
}

// ── PHY geçişi: OTG Native → USB Serial/JTAG ──────────────────────────────
static void phy_restore_serial(void)
{
    // OTG Native'i kapat
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_USB_PHY_SEL);
    CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL);

    // Serial/JTAG transceiver'ı geri aç
    usb_serial_jtag_ll_phy_enable_external(false);
    usb_serial_jtag_ll_phy_enable_pad(true);

    usb_serial_jtag_pull_override_vals_t pull_vals = {
        .dp_pu = true,
        .dm_pu = false,
        .dp_pd = false,
        .dm_pd = false
    };
    usb_serial_jtag_ll_phy_enable_pull_override(&pull_vals);
    SET_PERI_REG_MASK(USB_SERIAL_JTAG_CONF0_REG,
                      USB_SERIAL_JTAG_USB_PAD_ENABLE);
}

// ── Servis başlat ──────────────────────────────────────────────────────────
bool msc_service_start(void)
{
    if (msc_started) return true;

    // SD kart hazır mı?
    uint32_t block_count = SD.numSectors();
    uint16_t block_size  = SD.sectorSize();
    if (block_count == 0 || block_size == 0) {
        Serial.println(TAG " Error: SD card not mounted");
        return false;
    }

    // Fiziksel USB hatlarını önce düşür
    pinMode(19, OUTPUT_OPEN_DRAIN); digitalWrite(19, LOW);
    pinMode(20, OUTPUT_OPEN_DRAIN); digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(100));

    // PHY'ı OTG moduna al
    phy_switch_to_otg();

    if (!msc) {
        // İlk aktivasyon: USBMSC nesnesini oluştur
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
    } else {
        // Sonraki aktivasyonlar: medyayı tekrar hazır işaretle
        msc->mediaPresent(true);
    }

    if (!usb_began) {
        // USB stack'i sadece bir kez başlat
        USB.firmwareVersion(0x0100);
        USB.begin();
        usb_began = true;
        vTaskDelay(pdMS_TO_TICKS(200));
    } else {
        // Stack zaten çalışıyor, sadece D+ hattını çek (tud_connect)
        tud_connect();
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    // USB hatlarını serbest bırak (OTG sürücüsü üstlenir)
    pinMode(19, INPUT);
    pinMode(20, INPUT);

    msc_started = true;
    Serial.println(TAG " USB Mass Storage active");
    return true;
}

// ── Servis durdur ──────────────────────────────────────────────────────────
void msc_service_stop(void)
{
    if (!msc_started) return;

    // Host'a medyanın çıkarıldığını bildir
    if (msc) {
        msc->mediaPresent(false);
    }
    vTaskDelay(pdMS_TO_TICKS(150));

    // USB bağlantısını kes (D+ hattını düşür)
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));

    // Fiziksel USB hatlarını düşür
    pinMode(19, OUTPUT_OPEN_DRAIN); digitalWrite(19, LOW);
    pinMode(20, OUTPUT_OPEN_DRAIN); digitalWrite(20, LOW);
    vTaskDelay(pdMS_TO_TICKS(100));

    // PHY'ı Serial/JTAG moduna geri al
    phy_restore_serial();

    // USB hatlarını serbest bırak
    pinMode(19, INPUT);
    pinMode(20, INPUT);

    // SD sürücüsünü yeniden başlat (MSC süresince state bozulmuş olabilir)
    SD.end();
    vTaskDelay(pdMS_TO_TICKS(50));
    if (!instance.installSD()) {
        Serial.println(TAG " Warning: SD remount failed, retrying...");
        vTaskDelay(pdMS_TO_TICKS(200));
        instance.installSD();
    }

    msc_started = false;
    Serial.println(TAG " USB MSC disabled, SD remounted");
}

// ── Durum sorgu ────────────────────────────────────────────────────────────
bool msc_service_is_active(void)
{
    return msc_started;
}
