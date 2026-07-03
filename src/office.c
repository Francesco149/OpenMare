/*
 * office.c — the office (Kontor) directory chain lookup.
 *
 * Read-path port of FUN_005308a0 (alloc_flag == 0). See office.h for the model
 * and docs/findings/economy-records.md for the byte-level RE (quirk #89).
 */
#include "office.h"

uint16_t office_find(const office_link_t *offices, uint16_t sentinel,
                     const uint16_t *town_office_head,
                     uint16_t town_count, uint16_t merchant_count,
                     uint16_t town, uint16_t merchant)
{
    /* 0x5308c2..0x5308df: bounds gates — town < town_count, merchant <
     * merchant_count (both compared as u16 in retail). */
    if (town >= town_count || merchant >= merchant_count)
        return OFFICE_NONE;

    /* 0x5308fb: the town's chain head (town+0x784). idx < sentinel = a live
     * office index; idx >= sentinel = end of chain (0x530906 jae). */
    uint16_t idx = town_office_head[town];

    /* 0x53090b loop: owner match → return; else follow office+0x2ca to the
     * next office in this town. The hop guard (defensive, see office.h) caps
     * the walk at `sentinel` iterations — an acyclic chain terminates well
     * within it. */
    for (uint16_t hops = 0; hops < sentinel && idx < sentinel; hops++) {
        if (offices[idx].owner == merchant)   /* 0x53091e cmp owner,merchant */
            return idx;                        /* 0x530929 je (found) */
        idx = offices[idx].next;               /* 0x53092b next in chain */
    }

    return OFFICE_NONE;                         /* 0x530937 not found (no alloc) */
}
