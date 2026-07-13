#include "msc_service.h"
#include <USB.h>
#include <USBMSC.h>
#include <SD.h>
#include <SPI.h>
#include <LilyGoLib.h>

#define TAG          "[MSC]"
#define WDG_SD_CS    21
#define WDG_SD_FREQ  4000000U

// Statik tanımlama: TinyUSB başlatılmadan önce arayüzü kaydeder
static USBMSC msc;
static bool   msc_started = false;
static bool   s_inited    = false;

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

// Host'un eject (START STOP UNIT) komutunu karşıla
static bool wdg_msc_start_stop(uint8_t power_condition,
                                bool start, bool load_eject)
{
    if (load_eject && !start) {
        msc.mediaPresent(false);
        msc_started = false;
    }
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

// ── Erken Kayıt: TinyUSB başlamadan önce interface tanımlanır ──────────────
void msc_service_init(void)
{
    if (s_inited) return;

    msc.vendorID("LILYGO");
    msc.productID("WATCH-S3-SD");
    msc.productRevision("1.0");
    msc.onRead(wdg_msc_read);
    msc.onWrite(wdg_msc_write);
    msc.onStartStop(wdg_msc_start_stop);
    
    // Medya takılı değil olarak başlatılır (Bilgisayarda başlangıçta boş görünür)
    msc.mediaPresent(false);
    msc.isWritable(true);
    
    msc.begin(0, 0);
    s_inited = true;
}

// ── MSC Başlat (Diski host bilgisayara yerleştirilmiş gösterir) ────────────
bool msc_service_start(void)
{
    if (!s_inited) return false;
    if (msc_started) return true;

    uint32_t block_count = SD.numSectors();
    uint16_t block_size  = SD.sectorSize();
    if (block_count == 0 || block_size == 0) {
        Serial.println(TAG " Error: SD not ready");
        return false;
    }

    // Geometriyi güncelle ve medyayı yerleştirilmiş göster
    msc.begin(block_count, block_size);
    msc.mediaPresent(true);

    msc_started = true;
    Serial.printf(TAG " Active – Media Present (%lu blocks)\n", block_count);
    return true;
}

// ── MSC Durdur (Diski host bilgisayardan çıkartılmış gösterir) ─────────────
void msc_service_stop(void)
{
    if (!msc_started) return;

    // Medyayı çıkarılmış olarak işaretle (Host'a eject bildirir)
    msc.mediaPresent(false);
    
    // OS'un kalan disk işlemlerini bitirmesi için süre ver
    vTaskDelay(pdMS_TO_TICKS(800));

    // SD kartı cihazın yerel kullanımı için yeniden mount et
    sd_remount();

    msc_started = false;
    Serial.println(TAG " Stopped – Media Ejected");
}

bool msc_service_is_active(void)
{
    return msc_started;
}
