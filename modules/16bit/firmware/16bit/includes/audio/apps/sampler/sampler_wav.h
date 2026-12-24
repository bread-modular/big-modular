#pragma once

// Pico-free WAV validation, legacy stored-sample detection, and memory-budget
// helpers for the 16bit sampler app. Shared between firmware (sample_player.h,
// sampler_app.h) and host regression tests (tools/sim_sampler_routing.cpp).

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace SamplerWav {

static constexpr uint32_t SAMPLE_RATE = 44100;
static constexpr uint16_t CHANNELS = 1;
static constexpr uint16_t BITS_PER_SAMPLE = 16;
static constexpr uint16_t AUDIO_FORMAT_PCM = 1;

static constexpr uint8_t TOTAL_SLOTS = 12;
static constexpr uint8_t GROUP_A_COUNT = 6;  // keys 0..5 -> Out 1 (OUT L)
static constexpr uint8_t LOCKED_SLOT = 0;    // key 0 (C) = built-in flash kick

// Per-upload and total memory limits (board has 8 MiB PSRAM + 14 MiB LittleFS).
// Max WAV upload 1,500,000 B -> base64(4 + 1,500,000) = 2,000,008 chars
// (fits inside WEB_SERIAL_BUFFER_SIZE = 2 MiB = 2,097,152 chars).
// Max total PCM16 across uploadable slots 1..11 = 6 MiB (6,291,456 B,
// ~71.3 s at 44.1 kHz), leaving > 2 MiB PSRAM for FX buffers (~530 KB max)
// and headroom, and comfortably fitting inside 14 MiB LittleFS even during
// atomic temp-file replacement.
static constexpr size_t MAX_UPLOAD_WAV_BYTES = 1500000;
static constexpr size_t MAX_SLOT_PCM_BYTES = 1500000;
static constexpr size_t MAX_TOTAL_PCM_BYTES = 6 * 1024 * 1024;
static constexpr size_t MAX_BASE64_BYTES = 2 * 1024 * 1024;

enum class Error : uint8_t {
    OK = 0,
    INVALID_WAV,
    UNSUPPORTED_FORMAT,
    UNSUPPORTED_CHANNELS,
    UNSUPPORTED_SAMPLE_RATE,
    UNSUPPORTED_BIT_DEPTH,
    EMPTY_SAMPLE,
    WAV_TOO_LARGE,
    SLOT_TOO_LARGE,
    TOTAL_MEMORY_EXCEEDED,
};

enum class StoredFormat : uint8_t {
    RAW_PCM16 = 0,
    RIFF_WAV,
    LEGACY_SHIFTED_WAV,
};

struct WavSlice {
    size_t dataOffset = 0;
    size_t dataBytes = 0;
    size_t sampleCount = 0;
};

inline const char* errorCode(Error err) {
    switch (err) {
        case Error::OK: return "ok";
        case Error::INVALID_WAV: return "invalid_wav";
        case Error::UNSUPPORTED_FORMAT: return "unsupported_format";
        case Error::UNSUPPORTED_CHANNELS: return "unsupported_channels";
        case Error::UNSUPPORTED_SAMPLE_RATE: return "unsupported_sample_rate";
        case Error::UNSUPPORTED_BIT_DEPTH: return "unsupported_bit_depth";
        case Error::EMPTY_SAMPLE: return "empty_sample";
        case Error::WAV_TOO_LARGE: return "wav_too_large";
        case Error::SLOT_TOO_LARGE: return "slot_too_large";
        case Error::TOTAL_MEMORY_EXCEEDED: return "total_memory_exceeded";
    }
    return "invalid_wav";
}

inline const char* errorMessage(Error err) {
    switch (err) {
        case Error::OK: return "ok";
        case Error::INVALID_WAV: return "Invalid or truncated RIFF/WAVE file";
        case Error::UNSUPPORTED_FORMAT: return "Only uncompressed PCM WAV (format 1) is supported";
        case Error::UNSUPPORTED_CHANNELS: return "Only mono (1 channel) WAV is supported";
        case Error::UNSUPPORTED_SAMPLE_RATE: return "Only 44100 Hz sample rate is supported";
        case Error::UNSUPPORTED_BIT_DEPTH: return "Only 16-bit PCM WAV is supported";
        case Error::EMPTY_SAMPLE: return "WAV data chunk is empty or has odd byte length";
        case Error::WAV_TOO_LARGE: return "WAV file exceeds 1500000 byte upload limit";
        case Error::SLOT_TOO_LARGE: return "Sample PCM exceeds 1500000 byte per-slot limit";
        case Error::TOTAL_MEMORY_EXCEEDED: return "Total sample memory exceeds 6291456 byte board limit";
    }
    return "Invalid WAV file";
}

inline uint16_t readU16LE(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

inline uint32_t readU32LE(const uint8_t* p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

// Walk RIFF subchunks starting at `firstChunkOffset` (12 for standard RIFF/WAVE,
// 8 for legacy firmware files stored via `data + 4`). If `strictBounds` is true,
// a chunk extending past `len` fails; if false (legacy files on flash), the
// data chunk is clamped safely to remaining bytes.
inline Error walkWaveChunks(const uint8_t* buf, size_t len, size_t firstChunkOffset,
                            bool strictBounds, WavSlice& out) {
    out = WavSlice{};
    if (buf == nullptr || firstChunkOffset >= len) {
        return Error::INVALID_WAV;
    }

    bool foundFmt = false;
    bool foundData = false;
    size_t off = firstChunkOffset;

    while (off + 8 <= len) {
        const uint8_t* hdr = buf + off;
        uint32_t chunkSize = readU32LE(hdr + 4);
        size_t payloadOff = off + 8;
        size_t avail = len - payloadOff;

        if (memcmp(hdr, "fmt ", 4) == 0) {
            if (chunkSize < 16 || chunkSize > avail) {
                return Error::INVALID_WAV;
            }
            const uint8_t* fmt = buf + payloadOff;
            uint16_t audioFormat = readU16LE(fmt + 0);
            uint16_t channels = readU16LE(fmt + 2);
            uint32_t sampleRate = readU32LE(fmt + 4);
            uint16_t bitsPerSample = readU16LE(fmt + 14);

            if (audioFormat != AUDIO_FORMAT_PCM) {
                return Error::UNSUPPORTED_FORMAT;
            }
            if (channels != CHANNELS) {
                return Error::UNSUPPORTED_CHANNELS;
            }
            if (sampleRate != SAMPLE_RATE) {
                return Error::UNSUPPORTED_SAMPLE_RATE;
            }
            if (bitsPerSample != BITS_PER_SAMPLE) {
                return Error::UNSUPPORTED_BIT_DEPTH;
            }
            foundFmt = true;
        } else if (memcmp(hdr, "data", 4) == 0) {
            size_t dataBytes = chunkSize;
            if (chunkSize > avail) {
                if (strictBounds) {
                    return Error::INVALID_WAV;
                }
                dataBytes = avail;
            }
            out.dataOffset = payloadOff;
            out.dataBytes = dataBytes;
            foundData = true;
            if (foundFmt) {
                break;
            }
        }

        if (chunkSize > avail) {
            if (strictBounds) {
                return Error::INVALID_WAV;
            }
            break;
        }
        size_t step = 8u + (size_t)chunkSize + (size_t)(chunkSize & 1u);
        if (step > len - off) {
            break;
        }
        off += step;
    }

    if (!foundFmt || !foundData) {
        return Error::INVALID_WAV;
    }
    if (strictBounds) {
        if (out.dataBytes < 2 || (out.dataBytes & 1u) != 0) {
            return Error::EMPTY_SAMPLE;
        }
    } else {
        out.dataBytes &= ~size_t(1);
        if (out.dataBytes < 2) {
            return Error::EMPTY_SAMPLE;
        }
    }
    out.sampleCount = out.dataBytes / sizeof(int16_t);
    return Error::OK;
}

// Strict parser for incoming WAV uploads (`write-sample-base64`).
// Extracts the exact PCM16 `data` payload without skipping initial samples or
// trimming the tail.
inline Error parseUploadWav(const uint8_t* buf, size_t len, WavSlice& out) {
    out = WavSlice{};
    if (buf == nullptr || len < 44) {
        return Error::INVALID_WAV;
    }
    if (len > MAX_UPLOAD_WAV_BYTES) {
        return Error::WAV_TOO_LARGE;
    }
    if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
        return Error::INVALID_WAV;
    }

    Error err = walkWaveChunks(buf, len, 12, true, out);
    if (err != Error::OK) {
        return err;
    }
    if (out.dataBytes > MAX_SLOT_PCM_BYTES) {
        return Error::SLOT_TOO_LARGE;
    }
    return Error::OK;
}

// Detects the format of a `/samples/%02d.raw` file already stored on flash:
//   1. Standard RIFF/WAVE file ("RIFF" + "WAVE" + valid fmt/data)
//   2. Legacy shifted-WAV file from older firmware (`saveSample` wrote `data+4`,
//      so bytes 4..7 are "WAVE" and subchunks start at offset 8)
//   3. Pure raw signed 16-bit LE PCM (written by this updated firmware)
// Returns true if at least one PCM16 sample is available.
inline bool detectStoredSample(const uint8_t* buf, size_t len, WavSlice& out,
                               StoredFormat* formatOut = nullptr) {
    out = WavSlice{};
    if (buf == nullptr || len < 2) {
        return false;
    }

    if (len >= 44 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WAVE", 4) == 0) {
        if (walkWaveChunks(buf, len, 12, false, out) == Error::OK) {
            if (formatOut) *formatOut = StoredFormat::RIFF_WAV;
            return true;
        }
    }

    if (len >= 40 && memcmp(buf + 4, "WAVE", 4) == 0) {
        if (walkWaveChunks(buf, len, 8, false, out) == Error::OK) {
            if (formatOut) *formatOut = StoredFormat::LEGACY_SHIFTED_WAV;
            return true;
        }
    }

    out.dataOffset = 0;
    out.dataBytes = len & ~size_t(1);
    out.sampleCount = out.dataBytes / sizeof(int16_t);
    if (formatOut) *formatOut = StoredFormat::RAW_PCM16;
    return out.sampleCount > 0;
}

// Check whether placing `newPcmBytes` into `targetSlot` (1..11) fits within
// per-slot and total memory budgets. Replacing an existing slot subtracts its
// previous size first.
inline Error checkTotalBudget(const size_t slotPcmBytes[TOTAL_SLOTS], uint8_t targetSlot,
                              size_t newPcmBytes, size_t* projectedTotalOut = nullptr) {
    if (newPcmBytes < 2 || (newPcmBytes & 1u) != 0) {
        return Error::EMPTY_SAMPLE;
    }
    if (newPcmBytes > MAX_SLOT_PCM_BYTES) {
        return Error::SLOT_TOO_LARGE;
    }
    size_t otherBytes = 0;
    for (uint8_t i = 1; i < TOTAL_SLOTS; ++i) {
        if (i != targetSlot) {
            otherBytes += slotPcmBytes[i];
        }
    }
    size_t projected = otherBytes + newPcmBytes;
    if (projectedTotalOut) {
        *projectedTotalOut = projected;
    }
    if (projected > MAX_TOTAL_PCM_BYTES) {
        return Error::TOTAL_MEMORY_EXCEEDED;
    }
    return Error::OK;
}

}  // namespace SamplerWav
