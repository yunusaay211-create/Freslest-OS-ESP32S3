#pragma once
#include <stdint.h>
namespace storage {
// Logical regular-file I/O since boot, not raw bus traffic or directory handles.
struct Counters { uint64_t read,written; unsigned open; };
Counters counters(unsigned volume);
}
