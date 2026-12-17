#pragma once
#include <stdint.h>
#include <cstring>
#include <cstdio>

namespace RfidAuth {

// ISO/IEC 14443-A: UID de las tarjetas MIFARE que lee el RC522.
// ISO/IEC 27001:2022 A.5.15 Control de acceso: lista de tarjetas autorizadas para abrir el locker.
inline const char* const VALID_UIDS[] = {
    "AE EC 4B 07",
    "62 0A 5A 1B"
};
inline const size_t VALID_UIDS_COUNT = sizeof(VALID_UIDS) / sizeof(VALID_UIDS[0]);

inline bool isAuthorizedUID(const char* uidHex) {
    for (size_t i = 0; i < VALID_UIDS_COUNT; i++) {
        if (strcmp(uidHex, VALID_UIDS[i]) == 0) return true;
    }
    return false;
}

// ISO/IEC 27001:2022 A.8.28 Codificacion segura: nunca escribe mas alla del tamano del buffer.
inline void uidToHexString(const uint8_t* uidBytes, uint8_t size, char* outBuf, size_t outBufSize) {
    outBuf[0] = '\0';
    char piece[4];
    for (uint8_t i = 0; i < size; i++) {
        size_t used = strlen(outBuf);
        if (used >= outBufSize - 1) break;
        snprintf(piece, sizeof(piece), i == 0 ? "%02X" : " %02X", uidBytes[i]);
        strncat(outBuf, piece, outBufSize - used - 1);
    }
}

}
