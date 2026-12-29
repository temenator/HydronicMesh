#pragma once
#include <stdint.h>
#include <string.h>
namespace hydronic {
constexpr uint8_t VERSION_BYTE = 2;
constexpr uint8_t MAGIC[3] = {'H','Y',VERSION_BYTE};
constexpr unsigned FRAME_BYTES = 36;
inline bool isHydronicFrame(const uint8_t *data, unsigned length) {
    return length==FRAME_BYTES && data && memcmp(data,MAGIC,sizeof(MAGIC))==0;
}
}
