// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// src/ysf/YSFFrameBuilder.cpp

#include "ysf/YSFFrameBuilder.h"
#include "ysf/YSFDefines.h"
#include "ysf/YSFUtils.h"
#include "utils/Logger.h"
#include "utils/LogMacros.h"

#include "ysf/YSFFICH.h"
#include "ysf/CRCenc.h"
#include "ysf/YSFConvolution.h"

#include <cstring>

namespace PiDroid {

// ---------------------------------------------------------------------------
// Interleave table for header/terminator DCH (9 columns x 20 rows = 180 entries)
// ---------------------------------------------------------------------------
static const uint32_t INTERLEAVE_TABLE_9_20[] = {
      0U, 40U,  80U, 120U, 160U, 200U, 240U, 280U, 320U,
      2U, 42U,  82U, 122U, 162U, 202U, 242U, 282U, 322U,
      4U, 44U,  84U, 124U, 164U, 204U, 244U, 284U, 324U,
      6U, 46U,  86U, 126U, 166U, 206U, 246U, 286U, 326U,
      8U, 48U,  88U, 128U, 168U, 208U, 248U, 288U, 328U,
     10U, 50U,  90U, 130U, 170U, 210U, 250U, 290U, 330U,
     12U, 52U,  92U, 132U, 172U, 212U, 252U, 292U, 332U,
     14U, 54U,  94U, 134U, 174U, 214U, 254U, 294U, 334U,
     16U, 56U,  96U, 136U, 176U, 216U, 256U, 296U, 336U,
     18U, 58U,  98U, 138U, 178U, 218U, 258U, 298U, 338U,
     20U, 60U, 100U, 140U, 180U, 220U, 260U, 300U, 340U,
     22U, 62U, 102U, 142U, 182U, 222U, 262U, 302U, 342U,
     24U, 64U, 104U, 144U, 184U, 224U, 264U, 304U, 344U,
     26U, 66U, 106U, 146U, 186U, 226U, 266U, 306U, 346U,
     28U, 68U, 108U, 148U, 188U, 228U, 268U, 308U, 348U,
     30U, 70U, 110U, 150U, 190U, 230U, 270U, 310U, 350U,
     32U, 72U, 112U, 152U, 192U, 232U, 272U, 312U, 352U,
     34U, 74U, 114U, 154U, 194U, 234U, 274U, 314U, 354U,
     36U, 76U, 116U, 156U, 196U, 236U, 276U, 316U, 356U,
     38U, 78U, 118U, 158U, 198U, 238U, 278U, 318U, 358U
};

// ---------------------------------------------------------------------------
// Interleave table for voice DCH (5 columns x 20 rows = 100 entries)
// ---------------------------------------------------------------------------
static const uint32_t INTERLEAVE_TABLE_5_20[] = {
     0U, 40U,  80U, 120U, 160U,
     2U, 42U,  82U, 122U, 162U,
     4U, 44U,  84U, 124U, 164U,
     6U, 46U,  86U, 126U, 166U,
     8U, 48U,  88U, 128U, 168U,
    10U, 50U,  90U, 130U, 170U,
    12U, 52U,  92U, 132U, 172U,
    14U, 54U,  94U, 134U, 174U,
    16U, 56U,  96U, 136U, 176U,
    18U, 58U,  98U, 138U, 178U,
    20U, 60U, 100U, 140U, 180U,
    22U, 62U, 102U, 142U, 182U,
    24U, 64U, 104U, 144U, 184U,
    26U, 66U, 106U, 146U, 186U,
    28U, 68U, 108U, 148U, 188U,
    30U, 70U, 110U, 150U, 190U,
    32U, 72U, 112U, 152U, 192U,
    34U, 74U, 114U, 154U, 194U,
    36U, 76U, 116U, 156U, 196U,
    38U, 78U, 118U, 158U, 198U
};

// Whitening sequence XORed into the DCH data before FEC encoding.
static const uint8_t WHITENING_DATA[] = {
    0x93U, 0xD7U, 0x51U, 0x21U, 0x9CU, 0x2FU, 0x6CU, 0xD0U,
    0xEFU, 0x0FU, 0xF8U, 0x3DU, 0xF1U, 0x73U, 0x20U, 0x94U,
    0xEDU, 0x1EU, 0x7CU, 0xD8U
};

static const uint8_t BIT_MASK_TABLE[] = {
    0x80U, 0x40U, 0x20U, 0x10U, 0x08U, 0x04U, 0x02U, 0x01U
};

#define READ_BIT(p,i)    (((p)[(i)>>3U] & BIT_MASK_TABLE[(i)&7U]) != 0U)
#define WRITE_BIT(p,i,b) (p)[(i)>>3U] = (b) ? ((p)[(i)>>3U] | BIT_MASK_TABLE[(i)&7U]) : ((p)[(i)>>3U] & ~BIT_MASK_TABLE[(i)&7U])

// ---------------------------------------------------------------------------
// writeDataFRModeData -- header/terminator DCH.
// Each 18-byte DV slot carries two 9-byte halves; blockOffset 0 writes the
// first half of every slot, 9 writes the second half.
// ---------------------------------------------------------------------------
static void writeDataFRModeData(const uint8_t* dt, uint8_t* data,
                                uint32_t blockOffset)
{
    data += YSF_SYNC_LENGTH_BYTES + YSF_FICH_LENGTH_BYTES;

    uint8_t output[25U];
    ::memset(output, 0, 25U);
    for (uint32_t i = 0U; i < 20U; i++)
        output[i] = dt[i] ^ WHITENING_DATA[i];

    CCRC::addCCITT162(output, 22U);
    output[22U] = 0x00U;

    uint8_t convolved[45U];
    ::memset(convolved, 0, 45U);

    CYSFConvolution conv;
    conv.encode(output, convolved, 180U);

    uint8_t bytes[45U];
    ::memset(bytes, 0, 45U);
    uint32_t j = 0U;
    for (uint32_t i = 0U; i < 180U; i++) {
        uint32_t n = INTERLEAVE_TABLE_9_20[i];

        bool s0 = READ_BIT(convolved, j) != 0U;
        j++;
        bool s1 = READ_BIT(convolved, j) != 0U;
        j++;

        WRITE_BIT(bytes, n, s0);
        n++;
        WRITE_BIT(bytes, n, s1);
    }

    uint8_t* p1 = data + blockOffset;
    uint8_t* p2 = bytes;
    for (uint32_t i = 0U; i < 5U; i++) {
        ::memcpy(p1, p2, 9U);
        p1 += 18U;
        p2 += 9U;
    }
}

// ---------------------------------------------------------------------------
// writeVDMode2Data — voice frame DCH
// ---------------------------------------------------------------------------
static void writeVDMode2Data(uint8_t* data, const uint8_t* dt)
{
    data += YSF_SYNC_LENGTH_BYTES + YSF_FICH_LENGTH_BYTES;

    uint8_t dt_tmp[13U];
    ::memset(dt_tmp, 0, 13U);
    ::memcpy(dt_tmp, dt, 10U);

    for (uint32_t i = 0U; i < 10U; i++)
        dt_tmp[i] ^= WHITENING_DATA[i];

    CCRC::addCCITT162(dt_tmp, 12U);
    dt_tmp[12U] = 0x00U;

    uint8_t convolved[25U];
    ::memset(convolved, 0, 25U);
    CYSFConvolution conv;
    conv.start();
    conv.encode(dt_tmp, convolved, 100U);

    uint8_t bytes[25U];
    ::memset(bytes, 0U, 25U);
    uint32_t j = 0U;
    for (uint32_t i = 0U; i < 100U; i++) {
        uint32_t n = INTERLEAVE_TABLE_5_20[i];

        bool s0 = READ_BIT(convolved, j) != 0U;
        j++;
        bool s1 = READ_BIT(convolved, j) != 0U;
        j++;

        WRITE_BIT(bytes, n, s0);
        n++;
        WRITE_BIT(bytes, n, s1);
    }

    uint8_t* p1 = data;
    uint8_t* p2 = bytes;
    for (uint32_t i = 0U; i < 5U; i++) {
        ::memcpy(p1, p2, 5U);
        p1 += 18U;
        p2 += 5U;
    }
}

// ---------------------------------------------------------------------------
// packDV2Slot — TX path
// Pack 7-byte AMBE into an 18-byte DV slot via EncodeVD2Vch.
// AMBE occupies bits 40..143 (bytes 5..17). DCH at bytes 0..4 is untouched.
// ---------------------------------------------------------------------------
void YSFFrameBuilder::packDV2Slot(const uint8_t* ambe7, uint8_t* slot18)
{
    ::memset(slot18, 0, 18);
    YSFUtils::EncodeVD2Vch(ambe7, slot18);
}

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------
YSFFrameBuilder::YSFFrameBuilder(const std::string& callsign,
                                 const std::string& target)
{
    m_callsign = callsign;
    m_callsign.resize(10, ' ');

    m_target = target;
    m_target.resize(10, ' ');

    LOG_INFO("YSFFrameBuilder", "constructed callsign=" + callsign +
             " target=" + target);
}

// ---------------------------------------------------------------------------
// startStream
// ---------------------------------------------------------------------------
void YSFFrameBuilder::startStream()
{
    m_txCnt = 0;
}

// ---------------------------------------------------------------------------
// buildEnvelope — writes bytes 0..34 of the 155-byte YSFD frame
// ---------------------------------------------------------------------------
void YSFFrameBuilder::buildEnvelope(std::vector<uint8_t>& frame, bool terminator)
{
    frame[0] = 'Y'; frame[1] = 'S'; frame[2] = 'F'; frame[3] = 'D';

    ::memcpy(frame.data() + 4,  m_callsign.c_str(), 10);
    ::memcpy(frame.data() + 14, m_callsign.c_str(), 10);
    ::memcpy(frame.data() + 24, m_target.c_str(),   10);

    if (terminator)
        frame[34] = static_cast<uint8_t>(((m_txCnt & 0x7f) << 1) | 1);
    else
        frame[34] = static_cast<uint8_t>((m_txCnt & 0x7f) << 1);

    ++m_txCnt;
}

// ---------------------------------------------------------------------------
// buildYSFBody — writes bytes 35..154 (the 120-byte YSF frame body)
//
// ambe5: array of 5 x 7-byte AMBE frames. One per DV slot.
//        Pass nullptr for header and terminator frames.
// ---------------------------------------------------------------------------
void YSFFrameBuilder::buildYSFBody(std::vector<uint8_t>& frame,
                                   uint8_t               fi,
                                   uint8_t               frameNumber,
                                   const uint8_t         ambe5[5][7])
{
    uint8_t* p = frame.data() + 35;

    // Sync bytes (35..39)
    ::memcpy(p, YSF_SYNC_BYTES, YSF_SYNC_LENGTH_BYTES);

    // FICH
    {
        CYSFFICH fich;
        fich.setFI(fi);
        fich.setCS(2U);
        fich.setCM(0U);
        fich.setBN(0U);
        fich.setBT(0U);
        fich.setFN(fi == YSF_FI_COMMUNICATIONS ?
                   (frameNumber % 7U) : 0U);
        fich.setFT(6U);
        fich.setDev(false);
        fich.setMR(0U);
        fich.setVoIP(false);
        fich.setDT(YSF_DT_VD_MODE2);
        fich.setSQL(false);
        fich.setSQ(0U);
        fich.encode(frame.data() + 35);
    }

    // Zero DV slot region (bytes 65..154)
    ::memset(frame.data() + 65, 0, 90U);

    uint8_t cs[10];
    ::memcpy(cs, m_callsign.c_str(), 10);

    if (fi == YSF_FI_HEADER || fi == YSF_FI_TERMINATOR) {
        uint8_t csd1[20U], csd2[20U];
        ::memset(csd1, '*', 10U);
        ::memcpy(csd1 + 10U, cs, 10U);
        ::memcpy(csd2,       cs, 10U);
        ::memcpy(csd2 + 10U, cs, 10U);

        writeDataFRModeData(csd1, frame.data() + 35, 0U);
        writeDataFRModeData(csd2, frame.data() + 35, 9U);

    } else {
        // Voice frame: write DCH for this fn
        uint8_t fn = frameNumber % 7U;

        const uint8_t ft70d1[10] = {
            0x01, 0x22, 0x61, 0x5f, 0x2b, 0x03, 0x11, 0x00, 0x00, 0x00
        };
        const uint8_t spaces[10] = {
            0x20, 0x20, 0x20, 0x20, 0x20,
            0x20, 0x20, 0x20, 0x20, 0x20
        };
        const uint8_t dest[10] = {
            '*', '*', '*', '*', '*',
            '*', '*', '*', '*', '*'
        };

        switch (fn) {
        case 0: writeVDMode2Data(frame.data() + 35, dest);   break;
        case 1: writeVDMode2Data(frame.data() + 35, cs);     break;
        case 2: writeVDMode2Data(frame.data() + 35, cs);     break;
        case 3: writeVDMode2Data(frame.data() + 35, cs);     break;
        case 4: writeVDMode2Data(frame.data() + 35, spaces); break;
        case 5: writeVDMode2Data(frame.data() + 35, spaces); break;
        case 6: writeVDMode2Data(frame.data() + 35, ft70d1); break;
        default: writeVDMode2Data(frame.data() + 35, spaces); break;
        }

        // Pack each of the 5 AMBE frames into its own DV slot.
        // ambe5[i] -> slot i, bytes 5..17 (VCH). Bytes 0..4 (DCH) already set.
        if (ambe5) {
            uint8_t* dvSlots = frame.data() + 65;
            for (int i = 0; i < 5; ++i) {
                uint8_t slot[18];
                packDV2Slot(ambe5[i], slot);
                uint8_t* s = dvSlots + (i * 18);
                ::memcpy(s + 5, slot + 5, 13);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// buildHeader
// ---------------------------------------------------------------------------
std::vector<uint8_t> YSFFrameBuilder::buildHeader()
{
    std::vector<uint8_t> frame(155, 0x00);

    buildEnvelope(frame, false);
    buildYSFBody(frame, YSF_FI_HEADER, 0, nullptr);

    LOG_DEBUG("YSFFrameBuilder", "buildHeader txCnt=" +
              std::to_string(m_txCnt - 1));
    return frame;
}

// ---------------------------------------------------------------------------
// buildVoiceFrame
//
// Accepts 5 consecutive 7-byte AMBE frames and packs them into 5 DV slots.
// One call = one YSFD packet = 100ms of audio.
// ---------------------------------------------------------------------------
std::vector<uint8_t> YSFFrameBuilder::buildVoiceFrame(const uint8_t ambe5[5][7],
                                                       uint16_t      frameNumber)
{
    std::vector<uint8_t> frame(155, 0x00);

    buildEnvelope(frame, false);
    buildYSFBody(frame, YSF_FI_COMMUNICATIONS,
                 static_cast<uint8_t>(frameNumber), ambe5);

    LOG_DEBUG("YSFFrameBuilder", "buildVoiceFrame fn=" + std::to_string(frameNumber % 7U));
    return frame;
}

// ---------------------------------------------------------------------------
// buildTerminator
// ---------------------------------------------------------------------------
std::vector<uint8_t> YSFFrameBuilder::buildTerminator()
{
    std::vector<uint8_t> frame(155, 0x00);

    buildEnvelope(frame, true);
    buildYSFBody(frame, YSF_FI_TERMINATOR, 0, nullptr);
    return frame;
}

} // namespace PiDroid
