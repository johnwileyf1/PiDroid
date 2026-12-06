// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/RewindCapture.h
//
// Reads and writes UDP datagrams in the ordinary packet-capture file format
// (classic "pcap", the format tcpdump -w writes). Free of Qt; tested on its
// own (tests/test_rewind_capture.cpp).
//
// Why: so a received DMR session can be played through PiDroid again, packet
// for packet with the original timing. The same talkers, words and lost
// packets can then be heard with different settings, which is the only fair
// way to compare them. Two sources of such files:
//   - probes/net_capture.sh (tcpdump on the Wi-Fi interface), and
//   - PiDroid itself with PIDROID_RX_RECORD=1 (DmrNetwork writes what the
//     server sent, see Writer below).
// PIDROID_RX_REPLAY=<file> plays either kind (DmrNetwork).
//
// Reader: classic pcap, either byte order, microsecond or nanosecond time
// stamps; link types Ethernet (1), raw IP (101), Linux cooked (113) and
// Linux cooked v2 (276); IPv4 UDP only, unfragmented. Anything else in the
// file is skipped. The newer "pcapng" format is not read (the error text
// says so).
//
// Writer: raw-IP link type (101) with a made-up but well-formed IPv4 and UDP
// header in front of each datagram, so Wireshark and tcpdump open the file.
//
// These files hold other operators' voice frames. They belong in the logs
// folder and never in the repository.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace PiDroid {
namespace RewindCapture {

struct Datagram {
    double   t = 0.0;            // seconds (wall clock in the file)
    uint32_t srcIp = 0;          // host byte order
    uint32_t dstIp = 0;
    uint16_t srcPort = 0;
    uint16_t dstPort = 0;
    std::vector<uint8_t> data;   // the UDP payload
};

namespace detail {
inline uint16_t rd16(const uint8_t* p, bool le)
{
    return le ? uint16_t(p[0] | (p[1] << 8)) : uint16_t((p[0] << 8) | p[1]);
}
inline uint32_t rd32(const uint8_t* p, bool le)
{
    return le ? (uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24))
              : ((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]));
}
inline uint16_t be16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
inline uint32_t be32(const uint8_t* p)
{
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// One captured frame of the given link type -> a UDP datagram. False if the
// frame is not unfragmented IPv4 UDP or is cut short.
inline bool parseFrame(uint32_t linkType, const uint8_t* b, std::size_t n, Datagram& d)
{
    std::size_t ip = 0;
    if (linkType == 1) {                       // Ethernet, with an optional VLAN tag
        if (n < 14) return false;
        uint16_t et = be16(b + 12);
        ip = 14;
        if (et == 0x8100) { if (n < 18) return false; et = be16(b + 16); ip = 18; }
        if (et != 0x0800) return false;
    } else if (linkType == 101) {              // raw IP
        ip = 0;
    } else if (linkType == 113) {              // Linux cooked capture
        if (n < 16 || be16(b + 14) != 0x0800) return false;
        ip = 16;
    } else if (linkType == 276) {              // Linux cooked capture v2
        if (n < 20 || be16(b) != 0x0800) return false;
        ip = 20;
    } else {
        return false;
    }
    if (n < ip + 20) return false;
    const uint8_t* h = b + ip;
    if ((h[0] >> 4) != 4) return false;
    const std::size_t ihl = std::size_t(h[0] & 0x0F) * 4;
    if (ihl < 20 || n < ip + ihl + 8) return false;
    if (h[9] != 17) return false;                              // UDP
    if ((be16(h + 6) & 0x3FFF) != 0) return false;             // a fragment
    const uint8_t* u = h + ihl;
    const std::size_t ulen = be16(u + 4);
    if (ulen < 8) return false;
    const std::size_t have = n - ip - ihl;
    if (have < ulen) return false;                             // cut short by the capture length
    d.srcIp = be32(h + 12);
    d.dstIp = be32(h + 16);
    d.srcPort = be16(u);
    d.dstPort = be16(u + 2);
    d.data.assign(u + 8, u + ulen);
    return true;
}
} // namespace detail

