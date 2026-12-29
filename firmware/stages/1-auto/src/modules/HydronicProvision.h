#pragma once
#include "FSCommon.h"
#include "SPILock.h"
#include <Preferences.h>
#include <mbedtls/sha256.h>

namespace hydronic {
// The private factory image carries this single-use record in LittleFS.
// Normal firmware builds and the source tree never contain the channel secret.
struct Provision {
    uint8_t magic[4];
    uint32_t role, local, peer;
    uint8_t key[32], digest[32];
};
static_assert(sizeof(Provision)==80, "HYD1 little-endian ESP32 layout");

inline bool installPair(Preferences &nv, uint32_t self)
{
    const char *path="/prefs/hydronic.seed";
    if (nv.getBool("pairDone",false)) return true;
    Provision s{};
    spiLock->lock();
    bool present=FSCom.exists(path);
    bool ok=false;
    if (present) {
        auto file=FSCom.open(path,FILE_O_READ);
        ok=file && file.size()==sizeof(s) &&
            file.read(reinterpret_cast<uint8_t*>(&s),sizeof(s))==sizeof(s);
        file.close();
    }
    spiLock->unlock();
    if (!present) return true; // Unpaired builds retain manual setup.
    uint8_t sum[32];
    if (!ok || memcmp(s.magic,"HYD1",4) || s.role!=HYDRONIC_ROLE ||
        s.local!=self || s.peer<4 || s.peer==self || isBroadcast(s.peer) ||
        owner.is_licensed || channels.getNumChannels()<2 ||
        mbedtls_sha256_ret(reinterpret_cast<const uint8_t*>(&s),48,sum,0)!=0 ||
        memcmp(s.digest,sum,32)) return false;
    bool varying=false;
    for (unsigned i=1;i<32;i++) varying |= s.key[i]!=s.key[0];
    if (!varying) return false;
    for (int i=2;i<channels.getNumChannels();++i) {
        const auto &other=channels.getByIndex(i);
        if (other.role!=meshtastic_Channel_Role_DISABLED &&
            !strcmp(other.settings.name,"Hydronic")) return false;
    }
    const auto old=channels.getByIndex(1);
    // Resume an interrupted save, but never replace a different user's channel.
    if (old.role!=meshtastic_Channel_Role_DISABLED &&
        (old.role!=meshtastic_Channel_Role_SECONDARY || strcmp(old.settings.name,"Hydronic") ||
         old.settings.id!=s.peer || old.settings.psk.size!=32 ||
         memcmp(old.settings.psk.bytes,s.key,32))) return false;
    meshtastic_Channel ch{};
    ch.index=1;
    ch.has_settings=true;
    ch.role=meshtastic_Channel_Role_SECONDARY;
    strcpy(ch.settings.name,"Hydronic");
    ch.settings.id=s.peer;
    ch.settings.psk.size=32;
    memcpy(ch.settings.psk.bytes,s.key,32);
    ch.settings.has_module_settings=true;
    ch.settings.module_settings.position_precision=0;
    ch.settings.uplink_enabled=false;
    ch.settings.downlink_enabled=false;
    channels.setChannel(ch);
    channels.onConfigChanged();
    if (!nodeDB->saveToDisk(SEGMENT_CHANNELS|SEGMENT_CONFIG|SEGMENT_DEVICESTATE)) {
        channels.setChannel(old);
        channels.onConfigChanged();
        return false;
    }
    if (!nv.putBool("pairDone",true)) return false;
    spiLock->lock();
    bool removed=FSCom.remove(path);
    spiLock->unlock();
    if (!removed) LOG_WARN("Hydronic seed cleanup pending");
    return true;
}
}
