#pragma once
#include <stdint.h>

namespace boost {
enum class Mode : uint8_t { Eco, Balanced, Performance, Game, Automatic };
enum class Work : uint8_t { Idle, App, Storage, Game };

inline Mode decode(unsigned value) {
    return value <= unsigned(Mode::Automatic) ? Mode(value) : Mode::Automatic;
}
inline int busyPercent(uint64_t idle, uint64_t elapsed) {
    if (!elapsed) return -1;
    // A context switch can charge the tail of the preceding sample.
    if (idle > elapsed + 10000) return -1;
    return idle >= elapsed ? 0 : int(((elapsed - idle) * 100 + elapsed / 2) / elapsed);
}
struct Policy {
    Mode effective = Mode::Balanced, candidate = Mode::Balanced;
    uint32_t since = 0;
    Mode update(Mode selected, Work work, int load, uint32_t now, bool protection) {
        Mode next = selected;
        bool immediate = true;
        if (protection) next = Mode::Balanced;
        else if (selected == Mode::Automatic) {
            if (work == Work::Game) next = Mode::Game;
            else if (effective == Mode::Game) next = Mode::Balanced;
            else {
                immediate = false;
                if (work == Work::Storage || load >= 78 ||
                    (effective == Mode::Performance && load >= 58)) next = Mode::Performance;
                else if (work == Work::Idle && load >= 0 &&
                         load < (effective == Mode::Eco ? 40 : 22)) next = Mode::Eco;
                else next = Mode::Balanced;
            }
        }
        if (candidate != next) { candidate = next; since = now; }
        if (immediate || now - since >= (next == Mode::Eco ? 12000u : 4000u)) effective = next;
        return effective;
    }
};
struct Pool {
    uint32_t total = 0, free = 0, largest = 0, minimum = 0;
    uint32_t used() const { return total >= free ? total - free : 0; }
    int percent() const { return total ? int(uint64_t(used()) * 100 / total) : -1; }
    // Portion of free bytes outside the largest contiguous block.
    int fragmentation() const { return free ? int(100 - uint64_t(largest) * 100 / free) : -1; }
};
struct Frames {
    uint64_t first = 0, previous = 0, intervals = 0;
    uint32_t shortest = UINT32_MAX, longest = 0, last = 0;
    void present(uint64_t now) {
        if (previous && now > previous) {
            last = uint32_t(now - previous);
            if (last < shortest) shortest = last;
            if (last > longest) longest = last;
            ++intervals;
        } else first = now;
        previous = now;
    }
    unsigned average10() const {
        return intervals ? unsigned(intervals * 10000000ULL / (previous - first)) : 0;
    }
};
}
