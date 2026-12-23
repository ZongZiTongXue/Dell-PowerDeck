#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define AP_ADDRESS "192.168.4.1"
#define AP_PORTAL "http://" AP_ADDRESS "/"
void portal_start(void);
// A single IN question with an uncompressed name. Never forward requests to the router.
static inline size_t portal_reply(uint8_t *p, size_t n, size_t cap)
{
    if (n < 17 || (p[2] & 0xf8) || p[4] || p[5] != 1 || p[6] || p[7] || p[8] || p[9]) return 0;
    size_t off = 12;
    while (off < n && p[off]) {
        if (p[off] > 63) return 0;
        off += 1 + p[off];
    }
    if (off > 266 || off + 5 > n || p[off + 3] || p[off + 4] != 1) return 0;
    bool a = !p[off + 1] && (p[off + 2] == 1 || p[off + 2] == 255);
    off += 5;
    static const uint8_t reply[] = {0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 192, 168, 4, 1};
    if (off + sizeof reply > cap) return 0;
    p[2] = 0x84 | (p[2] & 1);
    p[3] = 0;
    p[7] = a;
    p[10] = p[11] = 0;
    if (a)
        for (size_t i = 0; i < sizeof reply; ++i)
            p[off++] = reply[i];
    return off;
}
