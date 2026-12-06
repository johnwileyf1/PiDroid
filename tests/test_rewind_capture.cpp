// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// Purpose : Tests the capture file reader and writer
//           (include/core/RewindCapture.h): a round trip through the writer,
//           and hand-built files of each kind the reader accepts (Ethernet
//           with and without a VLAN tag, raw IP, Linux cooked v1 and v2,
//           either byte order, microsecond and nanosecond stamps), plus what
//           it must skip (TCP, fragments, cut-off frames) and refuse (pcapng,
//           other files).
// Usage   : test_rewind_capture          (exit 0 = pass)

#include "core/RewindCapture.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

using namespace PiDroid;
using RewindCapture::Datagram;
using Bytes = std::vector<uint8_t>;

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; \
    std::printf("  FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void le32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
static void be32(Bytes& b, uint32_t v) { for (int i = 3; i >= 0; --i) b.push_back(uint8_t(v >> (8 * i))); }
static void be16(Bytes& b, uint16_t v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); }

// An IPv4 packet carrying UDP (proto 17) or something else.
static Bytes ipPacket(uint32_t src, uint32_t dst, uint16_t sport, uint16_t dport, const Bytes& payload,
                      uint8_t proto = 17, uint16_t fragField = 0)
{
    Bytes p;
    const uint16_t total = uint16_t(20 + 8 + payload.size());
    p.push_back(0x45); p.push_back(0);
    be16(p, total); be16(p, 0x1234); be16(p, fragField);
    p.push_back(64); p.push_back(proto); be16(p, 0);
    be32(p, src); be32(p, dst);
    be16(p, sport); be16(p, dport); be16(p, uint16_t(8 + payload.size())); be16(p, 0);
    p.insert(p.end(), payload.begin(), payload.end());
    return p;
}

static Bytes ether(const Bytes& ip, bool vlan = false)
{
    Bytes f(12, 0x11);
    if (vlan) { be16(f, 0x8100); be16(f, 7); }
    be16(f, 0x0800);
    f.insert(f.end(), ip.begin(), ip.end());
    return f;
}

struct FileBuilder {
    Bytes b; bool le; bool nano;
    FileBuilder(uint32_t linkType, bool littleEndian = true, bool nanosec = false) : le(littleEndian), nano(nanosec)
    {
        const uint32_t magic = nanosec ? 0xA1B23C4Du : 0xA1B2C3D4u;
        put32(magic); b.push_back(le ? 2 : 0); b.push_back(le ? 0 : 2); b.push_back(le ? 4 : 0); b.push_back(le ? 0 : 4);
        put32(0); put32(0); put32(65535); put32(linkType);
    }
    void put32(uint32_t v) { if (le) le32(b, v); else be32(b, v); }
    void frame(uint32_t sec, uint32_t frac, const Bytes& f, int cutTo = -1)
    {
        const uint32_t incl = cutTo >= 0 ? uint32_t(cutTo) : uint32_t(f.size());
        put32(sec); put32(frac); put32(incl); put32(uint32_t(f.size()));
        b.insert(b.end(), f.begin(), f.begin() + incl);
    }
    bool save(const std::string& path) const
    {
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        std::fwrite(b.data(), 1, b.size(), f);
        std::fclose(f);
        return true;
    }
};