// Every unfragmented IPv4 UDP datagram in the file, in file order. Returns
// false with a reason in `err` if the file cannot be read as classic pcap.
inline bool readPcap(const std::string& path, std::vector<Datagram>& out, std::string& err)
{
    out.clear();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { err = "cannot open " + path; return false; }
    uint8_t gh[24];
    if (std::fread(gh, 1, 24, f) != 24) { std::fclose(f); err = "file too short"; return false; }
    const uint32_t magicLe = detail::rd32(gh, true);
    bool le = true, nano = false;
    if (magicLe == 0xA1B2C3D4u)      { le = true;  nano = false; }
    else if (magicLe == 0xA1B23C4Du) { le = true;  nano = true;  }
    else if (magicLe == 0xD4C3B2A1u) { le = false; nano = false; }
    else if (magicLe == 0x4D3CB2A1u) { le = false; nano = true;  }
    else {
        std::fclose(f);
        err = (magicLe == 0x0A0D0D0Au)
                  ? "this is a pcapng file; save it as classic pcap (tcpdump -w writes that)"
                  : "not a pcap file";
        return false;
    }
    const uint32_t linkType = detail::rd32(gh + 20, le) & 0x0FFFFFFFu;
    if (linkType != 1 && linkType != 101 && linkType != 113 && linkType != 276) {
        std::fclose(f);
        err = "link type " + std::to_string(linkType) + " is not supported";
        return false;
    }
    std::vector<uint8_t> buf;
    for (;;) {
        uint8_t rh[16];
        if (std::fread(rh, 1, 16, f) != 16) break;
        const uint32_t sec  = detail::rd32(rh, le);
        const uint32_t frac = detail::rd32(rh + 4, le);
        const uint32_t incl = detail::rd32(rh + 8, le);
        if (incl > 262144u) { std::fclose(f); err = "damaged record (length)"; return false; }
        buf.resize(incl);
        if (incl && std::fread(buf.data(), 1, incl, f) != incl) break;     // a cut-off last record
        Datagram d;
        if (detail::parseFrame(linkType, buf.data(), buf.size(), d)) {
            d.t = double(sec) + double(frac) / (nano ? 1e9 : 1e6);
            out.push_back(std::move(d));
        }
    }
    std::fclose(f);
    return true;
}

// Appends datagrams to a new capture file. Not thread-safe: one writer, one
// thread. Each datagram is flushed, so a crash loses nothing already written.
class Writer {
public:
    Writer() = default;
    ~Writer() { close(); }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    bool open(const std::string& path)
    {
        close();
        f_ = std::fopen(path.c_str(), "wb");
        if (!f_) return false;
        uint8_t gh[24] = {0};
        put32(gh, 0xA1B2C3D4u);          // microsecond time stamps, little-endian
        gh[4] = 2; gh[6] = 4;            // version 2.4
        put32(gh + 16, 65535u);          // capture length
        put32(gh + 20, 101u);            // raw IP
        std::fwrite(gh, 1, 24, f_);
        std::fflush(f_);
        count_ = 0;
        return true;
    }

    bool isOpen() const { return f_ != nullptr; }
    unsigned long count() const { return count_; }

    // tSeconds: wall-clock time. Addresses in host byte order.
    void write(double tSeconds, uint32_t srcIp, uint16_t srcPort,
               uint32_t dstIp, uint16_t dstPort, const uint8_t* data, std::size_t len)
    {
        if (!f_ || len > 65507u) return;
        const std::size_t total = 20 + 8 + len;
        uint8_t rh[16];
        const double whole = double(uint64_t(tSeconds));
        put32(rh, uint32_t(uint64_t(tSeconds)));
        put32(rh + 4, uint32_t((tSeconds - whole) * 1e6));
        put32(rh + 8, uint32_t(total));
        put32(rh + 12, uint32_t(total));
        uint8_t h[28] = {0};
        h[0] = 0x45;
        h[2] = uint8_t(total >> 8); h[3] = uint8_t(total);
        h[8] = 64;                       // TTL
        h[9] = 17;                       // UDP
        putBe32(h + 12, srcIp);
        putBe32(h + 16, dstIp);
        uint32_t sum = 0;
        for (int i = 0; i < 20; i += 2) sum += uint32_t((h[i] << 8) | h[i + 1]);
        while (sum >> 16) sum = (sum & 0xFFFFu) + (sum >> 16);
        const uint16_t ck = uint16_t(~sum);
        h[10] = uint8_t(ck >> 8); h[11] = uint8_t(ck);
        h[20] = uint8_t(srcPort >> 8); h[21] = uint8_t(srcPort);
        h[22] = uint8_t(dstPort >> 8); h[23] = uint8_t(dstPort);
        const std::size_t ulen = 8 + len;
        h[24] = uint8_t(ulen >> 8); h[25] = uint8_t(ulen);     // UDP checksum left at 0 (not used)
        std::fwrite(rh, 1, 16, f_);
        std::fwrite(h, 1, 28, f_);
        if (len) std::fwrite(data, 1, len, f_);
        std::fflush(f_);
        ++count_;
    }

    void close()
    {
        if (f_) { std::fclose(f_); f_ = nullptr; }
    }

private:
    static void put32(uint8_t* p, uint32_t v)
    {
        p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24);
    }
    static void putBe32(uint8_t* p, uint32_t v)
    {
        p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v);
    }

    std::FILE*    f_ = nullptr;
    unsigned long count_ = 0;
};

} // namespace RewindCapture
} // namespace PiDroid
