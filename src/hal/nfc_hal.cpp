#include "nfc_hal.h"
#include <LilyGoLib.h>

#if defined(ARDUINO) && defined(USING_ST25R3916)

class DeferredIrqRadio : public RfalRfST25R3916Class {
  public:
    void serviceDeferredIrq() { st25r3916Isr(); }
};

static volatile bool nfcIrqPending = false;
static volatile uint32_t nfcIrqEdges = 0;
static uint32_t nfcIrqServices = 0;
static TaskHandle_t nfcIrqTaskHandle = nullptr;

static RfalRfST25R3916Class *nfcRadio() {
    return static_cast<RfalRfST25R3916Class *>(NFCReader.getRfalRf());
}

static DeferredIrqRadio *deferredIrqRadio() {
    return reinterpret_cast<DeferredIrqRadio *>(nfcRadio());
}

void ARDUINO_ISR_ATTR markNfcIrqPending() {
    nfcIrqPending = true;
    ++nfcIrqEdges;
    if (nfcIrqTaskHandle != nullptr) {
        BaseType_t higherPriorityTaskWoken = pdFALSE;
        vTaskNotifyGiveFromISR(nfcIrqTaskHandle, &higherPriorityTaskWoken);
        if (higherPriorityTaskWoken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

static void nfcIrqTask(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        uint8_t drainCount = 0;
        do {
            nfcIrqPending = false;
            instance.lockSPI(portMAX_DELAY);
            deferredIrqRadio()->serviceDeferredIrq();
            instance.unlockSPI();
            ++nfcIrqServices;
            ++drainCount;
        } while ((nfcIrqPending || digitalRead(NFC_INT) == HIGH) &&
                 drainCount < 8U);

        if (nfcIrqPending || digitalRead(NFC_INT) == HIGH) {
            xTaskNotifyGive(nfcIrqTaskHandle);
        }
    }
}

bool installDeferredIrqHandler() {
    detachInterrupt(NFC_INT);
    nfcIrqPending = false;
    nfcIrqEdges = 0;
    nfcIrqServices = 0;

    if (nfcIrqTaskHandle == nullptr) {
        const BaseType_t created = xTaskCreatePinnedToCore(
            nfcIrqTask, "nfc-irq", 4096, nullptr, 20,
            &nfcIrqTaskHandle, ARDUINO_RUNNING_CORE);
        if (created != pdPASS) {
            nfcIrqTaskHandle = nullptr;
            Serial.println("[NFC] Failed to create deferred IRQ task");
            return false;
        }
    }

    attachInterrupt(NFC_INT, markNfcIrqPending, RISING);

    if (digitalRead(NFC_INT) == HIGH) {
        nfcIrqPending = true;
        xTaskNotifyGive(nfcIrqTaskHandle);
    }
    return true;
}

void nfcServiceDeferredIrq() {
    if (nfcIrqTaskHandle != nullptr) {
        if (nfcIrqPending || digitalRead(NFC_INT) == HIGH) {
            xTaskNotifyGive(nfcIrqTaskHandle);
        }
        return;
    }

    if (nfcIrqPending || digitalRead(NFC_INT) == HIGH) {
        nfcIrqPending = false;
        instance.lockSPI(portMAX_DELAY);
        deferredIrqRadio()->serviceDeferredIrq();
        instance.unlockSPI();
        ++nfcIrqServices;
    }
}

enum NFCReaderState {
    ST_POLLING,
    ST_WAIT_RELEASED,
};

static uint8_t          rawBuffer[1024] = {0};
static NdefClass        ndef(&NFCReader);
static NFCReaderState   state = ST_POLLING;
static bool             _nfc_running = false;
static notify_callback_t ndef_notify_cb = NULL;
static ndef_event_callback_t ndef_event_cb = NULL;

static ReturnCode ndefRecordDumpType(const ndefRecord *record);
static ReturnCode ndefRtdDeviceInfoDump(const ndefType *devInfo, ndefTypeRtdDeviceInfo *devInfoData);
static ReturnCode ndefRtdTextDump(const ndefType *text, ndefRtdText * rtdText);
static ReturnCode ndefRtdUriDump(const ndefType *uri, ndefRtdUri *rtdUri);
static ReturnCode ndefRtdAarDump(const ndefType *aar, ndefConstBuffer *bufAarString);
static ReturnCode ndefMediaWifiDump(const ndefType *wifi, ndefTypeWifi *wifiConfig);
static ReturnCode ndefMediaVCardDump(const ndefType *vCard);
static ReturnCode ndefRecordDump(const ndefRecord *record, bool verbose);

static void ndefClassHandler()
{
    rfalNfcDevice *nfcDev;
    NFCReader.rfalNfcGetActiveDevice(&nfcDev);

    Serial.print("[NFC] UID: ");
    for (int i = 0; i < nfcDev->nfcidLen; i++) {
        Serial.print(nfcDev->nfcid[i], HEX);
        Serial.print(" ");
    }
    Serial.println();

    ReturnCode err = ndef.ndefPollerContextInitialization(nfcDev);
    if (err != ST_ERR_NONE) {
        Serial.println("[NFC] No NDEF support on this tag");
        return;
    }

    ndefInfo info;
    err = ndef.ndefPollerNdefDetect(&info);
    if (err != ST_ERR_NONE) {
        Serial.printf("[NFC] No NDEF message (err=%d)\n", err);
        return;
    }

    uint32_t actual_size = 0;
    memset(rawBuffer, 0, sizeof(rawBuffer));
    err = ndef.ndefPollerReadRawMessage(rawBuffer, sizeof(rawBuffer), &actual_size);
    if (err != ST_ERR_NONE) {
        Serial.println("[NFC] NDEF read failed");
        return;
    }

    ndefMessage ndefMsg;
    ndefConstBuffer ndefBuf;
    ndefBuf.buffer = rawBuffer;
    ndefBuf.length = actual_size;

    err = ndef.ndefMessageDecode(&ndefBuf, &ndefMsg);
    if (err != ST_ERR_NONE) {
        return;
    }

    ndefRecord *record = ndefMessageGetFirstRecord(&ndefMsg);
    while (record != NULL) {
        err = ndefRecordDump(record, false);
        if (err != ST_ERR_NONE) {
            return;
        }
        record = ndefMessageGetNextRecord(record);
    }
}

static void demoNotif(rfalNfcState st )
{
    if ( st == RFAL_NFC_STATE_WAKEUP_MODE ) {
        Serial.println("Wake Up mode started");
    } else if ( st == RFAL_NFC_STATE_POLL_TECHDETECT ) {
        Serial.println("Wake Up mode terminated. Polling for devices \r\n");
    } else if ( st == RFAL_NFC_STATE_POLL_SELECT ) {
        Serial.println("State poll select");
    } else if ( st == RFAL_NFC_STATE_START_DISCOVERY ) {
        Serial.println("State start discovery");
    } else if (st == RFAL_NFC_STATE_ACTIVATED) {
        if (ndef_notify_cb) {
            ndef_notify_cb();
        }

        ndefClassHandler();
        NFCReader.rfalNfcDeactivate(true);
        NFCReader.rfalNfcaPollerSleep();

#if POLLING
        rfalNfcaSensRes       sensRes;
        rfalNfcaSelRes        selRes;
        rfalNfcDevice *nfcDev;
        NFCReader.rfalNfcGetActiveDevice(&nfcDev);

        Serial.print("Operation completed\r\nTag can be removed from the field\r\n");
        NFCReader.rfalNfcaPollerInitialize();
        while (NFCReader.rfalNfcaPollerCheckPresence(RFAL_14443A_SHORTFRAME_CMD_WUPA, &sensRes) == ST_ERR_NONE) {
            if (((nfcDev->dev.nfca.type == RFAL_NFCA_T1T) && (!rfalNfcaIsSensResT1T(&sensRes))) ||
                    ((nfcDev->dev.nfca.type != RFAL_NFCA_T1T) && (NFCReader.rfalNfcaPollerSelect(nfcDev->dev.nfca.nfcId1, nfcDev->dev.nfca.nfcId1Len, &selRes) != ST_ERR_NONE))) {
                break;
            }
            Serial.println(".");
            NFCReader.rfalNfcaPollerSleep();
            delay(130);
        }
        Serial.println("Start discovery");
#else
        state = ST_WAIT_RELEASED;
#endif
    }
}

uint32_t interval = 0;

void loopNFCReader()
{
    if (!_nfc_running) return;

    nfcServiceDeferredIrq();

    instance.lockSPI(portMAX_DELAY);

#if POLLING
    NFCReader.rfalNfcWorker();
#else
    switch (state) {
    case ST_POLLING:
        NFCReader.rfalNfcWorker();
        break;
    case ST_WAIT_RELEASED: {
        rfalNfcaSensRes sensRes;
        rfalNfcaSelRes  selRes;
        rfalNfcDevice   *nfcDev;
        NFCReader.rfalNfcGetActiveDevice(&nfcDev);
        NFCReader.rfalNfcaPollerInitialize();
        ReturnCode err = NFCReader.rfalNfcaPollerCheckPresence(RFAL_14443A_SHORTFRAME_CMD_WUPA, &sensRes);
        if (err == ST_ERR_NONE) {
            if (((nfcDev->dev.nfca.type == RFAL_NFCA_T1T) && (!rfalNfcaIsSensResT1T(&sensRes))) ||
                    ((nfcDev->dev.nfca.type != RFAL_NFCA_T1T) &&
                     (NFCReader.rfalNfcaPollerSelect(nfcDev->dev.nfca.nfcId1, nfcDev->dev.nfca.nfcId1Len, &selRes) != ST_ERR_NONE))) {
                state = ST_POLLING;
                Serial.println("Start discovery");
                instance.unlockSPI();
                return ;
            }
            if (millis() > interval) {
                Serial.println("Operation completed,Tag can be removed from the field");
                interval = millis() + 1000;
            }
            NFCReader.rfalNfcaPollerSleep();
        } else if (err == ST_ERR_TIMEOUT) {
            state = ST_POLLING;
            Serial.println("Start discovery");
            instance.unlockSPI();
            return ;
        }
    }
    break;
    default:
        break;
    }
#endif

    instance.unlockSPI();
}

static ReturnCode ndefBufferPrint(const char *prefix, const ndefConstBuffer *bufString, const char *suffix)
{
    uint32_t i;
    if ((prefix == NULL) || (bufString == NULL) || (bufString->buffer == NULL) || (suffix  == NULL)) {
        return ST_ERR_PARAM;
    }
    Serial.print(prefix);
    for (i = 0; i < bufString->length; i++) {
        Serial.print((char)bufString->buffer[i]);
    }
    Serial.print(suffix);
    return ST_ERR_NONE;
}

static ReturnCode ndefBuffer8Print(const char *prefix, const ndefConstBuffer8 *bufString, const char *suffix)
{
    ndefConstBuffer buf;
    if (bufString == NULL) {
        return ST_ERR_PARAM;
    }
    buf.buffer = bufString->buffer;
    buf.length = bufString->length;
    return ndefBufferPrint(prefix, &buf, suffix);
}

static bool isPrintableASCII(const uint8_t *str, uint32_t strLen)
{
    uint32_t i;
    if ((str == NULL) || (strLen == 0)) {
        return false;
    }
    for (i = 0; i < strLen; i++) {
        if ((str[i] < 0x20) || (str[i] > 0x7E)) {
            return false;
        }
    }
    return true;
}

static ReturnCode ndefBufferDumpLine(const uint8_t *buffer, const uint32_t offset, uint32_t lineLength, uint32_t remaining)
{
    uint32_t j;
    if (buffer == NULL) {
        return ST_ERR_PARAM;
    }
    Serial.print(" [");
    Serial.print(offset, HEX);
    Serial.print("] ");

    for (j = 0; j < remaining; j++) {
        Serial.print(buffer[offset + j], HEX);
        Serial.print(" ");
    }

    for (j = 0; j < lineLength - remaining; j++) {
        Serial.print("   ");
    }

    Serial.print("|");
    for (j = 0; j < remaining; j++) {
        Serial.print((isPrintableASCII(&buffer[offset + j], 1) ? (char)buffer[offset + j] : '.'));
    }

    for (j = 0; j < lineLength - remaining; j++) {
        Serial.print("  ");
    }
    Serial.print(" |\r\n");
    return ST_ERR_NONE;
}

static ReturnCode ndefBufferDump(const char *string, const ndefConstBuffer *bufPayload, bool verbose)
{
    uint32_t bufferLengthMax = 32;
    const uint32_t lineLength = 8;
    uint32_t displayed;
    uint32_t remaining;
    uint32_t offset;
    if ((string == NULL) || (bufPayload == NULL)) {
        return ST_ERR_PARAM;
    }
    displayed = bufPayload->length;
    remaining = bufPayload->length;
    Serial.print(string);
    Serial.print(" (length ");
    Serial.print(bufPayload->length);
    Serial.print(")\r\n");
    if (bufPayload->buffer == NULL) {
        Serial.print(" <No chunk payload buffer>\r\n");
        return ST_ERR_NONE;
    }
    if (verbose == true) {
        bufferLengthMax = 256;
    }
    if (bufPayload->length > bufferLengthMax) {
        displayed = bufferLengthMax;
    }
    for (offset = 0; offset < displayed; offset += lineLength) {
        ndefBufferDumpLine(bufPayload->buffer, offset, lineLength, remaining > lineLength ? lineLength : remaining);
        remaining -= lineLength;
    }
    if (displayed < bufPayload->length) {
        Serial.print(" ... (truncated)\r\n");
    }
    return ST_ERR_NONE;
}

static ReturnCode ndefRecordDumpType(const ndefRecord *record)
{
    static ndefTypeRtdDeviceInfo   devInfoData;
    static ndefConstBuffer         bufAarString;
    static ndefTypeWifi            wifiConfig;
    static ndefRtdUri              url;
    static ndefRtdText             rtdText;

    ReturnCode err;
    ndefType   type;
    err = ndef.ndefRecordToType(record, &type);
    if (err != ST_ERR_NONE) {
        return err;
    }
    void *user_data = NULL;
    switch (type.id) {
    case NDEF_TYPE_EMPTY:
        Serial.print(" Empty record\r\n");
        break;
    case NDEF_TYPE_RTD_DEVICE_INFO:
        ndefRtdDeviceInfoDump(&type, &devInfoData);
        user_data = &devInfoData;
        break;
    case NDEF_TYPE_RTD_TEXT:
        ndefRtdTextDump(&type, &rtdText);
        user_data = &rtdText;
        break;
    case NDEF_TYPE_RTD_URI:
        ndefRtdUriDump(&type, &url);
        user_data = &url;
        break;
    case NDEF_TYPE_RTD_AAR:
        ndefRtdAarDump(&type, &bufAarString);
        user_data = &bufAarString;
        break;
    case NDEF_TYPE_MEDIA_VCARD:
        ndefMediaVCardDump(&type);
        break;
    case NDEF_TYPE_MEDIA_WIFI:
        ndefMediaWifiDump(&type, &wifiConfig);
        user_data = &wifiConfig;
        break;
    case NDEF_TYPE_ID_COUNT:
    default:
        break;
    }
    if (ndef_event_cb) {
        ndef_event_cb(type.id, user_data);
    }
    return ST_ERR_NOT_IMPLEMENTED;
}

static ReturnCode ndefRecordDump(const ndefRecord *record, bool verbose)
{
    static uint32_t index;
    ReturnCode err;

    if (record == NULL) {
        Serial.print("No record\r\n");
        return ST_ERR_NONE;
    }
    if (ndefHeaderIsSetMB(record)) {
        index = 1U;
    } else {
        index++;
    }

    err = ndefRecordDumpType(record);
    return ST_ERR_NONE;
}

static ReturnCode ndefRtdDeviceInfoDump(const ndefType *devInfo, ndefTypeRtdDeviceInfo *devInfoData)
{
    if (devInfo == NULL || devInfoData == NULL || devInfo->id != NDEF_TYPE_RTD_DEVICE_INFO) {
        return ST_ERR_PARAM;
    }
    ndef.ndefGetRtdDeviceInfo(devInfo, devInfoData);
    return ST_ERR_NONE;
}

static ReturnCode ndefRtdTextDump(const ndefType *text, ndefRtdText * rtdText)
{
    if (text == NULL || rtdText == NULL || text->id != NDEF_TYPE_RTD_TEXT) {
        return ST_ERR_PARAM;
    }
    ndef.ndefGetRtdText(text, &rtdText->utfEncoding, &rtdText->bufLanguageCode, &rtdText->bufSentence);
    return ST_ERR_NONE;
}

static ReturnCode ndefRtdUriDump(const ndefType *uri, ndefRtdUri *rtdUri)
{
    if (uri == NULL || rtdUri == NULL || uri->id != NDEF_TYPE_RTD_URI) {
        return ST_ERR_PARAM;
    }
    ndef.ndefGetRtdUri(uri, &rtdUri->bufProtocol, &rtdUri->bufUriString);
    return ST_ERR_NONE;
}

static ReturnCode ndefRtdAarDump(const ndefType *aar, ndefConstBuffer *bufAarString)
{
    if (aar == NULL || bufAarString == NULL || aar->id != NDEF_TYPE_RTD_AAR) {
        return ST_ERR_PARAM;
    }
    ndef.ndefGetRtdAar(aar, bufAarString);
    return ST_ERR_NONE;
}

static ReturnCode ndefMediaVCardTranslate(const ndefConstBuffer *bufText, ndefConstBuffer *bufTranslation)
{
    if ((bufText == NULL) || (bufTranslation == NULL)) {
        return ST_ERR_PROTO;
    }
    bufTranslation->buffer = bufText->buffer;
    bufTranslation->length = bufText->length;
    return ST_ERR_NONE;
}

static ReturnCode ndefMediaVCardDump(const ndefType *vCard)
{
    if (vCard == NULL || vCard->id != NDEF_TYPE_MEDIA_VCARD) {
        return ST_ERR_PARAM;
    }
    return ST_ERR_NONE;
}

static ReturnCode ndefMediaWifiDump(const ndefType *wifi, ndefTypeWifi *wifiConfig)
{
    if (wifi == NULL || wifiConfig == NULL || wifi->id != NDEF_TYPE_MEDIA_WIFI) {
        return ST_ERR_PARAM;
    }
    ndef.ndefGetWifi(wifi, wifiConfig);
    return ST_ERR_NONE;
}

bool beginNFC(notify_callback_t notify_cb, ndef_event_callback_t event_cb)
{
    ndef_notify_cb = notify_cb;
    ndef_event_cb = event_cb;
    rfalNfcDiscoverParam discover_params;
    discover_params.devLimit = 1;
    discover_params.techs2Find = RFAL_NFC_POLL_TECH_A;
    discover_params.GBLen = RFAL_NFCDEP_GB_MAX_LEN;
    discover_params.notifyCb = demoNotif;
    discover_params.totalDuration = 1000U;
    discover_params.wakeupEnabled = false;
    Serial.print("Starting discovery ");

    instance.lockSPI(portMAX_DELAY);
    NFCReader.rfalNfcInitialize();

    installDeferredIrqHandler();

    if (NFCReader.rfalNfcDiscover(&discover_params) != ST_ERR_NONE) {
        Serial.println("failed!");
        instance.unlockSPI();
        return false;
    }
    Serial.println("success.");
    state = ST_POLLING;
    _nfc_running = true;
    NFCReader.rfalNfcDeactivate(true);
    instance.unlockSPI();
    return true;
}

void deinitNFC()
{
    detachInterrupt(NFC_INT);
    nfcIrqPending = false;
    instance.lockSPI(portMAX_DELAY);
    NFCReader.rfalNfcDeactivate(false);
    instance.unlockSPI();
    _nfc_running = false;
}

#endif

