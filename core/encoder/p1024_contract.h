/* Private Bridge/FFmpeg ABI; LGPL-2.1-or-later. User-owned AVFrame opaque_ref. */
#ifndef BRIDGE_P1024_CONTRACT_H
#define BRIDGE_P1024_CONTRACT_H
#include <stdint.h>
#define BRIDGE_P1024_MAGIC UINT32_C(0x50313032)
#define BRIDGE_P1024_ABI 1
typedef struct BridgeP1024Lookahead {
    uint32_t magic, abi, frames, sample_rate;
    int32_t next_lfe[512];
} BridgeP1024Lookahead;
#endif