int main()
{
    char tmpl[] = "/tmp/pidroid_cap_XXXXXX";
    const char* dir = mkdtemp(tmpl);
    if (!dir) { std::printf("cannot make a temp folder\n"); return 1; }
    const std::string d = dir;
    const uint32_t srv = (74u << 24) | (91u << 16) | (114u << 8) | 19u;
    const uint32_t me  = (192u << 24) | (168u << 16) | (0u << 8) | 219u;
    std::string err;
    std::vector<Datagram> got;

    std::printf("1: writer, then reader\n");
    {
        const std::string path = d + "/a.pcap";
        RewindCapture::Writer w;
        CHECK(!w.isOpen());
        CHECK(w.open(path));
        std::vector<Bytes> sent;
        for (int i = 0; i < 50; ++i) {
            Bytes pl(size_t(18 + (i % 28)));
            for (size_t k = 0; k < pl.size(); ++k) pl[k] = uint8_t(i * 7 + k);
            sent.push_back(pl);
            w.write(1765000000.0 + i * 0.060001, srv, 54006, me, uint16_t(40000 + i), pl.data(), pl.size());
        }
        w.write(1765000010.5, srv, 54006, me, 40000, nullptr, 0);          // an empty datagram is allowed
        CHECK(w.count() == 51);
        w.close();
        CHECK(RewindCapture::readPcap(path, got, err));
        CHECK(got.size() == 51);
        bool same = got.size() == 51;
        for (size_t i = 0; same && i < 50; ++i) {
            same = got[i].data == sent[i] && got[i].srcIp == srv && got[i].dstIp == me &&
                   got[i].srcPort == 54006 && got[i].dstPort == 40000 + i &&
                   std::fabs(got[i].t - (1765000000.0 + double(i) * 0.060001)) < 2e-6;
        }
        CHECK(same);
        if (got.size() == 51) CHECK(got[50].data.empty() && std::fabs(got[50].t - 1765000010.5) < 2e-6);
        // the file starts as classic pcap, raw IP
        FILE* f = std::fopen(path.c_str(), "rb");
        uint8_t h[24] = {0};
        CHECK(f && std::fread(h, 1, 24, f) == 24);
        if (f) std::fclose(f);
        CHECK(h[0] == 0xD4 && h[1] == 0xC3 && h[2] == 0xB2 && h[3] == 0xA1 && h[20] == 101);
    }

    std::printf("2: Ethernet capture as tcpdump writes it: UDP kept, the rest skipped\n");
    {
        const Bytes pl1 = {'R', 'E', 'W', 'I', 'N', 'D', '0', '1', 0x20, 0x09, 1, 0, 5, 0, 0, 0, 2, 0, 0xAA, 0xBB};
        const Bytes pl2 = {1, 2, 3};
        FileBuilder fb(1);
        fb.frame(1765000000, 250000, ether(ipPacket(srv, me, 54006, 43000, pl1)));
        fb.frame(1765000000, 300000, ether(ipPacket(srv, me, 54006, 43000, pl2, 6)));            // TCP
        fb.frame(1765000000, 310000, ether(ipPacket(srv, me, 54006, 43000, pl2, 17, 0x2000)));   // a fragment
        fb.frame(1765000000, 320000, ether(ipPacket(srv, me, 54006, 43000, pl1)), 40);           // cut short
        fb.frame(1765000000, 330000, ether(ipPacket(me, srv, 43000, 54006, pl2), true));          // VLAN tag
        Bytes arp(12, 0x22); be16(arp, 0x0806); arp.resize(42, 0);
        fb.frame(1765000000, 340000, arp);
        const std::string path = d + "/eth.pcap";
        CHECK(fb.save(path));
        CHECK(RewindCapture::readPcap(path, got, err));
        CHECK(got.size() == 2);
        if (got.size() == 2) {
            CHECK(got[0].data == pl1 && got[0].srcPort == 54006 && got[0].dstPort == 43000 && got[0].srcIp == srv);
            CHECK(std::fabs(got[0].t - 1765000000.25) < 1e-6);
            CHECK(got[1].data == pl2 && got[1].srcPort == 43000 && got[1].dstIp == srv);
        }
    }

    std::printf("3: nanosecond stamps, big-endian file\n");
    {
        const Bytes pl = {9, 8, 7, 6};
        FileBuilder fb(1, false, true);
        fb.frame(1765000001, 500000000, ether(ipPacket(srv, me, 54006, 43000, pl)));
        const std::string path = d + "/ns.pcap";
        CHECK(fb.save(path));
        CHECK(RewindCapture::readPcap(path, got, err));
        CHECK(got.size() == 1);
        if (got.size() == 1) CHECK(got[0].data == pl && std::fabs(got[0].t - 1765000001.5) < 1e-6);
    }

    std::printf("4: raw IP and Linux cooked captures\n");
    {
        const Bytes pl = {5, 5, 5, 5, 5};
        FileBuilder raw(101);
        raw.frame(10, 0, ipPacket(srv, me, 54006, 43000, pl));
        CHECK(raw.save(d + "/raw.pcap"));
        CHECK(RewindCapture::readPcap(d + "/raw.pcap", got, err) && got.size() == 1 && got[0].data == pl);

        Bytes sll(14, 0); be16(sll, 0x0800);
        const Bytes ip = ipPacket(srv, me, 54006, 43000, pl);
        sll.insert(sll.end(), ip.begin(), ip.end());
        FileBuilder c1(113);
        c1.frame(10, 0, sll);
        CHECK(c1.save(d + "/sll.pcap"));
        CHECK(RewindCapture::readPcap(d + "/sll.pcap", got, err) && got.size() == 1 && got[0].data == pl);

        Bytes sll2; be16(sll2, 0x0800); sll2.resize(20, 0);
        sll2.insert(sll2.end(), ip.begin(), ip.end());
        FileBuilder c2(276);
        c2.frame(10, 0, sll2);
        CHECK(c2.save(d + "/sll2.pcap"));
        CHECK(RewindCapture::readPcap(d + "/sll2.pcap", got, err) && got.size() == 1 && got[0].data == pl);
    }

    std::printf("5: files that are refused, with a reason\n");
    {
        CHECK(!RewindCapture::readPcap(d + "/nothing.pcap", got, err) && err.find("cannot open") != std::string::npos);
        FILE* f = std::fopen((d + "/ng.pcapng").c_str(), "wb");
        const uint8_t ng[28] = {0x0A, 0x0D, 0x0D, 0x0A, 28, 0, 0, 0, 0x4D, 0x3C, 0x2B, 0x1A};
        std::fwrite(ng, 1, sizeof(ng), f); std::fclose(f);
        CHECK(!RewindCapture::readPcap(d + "/ng.pcapng", got, err) && err.find("pcapng") != std::string::npos);
        f = std::fopen((d + "/text.txt").c_str(), "wb");
        std::fputs("this is not a capture file at all, just some text", f); std::fclose(f);
        CHECK(!RewindCapture::readPcap(d + "/text.txt", got, err) && err.find("not a pcap") != std::string::npos);
        f = std::fopen((d + "/short.pcap").c_str(), "wb");
        std::fputs("abc", f); std::fclose(f);
        CHECK(!RewindCapture::readPcap(d + "/short.pcap", got, err));
        FileBuilder other(105);                                   // 802.11: not supported
        CHECK(other.save(d + "/wlan.pcap"));
        CHECK(!RewindCapture::readPcap(d + "/wlan.pcap", got, err) && err.find("link type") != std::string::npos);
        FileBuilder cut(1);                                       // a file that ends inside the last frame
        cut.frame(1, 0, ether(ipPacket(srv, me, 1, 2, {1, 2, 3})));
        cut.frame(2, 0, ether(ipPacket(srv, me, 1, 2, {4, 5, 6})));
        cut.b.resize(cut.b.size() - 5);
        CHECK(cut.save(d + "/cut.pcap"));
        CHECK(RewindCapture::readPcap(d + "/cut.pcap", got, err) && got.size() == 1);
    }

    std::printf("6: the writer refuses nothing it should accept and survives a bad path\n");
    {
        RewindCapture::Writer w;
        CHECK(!w.open(d + "/no/such/folder/x.pcap"));
        w.write(1.0, 1, 2, 3, 4, nullptr, 0);                     // no file: nothing happens
        CHECK(w.count() == 0);
    }

    const std::string cmd = "rm -rf '" + d + "'";
    if (std::system(cmd.c_str()) != 0) std::printf("  (temp folder %s not removed)\n", d.c_str());
    std::printf("test_rewind_capture: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
