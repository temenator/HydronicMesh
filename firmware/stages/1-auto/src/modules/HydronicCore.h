#pragma once
#include <stdint.h>
namespace hydronic {
// Shared, clock-injected state machine. All elapsed times use unsigned subtraction.
struct Cycle {
    uint32_t since = 0;
    int phase = 7; // 4 starting, 5 running, 6 stopping, 7 stopped
    uint32_t last = 0;
    int lastOp = 0;

    void tick(uint32_t now) {
        if (phase == 4 && now - since >= 5000) { phase = 5; since += 5000; }
        if (phase == 5 && now - since >= 20000) { phase = 6; since += 20000; }
        if (phase == 6 && now - since >= 5000) { phase = 7; since += 5000; }
    }
    uint32_t left(uint32_t now) {
        uint32_t duration = 5000;
        if (phase == 5) duration = 20000;
        if (phase == 7 || now - since >= duration) return 0;
        return (duration - (now - since) + 999) / 1000;
    }
    bool led(uint32_t now) {
        return phase == 5 || (phase == 4 && ((now-since)/500)%2 == 0)
                          || (phase == 6 && ((now-since)/125)%2 == 0);
    }
    bool authorized(uint32_t from, uint32_t peer, uint32_t to, uint32_t me, bool secure) {
        return secure && peer != 0 && peer != 0xffffffff && peer != me && from == peer && to == me;
    }
    bool valid(int op, uint32_t id) {
        return op >= 1 && op <= 3 && id != 0 && (id > last || (id == last && op == lastOp));
    }
    bool apply(int op, uint32_t id, uint32_t now) {
        tick(now);
        if (!valid(op,id)) return false;
        if (id == last) return true;
        last = id;
        lastOp = op;
        if (op == 2 && (phase == 4 || phase == 5)) { phase = 6; since = now; }
        else if (op == 1 && phase == 7) { phase = 4; since = now; }
        return true;
    }
};
struct View {
    uint32_t id = 0;
    uint32_t at = 0;
    uint32_t seconds = 0;
    int phase = 0;
    int rank = 0;
    bool waiting = false;
    void begin(uint32_t n, uint32_t now) {
        id = n; at = now; phase = 0; seconds = 0; rank = 0; waiting = true;
    }
    bool receive(uint32_t n, int code, uint32_t left, uint32_t now) {
        if (n == 0 || n != id || code < 4 || code > 9 || left > 20) return false;
        int next = code == 9 ? 1 : code;
        if (next < rank || (next == rank && left >= seconds)) return false;
        rank = next; phase = code; seconds = left; at = now;
        waiting = code == 9;
        return true;
    }
    bool lost(uint32_t now) {
        return id != 0 && phase != 7 && phase != 8 && now - at >= seconds * 1000 + 8000;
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
