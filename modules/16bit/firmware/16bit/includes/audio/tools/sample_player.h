#pragma once

#include <stdio.h>
#include <string.h>
#include "psram.h"
#include "fs/pico_lfs.h"
#include "audio/apps/sampler/sampler_wav.h"

class SamplePlayer {
public:
    SamplePlayer(uint8_t sampleId): sampleId(sampleId) {
        length = 0;
        playhead = 0;
        loadedBytes = 0;
    }

    static void samplePath(uint8_t sampleId, char* out, size_t outSize) {
        snprintf(out, outSize, "/samples/%02d.raw", sampleId);
    }

    // Save validated raw 16-bit LE PCM samples atomically via temp file + rename
    // so a failed flash write never corrupts the previous sample in this slot.
    static bool saveSamplePcm(uint8_t sampleId, const uint8_t* pcmData, size_t pcmBytes) {
        if (pcmData == nullptr || pcmBytes < 2 || (pcmBytes & 1u) != 0) {
            return false;
        }
        char path[32];
        samplePath(sampleId, path, sizeof(path));
        return write_file_atomic(path, "/samples/.tmp", pcmData, pcmBytes);
    }

    // Backward-compatible helper: validates WAV and stores its exact PCM16 payload.
    static bool saveSample(uint8_t sampleId, uint8_t* data, int size) {
        if (data == nullptr || size <= 0) {
            return false;
        }
        SamplerWav::WavSlice slice;
        if (SamplerWav::parseUploadWav(data, (size_t)size, slice) != SamplerWav::Error::OK) {
            return false;
        }
        return saveSamplePcm(sampleId, data + slice.dataOffset, slice.dataBytes);
    }

    static bool removeSample(uint8_t sampleId) {
        char path[32];
        samplePath(sampleId, path, sizeof(path));
        if (!file_exists(path)) {
            return true;
        }
        return delete_file(path);
    }

    void init() {
        PSRAM* psram = PSRAM::getInstance();
        data = nullptr;
        length = 0;
        playhead = 0;
        loadedBytes = 0;
        onsetPending = false;

        char stream_path[32];
        samplePath(sampleId, stream_path, sizeof(stream_path));
        size_t file_size = get_file_size(stream_path);
        if (file_size < sizeof(int16_t)) {
            return;
        }

        uint8_t* raw = (uint8_t*)psram->alloc((uint32_t)file_size);
        if (raw == nullptr) {
            printf("Sample %02d skipped: out of PSRAM (%u bytes)\n",
                   sampleId, (unsigned)file_size);
            return;
        }

        size_t bytes_read = 0;
        if (!read_file(stream_path, raw, file_size, &bytes_read) || bytes_read != file_size) {
            return;
        }

        // Handle new raw PCM16 uploads, standard RIFF WAV files, AND legacy
        // shifted-WAV files saved by earlier firmware (`data + 4`).
        // Exact sample 0..N-1 playback: no initial transient skip, no tail cut.
        SamplerWav::WavSlice slice;
        if (!SamplerWav::detectStoredSample(raw, file_size, slice)) {
            return;
        }
        if (slice.dataOffset > 0) {
            memmove(raw, raw + slice.dataOffset, slice.dataBytes);
        }

        data = (int16_t*)raw;
        length = slice.sampleCount;
        loadedBytes = slice.dataBytes;
        playhead = length; // idle until play()
    }

    void play(float v) {
        playhead = 0;
        velocity = v;
        onsetPending = true;
    }

    int16_t process() {
        if (data != nullptr && playhead < length) {
            return (int16_t)(data[playhead++] * velocity);
        }
        return 0;
    }

    // Returns true once for each fresh play() trigger, so the audio callback
    // can detect onsets (e.g. to retrigger Rumble FX) without exposing the
    // playhead. Safe to call from the audio thread: play() is always invoked
    // under the audio lock, same as process().
    bool consumeOnset() {
        if (onsetPending) {
            onsetPending = false;
            return true;
        }
        return false;
    }

    size_t getLength() const { return length; }
    size_t getLoadedBytes() const { return loadedBytes; }

private:
    uint8_t sampleId;
    size_t playhead = 0;
    int16_t* data = nullptr;
    size_t length = 0;
    size_t loadedBytes = 0;
    float velocity = 1.0f;
    bool onsetPending = false;
};
