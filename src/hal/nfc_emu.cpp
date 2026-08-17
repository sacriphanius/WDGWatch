#include "nfc_emu.h"

#if defined(ARDUINO) && defined(USING_ST25R3916)

namespace {
Type2Tag type2Tag;
Type4NdefTag type4Tag;

uint8_t receiveBuffer[64] = {};
uint8_t responseBuffer[Type4NdefTag::kMaxNdefFileSize + 2U] = {};
uint16_t receiveLengthBits = 0;
bool emuActive = false;
bool transceiveActive = false;
EmuType currentEmuMode = EmuType::TYPE2_REPLAY;

uint8_t emulatedUid[7] = {};
uint8_t emulatedUidLength = 0;
uint8_t emulatedAtqa[2] = {0x44, 0x00};
uint8_t emulatedSak = 0x00;

uint8_t *type4RxData = nullptr;
uint16_t *type4RxLength = nullptr;
uint16_t type4ResponseLength = 0;
bool type4ExchangeActive = false;
bool type4ResponsePending = false;
bool type4SessionActive = false;
bool type4Restarting = false;

static RfalRfST25R3916Class *nfcRadio() {
    return static_cast<RfalRfST25R3916Class *>(NFCReader.getRfalRf());
}

static bool startType2ListenMode() {
    rfalLmConfPA configA = {};
    memcpy(configA.nfcid, emulatedUid, emulatedUidLength);
    configA.nfcidLen = (emulatedUidLength == 4) ? RFAL_LM_NFCID_LEN_04 : RFAL_LM_NFCID_LEN_07;
    configA.SENS_RES[0] = emulatedAtqa[0];
    configA.SENS_RES[1] = emulatedAtqa[1];
    configA.SEL_RES = emulatedSak;

    receiveLengthBits = 0;
    transceiveActive = false;
    auto *rf = nfcRadio();

    ReturnCode err = rf->RfalRfST25R3916Class::rfalListenStart(
        RFAL_LM_MASK_NFCA,
        &configA,
        nullptr,
        nullptr,
        receiveBuffer,
        static_cast<uint16_t>(sizeof(receiveBuffer) * 8),
        &receiveLengthBits);

    if (err != ST_ERR_NONE) {
        Serial.printf("[NFC-EMU] rfalListenStart failed: %u\n", err);
        emuActive = false;
        return false;
    }

    emuActive = true;
    currentEmuMode = EmuType::TYPE2_REPLAY;
    Serial.printf("[NFC-EMU] Type-2 Listen active profile=%s\n", type2Tag.profileName());
    return true;
}

static void finishReaderSession(ReturnCode result) {
    auto *rf = nfcRadio();
    if (result != ST_ERR_NONE) {
        Serial.printf("[NFC-EMU] Session ended: %u\n", result);
    }
    rf->RfalRfST25R3916Class::rfalListenStop();
    emuActive = false;
    transceiveActive = false;
    startType2ListenMode();
}

static void startType2Response(size_t commandLength) {
    auto *rf = nfcRadio();

    const size_t responseLength = type2Tag.process(
        receiveBuffer, commandLength, responseBuffer, sizeof(responseBuffer));

    if (responseLength == 0) {
        finishReaderSession(ST_ERR_NONE);
        return;
    }

    receiveLengthBits = 0;
    rfalTransceiveContext context = {};
    context.txBuf = responseBuffer;
    context.txBufLen = static_cast<uint16_t>(responseLength * 8U);
    context.rxBuf = receiveBuffer;
    context.rxBufLen = static_cast<uint16_t>(sizeof(receiveBuffer) * 8U);
    context.rxRcvdLen = &receiveLengthBits;
    context.flags = RFAL_TXRX_FLAGS_DEFAULT;
    context.fwt = rfalConvMsTo1fc(500);

    ReturnCode err = rf->RfalRfST25R3916Class::rfalStartTransceive(&context);
    if (err != ST_ERR_NONE) {
        finishReaderSession(err);
        return;
    }

    transceiveActive = true;
}

static bool startType4Discovery() {
    if (NFCReader.rfalNfcGetState() != RFAL_NFC_STATE_IDLE) {
        Serial.printf("[NFC-T4] RFAL is not idle: %u\n", static_cast<unsigned>(NFCReader.rfalNfcGetState()));
        return false;
    }

    rfalNfcDiscoverParam params;
    memset(&params, 0, sizeof(params));
    params.devLimit = 1;
    params.techs2Find = RFAL_NFC_LISTEN_TECH_A;
    params.totalDuration = 1000U;
    params.notifyCb = nullptr;
    params.lmConfigPA.nfcidLen = (emulatedUidLength == 4U) ? RFAL_LM_NFCID_LEN_04 : RFAL_LM_NFCID_LEN_07;
    memcpy(params.lmConfigPA.nfcid, emulatedUid, emulatedUidLength);
    params.lmConfigPA.SENS_RES[0] = emulatedAtqa[0];
    params.lmConfigPA.SENS_RES[1] = emulatedAtqa[1];
    params.lmConfigPA.SEL_RES = emulatedSak;

    type4RxData = nullptr;
    type4RxLength = nullptr;
    type4ResponseLength = 0;
    type4ExchangeActive = false;
    type4ResponsePending = false;
    type4SessionActive = false;
    type4Restarting = false;
    type4Tag.resetSession();

    ReturnCode err = NFCReader.rfalNfcDiscover(&params);
    if (err != ST_ERR_NONE) {
        Serial.printf("[NFC-T4] Listen discovery failed: %u\n", err);
        emuActive = false;
        return false;
    }

    emuActive = true;
    currentEmuMode = EmuType::TYPE4_NDEF;
    Serial.println("[NFC-T4] Listen active ISO-DEP Type 4 NDEF");
    return true;
}

static void serviceType4Emulator() {
    for (uint8_t i = 0; i < 6U; ++i) {
        nfcServiceDeferredIrq();
        NFCReader.rfalNfcWorker();
        nfcServiceDeferredIrq();
    }

    const rfalNfcState rfState = NFCReader.rfalNfcGetState();
    if (type4Restarting) {
        if (rfState == RFAL_NFC_STATE_IDLE) {
            startType4Discovery();
        } else if (rfState != RFAL_NFC_STATE_DEACTIVATION) {
            type4Restarting = false;
        }
        return;
    }

    if (!type4SessionActive && rfState == RFAL_NFC_STATE_ACTIVATED) {
        rfalNfcDevice *device = nullptr;
        ReturnCode err = NFCReader.rfalNfcGetActiveDevice(&device);
        if (err == ST_ERR_NONE && device != nullptr) {
            type4Tag.resetSession();
            type4RxData = nullptr;
            type4RxLength = nullptr;
            err = NFCReader.rfalNfcDataExchangeStart(nullptr, 0, &type4RxData, &type4RxLength, RFAL_FWT_NONE);
            if (err == ST_ERR_NONE) {
                type4SessionActive = true;
                type4ExchangeActive = true;
                Serial.println("[NFC-T4] ISO-DEP session activated");
            }
        }
        return;
    }

    if (type4ResponsePending) {
        if (rfState != RFAL_NFC_STATE_DATAEXCHANGE_DONE) return;
        type4RxData = nullptr;
        type4RxLength = nullptr;
        ReturnCode err = NFCReader.rfalNfcDataExchangeStart(
            responseBuffer, type4ResponseLength, &type4RxData, &type4RxLength, RFAL_FWT_NONE);
        if (err != ST_ERR_NONE) {
            startType4Discovery();
            return;
        }
        type4ResponsePending = false;
        type4ExchangeActive = true;
        return;
    }

    if (!type4ExchangeActive) return;

    ReturnCode err = NFCReader.rfalNfcDataExchangeGetStatus();
    if (err == ST_ERR_BUSY) return;
    if (err != ST_ERR_NONE || type4RxData == nullptr || type4RxLength == nullptr) {
        startType4Discovery();
        return;
    }

    const size_t commandLength = *type4RxLength;
    type4ResponseLength = static_cast<uint16_t>(
        type4Tag.process(type4RxData, commandLength, responseBuffer, sizeof(responseBuffer)));
    if (type4ResponseLength < 2U) {
        startType4Discovery();
        return;
    }

    type4ExchangeActive = false;
    type4ResponsePending = true;
}
}

