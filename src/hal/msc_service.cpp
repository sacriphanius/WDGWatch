#include "msc_service.h"
#include <USB.h>
#include <USBMSC.h>
#include <SD.h>
#include <SPI.h>
#include <LilyGoLib.h>
#include "tusb.h"

#define TAG          "[MSC]"
#define WDG_SD_CS    21
#define WDG_SD_FREQ  4000000U

static USBMSC *msc        = nullptr;
static bool    msc_started = false;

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

// ── SD yeniden bağla (EXPANDS_SD_DET atlanır) ────────────────────────────
static bool sd_remount(void)
{
    SD.end();
    vTaskDelay(pdMS_TO_TICKS(400));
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
// Cihaz ARDUINO_USB_MODE=1 (TinyUSB OTG) ile çalışıyor.
// PHY zaten OTG native – PHY'a hiç dokunmuyoruz.
// tud_disconnect + tud_connect ile host yeniden enumerate ediyor.
bool msc_service_start(void)
{
    if (msc_started) return true;

    uint32_t block_count = SD.numSectors();
    uint16_t block_size  = SD.sectorSize();
    if (block_count == 0 || block_size == 0) {
        Serial.println(TAG " Error: SD not ready");
        return false;
    }

    if (!msc) {
        // İlk aktivasyon – USBMSC nesnesini oluştur ve TinyUSB'ye kayıt et.
        // NOT: USB.begin() Arduino init sırasında zaten çağrıldı.
        //      new USBMSC() → tinyusb_enable_interface(MSC) → kabul edilir
        //      çünkü framework bu noktada henüz driver'ı install etmemiş olabilir.
        //      Her iki durumda da aşağıdaki begin() + disconnect/connect yeterli.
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
        // Sonraki aktivasyonlar
        msc->begin(block_count, block_size);
        msc->mediaPresent(true);
    }

    // Host'a yeniden enumerate yaptır (PHY'a dokunmuyoruz – OTG'de kalıyoruz)
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));
    tud_connect();
    vTaskDelay(pdMS_TO_TICKS(200));

    msc_started = true;
    Serial.printf(TAG " Active – %lu blocks x %u B\n",
                  block_count, block_size);
    return true;
}

// ── MSC durdur ────────────────────────────────────────────────────────────
// PHY'a DOKUNMUYORUZ – cihaz OTG native'de kalır.
// Durdurunca CDC (/dev/ttyACM0) ve HID/BadUSB yeniden devreye girer.
void msc_service_stop(void)
{
    if (!msc_started) return;

    // Host'a medyayı çıkar, flush için bekle
    if (msc) msc->mediaPresent(false);
    vTaskDelay(pdMS_TO_TICKS(800));

    // USB bağlantısını kes
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));

    // SD sürücüsünü yeniden başlat
    sd_remount();

    // USB'yi yeniden bağla – CDC + HID arayüzleri geri gelir
    tud_connect();
    vTaskDelay(pdMS_TO_TICKS(300));

    msc_started = false;
    Serial.println(TAG " Stopped – CDC/HID restored");
}

bool msc_service_is_active(void)
{
    return msc_started;
}
