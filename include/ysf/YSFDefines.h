// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

#pragma once

//
//  YSFDefines.h
//  PiDroid
//
//  PascalCase modernization of the G4KLX YSFClients ysfdefines.h
//
//  YSF_SYNC_BYTES = D4 71 C9 63 4D -- XLX-ecosystem sync (RX check and TX frames),
//  confirmed against the reference implementation and live capture.
//  Note: spec sync (59 D7 5D 7F 77) is NOT used by any real-world XLX implementation.
//

#include <cstdint>

static const uint8_t YSF_SYNC_BYTES[]    = { 0xD4U, 0x71U, 0xC9U, 0x63U, 0x4DU };
static const unsigned int YSF_SYNC_LENGTH_BYTES   = 5U;

static const unsigned int  YSF_FICH_LENGTH_BYTES  = 25U;

// FICH FI field
static const uint8_t YSF_FI_HEADER         = 0x00U;
static const uint8_t YSF_FI_COMMUNICATIONS = 0x01U;
static const uint8_t YSF_FI_TERMINATOR     = 0x02U;

// FICH DT field
static const uint8_t YSF_DT_VD_MODE2       = 0x02U;

// Call mode
static const uint8_t YSF_CM_INDIVIDUAL     = 0x03U;

// Other FICH field values defined by the YSF protocol (PiDroid does not use them):
//   FI  0x03 test
//   DT  0x00 VD mode 1, 0x01 data FR, 0x03 voice FR
//   CM  0x00 group
//   MR  0x01 not busy, 0x02 busy