bool nfc_emu_start(const uint8_t *uid, uint8_t uid_len, const char *ndef_text, uint8_t sak, const uint8_t *atqa) {
    if (uid == nullptr || (uid_len != 4 && uid_len != 7)) return false;

    installDeferredIrqHandler();

    memcpy(emulatedUid, uid, uid_len);
    emulatedUidLength = uid_len;
    emulatedSak = sak;
    if (atqa != nullptr) {
        emulatedAtqa[0] = atqa[0];
        emulatedAtqa[1] = atqa[1];
    } else {
        emulatedAtqa[0] = (uid_len == 4U) ? 0x04U : 0x44U;
        emulatedAtqa[1] = 0x00U;
    }

    type2Tag.begin(uid, ndef_text ? ndef_text : "WDGWatch NFC");

    Serial.printf("[NFC-EMU] Starting Type-2 NDEF emulation for UID %02X:%02X:%02X:%02X\n",
                  uid[0], uid[1], uid[2], uid[3]);

    instance.lockSPI(portMAX_DELAY);
    bool ret = startType2ListenMode();
    instance.unlockSPI();
    return ret;
}

bool nfc_emu_start_raw(const uint8_t *uid, uint8_t uid_len, const uint8_t *memory, size_t memory_len, uint8_t sak, const uint8_t *atqa) {
    if (uid == nullptr || (uid_len != 4 && uid_len != 7) || !type2Tag.beginRaw(memory, memory_len)) {
        return false;
    }

    installDeferredIrqHandler();

    memcpy(emulatedUid, uid, uid_len);
    emulatedUidLength = uid_len;
    emulatedSak = sak;
    if (atqa != nullptr) {
        emulatedAtqa[0] = atqa[0];
        emulatedAtqa[1] = atqa[1];
    } else {
        emulatedAtqa[0] = (uid_len == 4U) ? 0x04U : 0x44U;
        emulatedAtqa[1] = 0x00U;
    }

    Serial.printf("[NFC-EMU] Starting Raw Tag Replay for UID %02X:%02X:%02X:%02X\n",
                  uid[0], uid[1], uid[2], uid[3]);

    instance.lockSPI(portMAX_DELAY);
    bool ret = startType2ListenMode();
    instance.unlockSPI();
    return ret;
}

