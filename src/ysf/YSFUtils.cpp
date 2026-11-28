// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#include "ysf/YSFUtils.h"
#include <cstring>
#include <cstdint>

namespace PiDroid {

static const int dvsi_interleave[49] = {
    0,3,6,9,12,15,18,21,24,27,30,33,36,39,41,43,45,47,
    1,4,7,10,13,16,19,22,25,28,31,34,37,40,42,44,46,48,
    2,5,8,11,14,17,20,23,26,29,32,35,38
};

static const uint32_t IT264[] = {
    0,4,8,12,16,20,24,28,32,36,40,44,48,52,56,60,64,68,72,76,
    80,84,88,92,96,100,1,5,9,13,17,21,25,29,33,37,41,45,49,53,
    57,61,65,69,73,77,81,85,89,93,97,101,2,6,10,14,18,22,26,30,
    34,38,42,46,50,54,58,62,66,70,74,78,82,86,90,94,98,102,3,7,
    11,15,19,23,27,31,35,39,43,47,51,55,59,63,67,71,75,79,83,87,
    91,95,99,103
};

static const uint8_t WD[] = {
    0x93,0xD7,0x51,0x21,0x9C,0x2F,0x6C,0xD0,0xEF,0x0F,0xF8,0x3D,0xF1
};

static const uint8_t BM[] = {0x80,0x40,0x20,0x10,0x08,0x04,0x02,0x01};

#define RB(p,i)   (((p)[(i)>>3] & BM[(i)&7]) != 0)
#define WB(p,i,b) (p)[(i)>>3] = (b) ? ((p)[(i)>>3] | BM[(i)&7]) : ((p)[(i)>>3] & ~BM[(i)&7])

// ---------------------------------------------------------------------------
// deinterleave — used in DecodeVD2Vch (RX path)
// Forward direction: rd[dvsi_interleave[i]] = ad[i]
// ---------------------------------------------------------------------------
static void deinterleave(uint8_t* ambe)
{
    char ad[49], dd[7];
    memset(dd, 0, 7);

    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 8; j++)
            ad[j + 8*i] = (1 & (ambe[i] >> (7-j)));
    ad[48] = (1 & (ambe[6] >> 7));

    char rd[49];
    memset(rd, 0, 49);
    for (int i = 0; i < 49; ++i)
        rd[dvsi_interleave[i]] = ad[i];

    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 8; j++)
            dd[i] |= (rd[j + 8*i] << (7-j));
    dd[6] = rd[48] << 7;

    memcpy(ambe, dd, 7);
}

// ---------------------------------------------------------------------------
// DecodeVD2Vch — RX path
// Extract 7-byte AMBE from an 18-byte YSF DV2 slot.
// ---------------------------------------------------------------------------
void YSFUtils::DecodeVD2Vch(const uint8_t* sd, uint8_t* a7)
{
    uint8_t vch[13], vt[7];
    uint32_t da=0, db=0, dc=0;
    memset(vt, 0, 7);

    for (uint32_t i = 0; i < 104; i++) {
        uint32_t n = IT264[i];
        bool s = RB(sd, 40+n);
        WB(vch, i, s);
    }

    for (uint32_t i = 0; i < 13; i++)
        vch[i] ^= WD[i];

    for (uint32_t i = 0; i < 12; i++) { da <<= 1; if (RB(vch, 3*i+1))      da |= 1; }
    for (uint32_t i = 0; i < 12; i++) { db <<= 1; if (RB(vch, 3*(i+12)+1)) db |= 1; }
    for (uint32_t i = 0; i <  3; i++) { dc <<= 1; if (RB(vch, 3*(i+24)+1)) dc |= 1; }
    for (uint32_t i = 0; i < 22; i++) { dc <<= 1; if (RB(vch, i+81))        dc |= 1; }

    for (uint32_t i = 0; i < 12; i++) {
        bool s1 = (da << (i+20)) & 0x80000000U;
        bool s2 = (db << (i+20)) & 0x80000000U;
        WB(vt, i,    s1);
        WB(vt, i+12, s2);
    }
    for (uint32_t i = 0; i < 25; i++) {
        bool s = (dc << (i+7)) & 0x80000000U;
        WB(vt, i+24, s);
    }

    deinterleave(vt);
    memcpy(a7, vt, 7);
}

