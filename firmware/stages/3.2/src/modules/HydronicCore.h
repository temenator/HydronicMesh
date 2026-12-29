#pragma once
#include <stdint.h>
namespace hydronic {
struct Cycle {
    uint32_t since=0, last=0;
    int phase=7, lastOp=0;
    void tick(uint32_t now) {
        if (phase==5 && now-since>=1800000U) phase=7;
    }
    uint32_t left(uint32_t now) const {
        if (phase!=5 || now-since>=1800000U) return 0;
        return (1800000U-(now-since)+999U)/1000U;
    }
    bool authorized(uint32_t from,uint32_t peer,uint32_t to,uint32_t me,bool secure) {
        return secure && peer && peer!=UINT32_MAX && from==peer && to==me && me!=peer;
    }
    bool valid(int op,uint32_t id) {
        return op>=1 && op<=3 && id && (id>last || (id==last && op==lastOp));
    }
    bool apply(int op,uint32_t id,uint32_t now) {
        tick(now);
        if (!valid(op,id)) return false;
        if (last==id) return true;
        last=id; lastOp=op;
        if (op==2) phase=7;
        if (op==1 && phase==7) { since=now; phase=5; }
        return true;
    }
};
struct View {
    uint32_t id=0, at=0, seconds=0;
    int phase=0, op=0;
    bool waiting=false;
    void begin(uint32_t n,uint32_t now,int action) {
        id=n; at=now; phase=0; seconds=0; waiting=true; op=action;
    }
    bool receive(uint32_t n,int code,uint32_t left,uint32_t now) {
        if (!id || n!=id || phase==7 || phase==8) return false;
        if (code==5) {
            if (!left || left>1800 || op==2 || !waiting) return false;
        } else if ((code!=7 && code!=8) || left) return false;
        phase=code; seconds=left; at=now; waiting=false;
        return true;
    }
    bool lost(uint32_t now) const {
        return id && (waiting || phase==5) && now-at>=seconds*1000U+8000U;
    }
    int display(uint32_t now) const {
        if (phase==8 || lost(now)) return -2;
        bool visible=((now-at)/500U)%2U==0;
        if (waiting) return op==1?(visible?-3:-5):op==2?-4:-1;
        if (phase==7) return now-at<3000U && visible ? -6 : -5;
        uint32_t age=(now-at)/1000U;
        return age<seconds?int((seconds-age+59)/60):-1;
    }
};
struct PrgKey {
    // Arm only after a stable release. Holding PRG during startup must do nothing.
    bool armed = false;
    bool raw = false;
    bool down = false;
    bool sentStop = false;
    uint32_t at = 0;
    uint32_t began = 0;
    int sample(bool value, uint32_t now) {
        if (value != raw) { raw = value; at = now; }
        if (!armed) {
            if (!raw && now - at >= 40) armed = true;
            return 0;
        }
        if (raw != down && now - at >= 40) {
            down = raw;
            if (down) {
                began = at;
                sentStop = false;
            } else {
                if (sentStop) return 0;
                // Classify by the release edge, excluding release debounce time.
                return at - began >= 1000 ? 2 : 1;
            }
        }
        if (raw && down && !sentStop && now - began >= 1000) {
            sentStop = true;
            return 2;
        }
        return 0;
    }
};
}