bool nfc_emu_start_type4(const uint8_t *uid, uint8_t uid_len, const uint8_t *ndef_msg, size_t ndef_len, uint8_t sak, const uint8_t *atqa) {
    if (uid == nullptr || (uid_len != 4 && uid_len != 7) || !type4Tag.beginFromNdef(ndef_msg, ndef_len)) {
        return false;
    }

    installDeferredIrqHandler();

    memcpy(emulatedUid, uid, uid_len);
    emulatedUidLength = uid_len;
    emulatedSak = sak;
    if (atqa != nullptr) {
        emulatedAtqa[0] = atqa[0];
        emulatedAtqa[1] = atqa[1];
    } else {
        emulatedAtqa[0] = (uid_len == 4U) ? 0x04U : 0x44U;
        emulatedAtqa[1] = 0x00U;
    }

    Serial.printf("[NFC-EMU] Starting Type-4 ISO-DEP Emulation for UID %02X:%02X:%02X:%02X\n",
                  uid[0], uid[1], uid[2], uid[3]);

    instance.lockSPI(portMAX_DELAY);
    bool ret = startType4Discovery();
    instance.unlockSPI();
    return ret;
}

bool nfc_emu_loop(void) {
    if (!emuActive) return false;

    instance.lockSPI(portMAX_DELAY);

    if (currentEmuMode == EmuType::TYPE4_NDEF) {
        serviceType4Emulator();
        instance.unlockSPI();
        return true;
    }

    auto *rf = nfcRadio();
    nfcServiceDeferredIrq();

    rf->RfalRfST25R3916Class::rfalWorker();

    if (transceiveActive) {
        ReturnCode lastError = rf->RfalRfST25R3916Class::rfalGetTransceiveStatus();
        if (lastError == ST_ERR_BUSY) {
            instance.unlockSPI();
            return true;
        }

        transceiveActive = false;
        if (lastError != ST_ERR_NONE || receiveLengthBits == 0) {
            finishReaderSession(lastError);
            instance.unlockSPI();
            return true;
        }

        const size_t commandLength = (receiveLengthBits + 7U) / 8U;
        startType2Response(commandLength);
        instance.unlockSPI();
        return true;
    }

    bool dataReceived = false;
    rfalBitRate bitRate = RFAL_BR_KEEP;
    const rfalLmState listenState =
        rf->RfalRfST25R3916Class::rfalListenGetState(&dataReceived, &bitRate);

    if (listenState == RFAL_LM_STATE_NOT_INIT) {
        emuActive = false;
        Serial.println("[NFC-EMU] Listen worker returned NOT_INIT - restarting");
        startType2ListenMode();
        instance.unlockSPI();
        return false;
    }

    if (dataReceived && receiveLengthBits > 0) {
        const size_t commandLength = (receiveLengthBits + 7U) / 8U;
        startType2Response(commandLength);
    }

    instance.unlockSPI();
    return true;
}

void nfc_emu_stop(void) {
    if (emuActive) {
        instance.lockSPI(portMAX_DELAY);
        detachInterrupt(NFC_INT);
        if (currentEmuMode == EmuType::TYPE2_REPLAY) {
            nfcRadio()->RfalRfST25R3916Class::rfalListenStop();
        } else {
            NFCReader.rfalNfcDeactivate(false);
        }
        emuActive = false;
        transceiveActive = false;
        type4ExchangeActive = false;
        type4ResponsePending = false;
        type4SessionActive = false;
        instance.unlockSPI();
        Serial.println("[NFC-EMU] Emulation stopped.");
    }
}

bool nfc_emu_is_active(void) {
    return emuActive;
}

#endif

