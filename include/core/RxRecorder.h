// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
// Part of PiDroid: https://github.com/johnwileyf1/PiDroid. See COPYING; NO WARRANTY.

// include/core/RxRecorder.h
//
// Records received audio for analysis (PIDROID_RX_RECORD=1). Free of Qt;
// tested on its own (tests/test_rx_recorder.cpp). Used by the decode thread
// of RxSession only.
//
// Three files, named <base>_played.wav, <base>_chip.wav and <base>_marks.txt:
//   _played.wav  every 20 ms chunk queued for the speaker, in order: real
//                speech after the gain and the leveler, and whatever filled a
//                lost packet. This is what is heard (before the Mute button;
//                silence the playback adds after an underrun is not in it).
//   _chip.wav    every reply of the vocoder chip, exactly as it came, before
//                any gain. This includes the replies to any repeated frames
//                sent to the chip, which are not played.
//   _marks.txt   one line per event: position in _played.wav (samples),
//                position in _chip.wav (samples), then a word and details:
//                  fill p 160     a pitch-continuation chunk (lost packet)
//                  fill s 160     a silence chunk (lost packet)
//                  stream ...     a call started or ended (text from RxSession)
//                  underrun       the playback ran dry here (approximate)
// Both WAV files are 8 kHz, 16-bit, mono. Their headers are brought up to
// date about once a second, so a file is usable even if the program is killed.
//
// These files hold other operators' voices. They belong in the logs folder
// and never in the repository.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace PiDroid {

// A growing 16-bit mono WAV file.
class WavFile {
public:
    WavFile() = default;
    ~WavFile() { close(); }
    WavFile(const WavFile&) = delete;
    WavFile& operator=(const WavFile&) = delete;

    bool open(const std::string& path, uint32_t rate = 8000)
    {
        close();
        f_ = std::fopen(path.c_str(), "wb");
        if (!f_) return false;
        rate_ = rate;
        samples_ = 0;
        sinceHeader_ = 0;
        uint8_t h[44] = {0};
        writeHeader(h);
        std::fwrite(h, 1, 44, f_);
        std::fflush(f_);
        return true;
    }

    bool isOpen() const { return f_ != nullptr; }
    unsigned long samples() const { return samples_; }

    void write(const int16_t* pcm, std::size_t n)
    {
        if (!f_ || !pcm || n == 0) return;
        for (std::size_t i = 0; i < n; ++i) {
            const uint16_t v = uint16_t(pcm[i]);
            const uint8_t b[2] = { uint8_t(v & 0xFF), uint8_t(v >> 8) };
            std::fwrite(b, 1, 2, f_);
        }
        samples_ += static_cast<unsigned long>(n);
        sinceHeader_ += static_cast<unsigned long>(n);
        if (sinceHeader_ >= rate_) refreshHeader();
    }

    void close()
    {
        if (!f_) return;
        refreshHeader();
        std::fclose(f_);
        f_ = nullptr;
    }

private:
    static void put32(uint8_t* p, uint32_t v)
    {
        p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24);
    }
    static void put16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }

    void writeHeader(uint8_t* h) const
    {
        const uint32_t bytes = uint32_t(samples_) * 2u;
        h[0] = 'R'; h[1] = 'I'; h[2] = 'F'; h[3] = 'F';
        put32(h + 4, 36u + bytes);
        h[8] = 'W'; h[9] = 'A'; h[10] = 'V'; h[11] = 'E';
        h[12] = 'f'; h[13] = 'm'; h[14] = 't'; h[15] = ' ';
        put32(h + 16, 16u);
        put16(h + 20, 1);                // PCM
        put16(h + 22, 1);                // mono
        put32(h + 24, rate_);
        put32(h + 28, rate_ * 2u);       // bytes per second
        put16(h + 32, 2);                // bytes per sample frame
        put16(h + 34, 16);               // bits per sample
        h[36] = 'd'; h[37] = 'a'; h[38] = 't'; h[39] = 'a';
        put32(h + 40, bytes);
    }

    void refreshHeader()
    {
        if (!f_) return;
        uint8_t h[44] = {0};
        writeHeader(h);
        std::fflush(f_);
        if (std::fseek(f_, 0, SEEK_SET) == 0) {
            std::fwrite(h, 1, 44, f_);
            std::fflush(f_);
        }
        std::fseek(f_, 0, SEEK_END);
        sinceHeader_ = 0;
    }

    std::FILE*    f_ = nullptr;
    uint32_t      rate_ = 8000;
    unsigned long samples_ = 0;
    unsigned long sinceHeader_ = 0;
};

class RxRecorder {
public:
    RxRecorder() = default;
    ~RxRecorder() { close(); }
    RxRecorder(const RxRecorder&) = delete;
    RxRecorder& operator=(const RxRecorder&) = delete;

    // `base` is a path without extension, for example
    // <logs>/rxrec/rx_20261206_101500
    bool open(const std::string& base)
    {
        close();
        if (!played_.open(base + "_played.wav") || !chip_.open(base + "_chip.wav")) {
            played_.close();
            chip_.close();
            return false;
        }
        marks_ = std::fopen((base + "_marks.txt").c_str(), "w");
        if (marks_) {
            std::fputs("# played_sample\tchip_sample\tevent\n", marks_);
            std::fflush(marks_);
        }
        return true;
    }

    bool isOpen() const { return played_.isOpen(); }

    // One reply from the vocoder chip, as received.
    void chip(const int16_t* pcm, std::size_t n) { chip_.write(pcm, n); }

    // One chunk queued for the speaker. what: 'r' real speech, 'p' pitch
    // fill, 's' silence fill. Fills get a line in the marks file.
    void played(const int16_t* pcm, std::size_t n, char what)
    {
        if (what != 'r') {
            char b[48];
            std::snprintf(b, sizeof(b), "fill %c %u", what, unsigned(n));
            mark(b);
        }
        played_.write(pcm, n);
    }

    // A note at the current position.
    void mark(const std::string& text)
    {
        if (!marks_) return;
        std::fprintf(marks_, "%lu\t%lu\t%s\n", played_.samples(), chip_.samples(), text.c_str());
        if (++sinceFlush_ >= 16) { std::fflush(marks_); sinceFlush_ = 0; }
    }

    unsigned long playedSamples() const { return played_.samples(); }
    unsigned long chipSamples() const   { return chip_.samples(); }

    void close()
    {
        played_.close();
        chip_.close();
        if (marks_) { std::fclose(marks_); marks_ = nullptr; }
    }

private:
    WavFile    played_;
    WavFile    chip_;
    std::FILE* marks_ = nullptr;
    unsigned   sinceFlush_ = 0;
};

} // namespace PiDroid