// ---------------------------------------------------------------------------
// EncodeVD2Vch -- TX path
// Pack a 7-byte AMBE frame into an 18-byte YSF DV2 slot. This is the exact
// inverse of DecodeVD2Vch, so encode -> decode round-trips every AMBE frame.
// ---------------------------------------------------------------------------
void YSFUtils::EncodeVD2Vch(const uint8_t* ambe7, uint8_t* slotData)
{
    memset(slotData, 0, 18);

    // Step 1: copy and apply INVERSE interleave to AMBE bits.
    // Inverse: output[i] = input[dvsi_interleave[i]]
    // (DecodeVD2Vch uses forward: output[dvsi_interleave[i]] = input[i])
    uint8_t vt[7];
    {
        char ad[49], dd[7];
        memset(dd, 0, 7);

        for (int i = 0; i < 6; ++i)
            for (int j = 0; j < 8; j++)
                ad[j + 8*i] = (1 & (ambe7[i] >> (7-j)));
        ad[48] = (1 & (ambe7[6] >> 7));

        // INVERSE interleave: dd[i] = ad[dvsi_interleave[i]]
        for (int i = 0; i < 49; ++i) {
            int src = dvsi_interleave[i];
            dd[i/8] |= (ad[src] << (7-(i%8)));
        }
        memcpy(vt, dd, 7);
    }

    // Step 2: reconstruct da (12 bits), db (12 bits), dc (25 bits) from vt.
    uint32_t da = 0, db = 0, dc = 0;

    for (uint32_t i = 0; i < 12; i++) {
        da <<= 1;
        if (RB(vt, i)) da |= 1;
    }
    for (uint32_t i = 0; i < 12; i++) {
        db <<= 1;
        if (RB(vt, i+12)) db |= 1;
    }
    for (uint32_t i = 0; i < 25; i++) {
        dc <<= 1;
        if (RB(vt, i+24)) dc |= 1;
    }

    // Step 3: write da, db, dc into vch at the positions DecodeVD2Vch reads.
    uint8_t vch[13];
    memset(vch, 0, 13);

    // da -> vch[1,4,7,...,34]  (same shifts as decode, symmetric)
    for (uint32_t i = 0; i < 12; i++) {
        bool b = (da << (i+20)) & 0x80000000U;
        WB(vch, 3*i+1, b);
    }

    // db -> vch[37,40,...,70]
    for (uint32_t i = 0; i < 12; i++) {
        bool b = (db << (i+20)) & 0x80000000U;
        WB(vch, 3*(i+12)+1, b);
    }

    // dc segment (3 bits): dc bits 24,23,22 -> vch[73,76,79]
    // Decode reads these as the 3 MSBs of dc.
    // shift=(i+7): i=0->bit24, i=1->bit23, i=2->bit22
    for (uint32_t i = 0; i < 3; i++) {
        bool b = (dc << (i+7)) & 0x80000000U;
        WB(vch, 3*(i+24)+1, b);
    }

    // dc linear (22 bits): dc bits 21..0 -> vch[81..102]
    // Decode reads these as dc bits 21 down to 0 (after the 3 MSBs).
    // shift=(i+10): i=0->bit21, i=21->bit0
    for (uint32_t i = 0; i < 22; i++) {
        bool b = (dc << (i+10)) & 0x80000000U;
        WB(vch, i+81, b);
    }

    // Step 4: XOR whiten (same as decode, cancels on round-trip)
    for (uint32_t i = 0; i < 13; i++)
        vch[i] ^= WD[i];

    // Step 5: scatter vch bits into slotData via inverse IT264.
    // IT264[i] = n means vch bit i maps to slot bit (40+n).
    // Inverse: build inv[] then write slot bit (40+n) from vch bit inv[n].
    uint8_t inv[104];
    for (uint32_t i = 0; i < 104; i++)
        inv[IT264[i]] = static_cast<uint8_t>(i);

    for (uint32_t n = 0; n < 104; n++) {
        bool s = RB(vch, inv[n]);
        WB(slotData, 40+n, s);
    }
}

} // namespace PiDroid
