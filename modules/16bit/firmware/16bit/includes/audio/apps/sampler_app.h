#pragma once

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "io.h"
#include "midi.h"
#include "fs/FS.h"
#include "psram.h"
#include "audio/manager.h"
#include "audio/samples/s01.h"
#include "audio/apps/sampler/sampler_dsp.h"
#include "audio/apps/sampler/sampler_wav.h"
#include "audio/apps/sampler/sampler_routing.h"
#include "audio/tools/sample_player.h"
#include "api/web_serial.h"
#include "audio/apps/interfaces/audio_app.h"
#include "audio/apps/motion_recorder.h"

#define TOTAL_SAMPLE_PLAYERS 12

// MODE = 4-bar motion recorder (this module, not BM: BM's MODE stopped the
// audio while held and replayed the kick on release). It records P1..P4 and
// the twelve MCC CCs (FX1 CC20..23, FX2 CC27..30, FX3 CC85..88) on MIDI clock;
// see motion_recorder.h. CC71 / CC74 (P3 / P4 over MIDI) are not recorded.

class SamplerApp : public AudioApp {
    private:
        static SamplerApp* instance;
        FS *fs = FS::getInstance();
        IO *io = IO::getInstance();
        PSRAM *psram = PSRAM::getInstance();
        AudioManager *audioManager = AudioManager::getInstance();
        MIDI *midi = MIDI::getInstance();
        WebSerial* webSerial = WebSerial::getInstance();
        SamplerRouting routing;
        uint16_t p1Value = 0;
        uint16_t p2Value = 0;
        MotionRecorder recorder;
        // Last values sent to the filters / FX, so playback only touches a
        // parameter when its recorded (or offset) value changes.
        MotionRecorder::Frame appliedFrame = {};
        bool frameApplied = false;
        bool knobsFirstRead = true;
        uint32_t lastKnobsReadMs = 0;

        uint16_t currentBPM = 120;

        // Default baked-in sample on slot 0 (C)
        int16_t* defaultSample = (int16_t*)s01_wav;
        uint32_t defaultSampleLen = s01_wav_len / 2;
        uint32_t defaultSamplePlayhead = defaultSampleLen;
        uint32_t lastKickPlayhead = defaultSampleLen;
        float velocityOfDefaultSample = 1.0f;

        Config config{4, "/sampler_config.dat"};

        // Uploadable samples (slots 1..11; slot 0 always plays defaultSample)
        SamplePlayer players[TOTAL_SAMPLE_PLAYERS] = {
            SamplePlayer(0), SamplePlayer(1), SamplePlayer(2), SamplePlayer(3), SamplePlayer(4), SamplePlayer(5),
            SamplePlayer(6), SamplePlayer(7), SamplePlayer(8), SamplePlayer(9), SamplePlayer(10),
            SamplePlayer(11)
        };

        // Pending upload outcome (populated while audio stopped, reported after reload)
        struct UploadResult {
            int slot = -1;
            bool saved = false;
            bool flashFailed = false;
            SamplerWav::Error wavError = SamplerWav::Error::OK;
            size_t samples = 0;
            size_t bytes = 0;
            size_t slotSizes[SamplerWav::TOTAL_SLOTS] = {};
        };
        UploadResult pendingUpload;

        size_t totalUsedPcmBytes() const {
            size_t total = 0;
            for (int i = 1; i < TOTAL_SAMPLE_PLAYERS; ++i) {
                total += players[i].getLoadedBytes();
            }
            return total;
        }

        uint8_t getConfiguredFx(uint8_t fxIndex) {
            return (uint8_t)config.get(fxIndex, SamplerRouting::defaultFxForSlot(fxIndex));
        }

        const char* getConfiguredFxName(uint8_t fxIndex) {
            const char* name = SamplerRouting::fxName(getConfiguredFx(fxIndex));
            return name ? name : "noop";
        }

    public:
        SamplerApp() {

        }
        
        static AudioApp* getInstance() {
            if (!instance) {
                instance = new SamplerApp();
            }
            return instance;
        }

        void init() override {
            audioManager->setAdcEnabled(false);
            psram->freeall();
            knobsFirstRead = true;

            config.load();
            uint8_t fx1Value = getConfiguredFx(CONFIG_FX1_INDEX);
            uint8_t fx2Value = getConfiguredFx(CONFIG_FX2_INDEX);
            uint8_t fx3Value = getConfiguredFx(CONFIG_FX3_INDEX);

            // Allocate FX buffers once from PSRAM (before samples), then load
            // uploadable slots 1..11 (slot 0 always plays the flash kick s01_wav).
            routing.init(audioManager, currentBPM, fx1Value, fx2Value, fx3Value);

            for (int i = 1; i < TOTAL_SAMPLE_PLAYERS; i++) {
                players[i].init();
            }

            // Re-apply current physical knob positions after audio restart.
            applyP3(io->getCV1());
            applyP4(io->getCV2());

            // Every audio start (boot, set-fx, sample upload) re-creates the
            // FX at their defaults, so earlier CC values no longer apply. The
            // take is RAM only and is dropped too.
            recorder.setLedCallback(&SamplerApp::setRecorderLed);
            recorder.begin(time_us_32() / 1000);
            recorder.clearCurrentCcs();
        }

        __attribute__((hot)) void audioCallback(AudioInput *input, AudioOutput *output) override {
            (void)input;
            audioManager->startAudioLock();

            // Group A (first 6 keys: 0..5 -> C..F) -> Out 1 (OUT L) ONLY
            float sumGroupA = 0.0f;

            // Detect a fresh kick onset (the default sample was just retriggered).
            // We sample the playhead BEFORE it advances, so an onset is a reset
            // to 0 (either from idle, or a retrigger while still playing).
            uint32_t playheadOnEntry = defaultSamplePlayhead;
            bool kickOnset = (playheadOnEntry == 0 && lastKickPlayhead != 0);
            lastKickPlayhead = playheadOnEntry;

            if (defaultSamplePlayhead < defaultSampleLen) {
                sumGroupA += (defaultSample[defaultSamplePlayhead++] / 32768.0f) * velocityOfDefaultSample;
            }

            bool groupAUploadedOnset = false;
            for (int i = 1; i < SamplerWav::GROUP_A_COUNT; ++i) {
                sumGroupA += players[i].process() / 32768.0f;
                if (players[i].consumeOnset()) {
                    groupAUploadedOnset = true;
                }
            }
            bool groupAOnset = kickOnset || groupAUploadedOnset;

            // Group B (upper 6 keys: 6..11 -> F#..B) -> Out 2 (OUT R) ONLY
            float sumGroupB = 0.0f;
            bool groupBOnset = false;
            for (int i = SamplerWav::GROUP_A_COUNT; i < TOTAL_SAMPLE_PLAYERS; ++i) {
                sumGroupB += players[i].process() / 32768.0f;
                if (players[i].consumeOnset()) {
                    groupBOnset = true;
                }
            }

            audioManager->endAudioLock();

            // Strict split outputs: Group A -> output->left (Out 1 / OUT L),
            // Group B -> output->right (Out 2 / OUT R), zero crossfeed.
            routing.process(sumGroupA, groupAOnset, sumGroupB, groupBOnset,
                            output->left, output->right);
        }

        __attribute__((cold, noinline)) void noteOnCallback(uint8_t channel, uint8_t note, uint8_t velocity) override {
            (void)channel;
            uint8_t sampleToPlay = note % 12;
            // Keep current playback method for sampleId 0
            float velocityNorm = velocity / 127.0f;
            float realVelocity = powf(velocityNorm, 2.0f);
            if (sampleToPlay == 0) {
                audioManager->startAudioLock();
                defaultSamplePlayhead = 0;
                velocityOfDefaultSample = realVelocity;
                audioManager->endAudioLock();
            } else if (sampleToPlay < TOTAL_SAMPLE_PLAYERS) {
                // Use SamplePlayer for sampleId 1 to 11
                audioManager->startAudioLock();
                players[sampleToPlay].play(realVelocity);
                audioManager->endAudioLock();
            }
        }

        __attribute__((cold, noinline)) void noteOffCallback(uint8_t channel, uint8_t note, uint8_t velocity) override {
            (void)channel;
            (void)note;
            (void)velocity;
        }

        __attribute__((cold, noinline)) void ccChangeCallback(uint8_t channel, uint8_t cc, uint8_t value) override {
            (void)channel;
            // During playback a recorded MCC CC is owned by the loop: keep its
            // latest value (the recorder turns moves into an offset) but don't
            // apply it. MCC CCs missing from the take stay live.
            if (recorder.ownsCc(cc)) {
                recorder.setCurrentCc(cc, value);
                return;
            }

            // Filter Controls for Group A (the loop owns P3 / P4 during playback)
            if (cc == 71) {
                cv1UpdateCallback(value * 32);
            } else if (cc == 74) {
                cv2UpdateCallback(value * 32);
            }

            if (applyFxCc(cc, value)) {
                recorder.setCurrentCc(cc, value);
            }
        }

        // MCC CC -> FX parameter: Bank A CC20..23 -> FX1, Bank B CC27..30 ->
        // FX2, Bank C CC85..88 -> FX3. Returns false for any other CC.
        bool applyFxCc(uint8_t cc, uint8_t value) {
            return routing.applyFxCc(cc, value);
        }

        __attribute__((cold, noinline)) void cv1UpdateCallback(uint16_t cv1) override {
            if (!recorder.isPlayingBack()) {
                applyP3(cv1);
            }
        }

        __attribute__((cold, noinline)) void cv2UpdateCallback(uint16_t cv2) override {
            if (!recorder.isPlayingBack()) {
                applyP4(cv2);
            }
        }

        void applyP3(uint16_t cv1) {
            routing.applyP3(cv1);
        }

        void applyP4(uint16_t cv2) {
            routing.applyP4(cv2);
        }

        static float knobNormalize(uint16_t value) {
            return SamplerRouting::knobNormalizeP12(value);
        }

        void applyP1(uint16_t p1) {
            routing.applyP1(p1);
        }

        void applyP2(uint16_t p2) {
            routing.applyP2(p2);
        }

        // The audio core leaves ADC0 / ADC1 alone here (setAdcEnabled(false)),
        // so read P1 / P2 from the main loop, under the same lock IO uses.
        void readP1P2Knobs() {
            uint32_t now = time_us_32() / 1000;
            if (!knobsFirstRead && (now - lastKnobsReadMs) < KNOB_P12_READ_INTERVAL_MS) {
                return;
            }
            lastKnobsReadMs = now;

            audioManager->startAdcLock();
            adc_select_input(A0);
            uint16_t newP1 = adc_read();
            adc_select_input(A1);
            uint16_t newP2 = adc_read();
            audioManager->endAdcLock();

            // The loop owns P1 / P2 during playback; keep tracking them for
            // the knob offset.
            if (knobsFirstRead || abs((int)p1Value - (int)newP1) > KNOB_P12_ADC_DIFF_THRESHOLD) {
                p1Value = newP1;
                if (!recorder.isPlayingBack()) {
                    applyP1(p1Value);
                }
            }
            if (knobsFirstRead || abs((int)p2Value - (int)newP2) > KNOB_P12_ADC_DIFF_THRESHOLD) {
                p2Value = newP2;
                if (!recorder.isPlayingBack()) {
                    applyP2(p2Value);
                }
            }
            knobsFirstRead = false;
        }

        __attribute__((cold, noinline)) void buttonPressedCallback(bool pressed) override {
            const MotionRecorder::State before = recorder.getState();
            recorder.buttonChanged(pressed, time_us_32() / 1000);

            // Knob moves were only tracked while the loop played: hand the
            // filters and FX back to the live controls.
            if (!pressed && before == MotionRecorder::STATE_PLAYBACK && recorder.isLive()) {
                applyLiveControls();
            }
        }

        void readKnobs(uint16_t knobs[MotionRecorder::KNOB_COUNT]) {
            knobs[MotionRecorder::KNOB_P1] = p1Value;
            knobs[MotionRecorder::KNOB_P2] = p2Value;
            knobs[MotionRecorder::KNOB_P3] = io->getCV1();
            knobs[MotionRecorder::KNOB_P4] = io->getCV2();
        }

        void applyLiveControls() {
            uint16_t knobs[MotionRecorder::KNOB_COUNT];
            readKnobs(knobs);
            applyP1(knobs[MotionRecorder::KNOB_P1]);
            applyP2(knobs[MotionRecorder::KNOB_P2]);
            applyP3(knobs[MotionRecorder::KNOB_P3]);
            applyP4(knobs[MotionRecorder::KNOB_P4]);
            for (uint8_t i = 0; i < MotionRecorder::CC_COUNT; i++) {
                uint8_t cc = MotionRecorder::ccNumber(i);
                uint8_t value = recorder.getCurrentCc(cc);
                if (value != MotionRecorder::CC_UNSET) {
                    applyFxCc(cc, value);
                }
            }
        }

        static void setRecorderLed(bool on) {
            IO::getInstance()->setLED(on);
        }

        static void applyRecordedFrame(void* context, const MotionRecorder::Frame& frame) {
            SamplerApp* self = static_cast<SamplerApp*>(context);
            if (self == nullptr) {
                return;
            }

            // The first frame of a loop applies everything; later frames only
            // what changed.
            bool all = !self->frameApplied;
            self->frameApplied = true;
            MotionRecorder::Frame& last = self->appliedFrame;
            void (SamplerApp::*knobApply[MotionRecorder::KNOB_COUNT])(uint16_t) = {
                &SamplerApp::applyP1, &SamplerApp::applyP2,
                &SamplerApp::applyP3, &SamplerApp::applyP4,
            };
            for (uint8_t i = 0; i < MotionRecorder::KNOB_COUNT; i++) {
                if (all || frame.knobs[i] != last.knobs[i]) {
                    (self->*knobApply[i])(frame.knobs[i]);
                }
            }
            for (uint8_t i = 0; i < MotionRecorder::CC_COUNT; i++) {
                if (frame.ccs[i] != MotionRecorder::CC_UNSET &&
                    (all || frame.ccs[i] != last.ccs[i])) {
                    self->applyFxCc(MotionRecorder::ccNumber(i), frame.ccs[i]);
                }
            }
            last = frame;
        }

        void realtimeCallback(uint8_t realtimeType) override {
            switch (realtimeType) {
                case MIDI_REALTIME_CLOCK: {
                    if (!recorder.isPlayingBack()) {
                        frameApplied = false;
                    }
                    uint16_t knobs[MotionRecorder::KNOB_COUNT];
                    readKnobs(knobs);
                    recorder.onClock(knobs, &SamplerApp::applyRecordedFrame, this);
                    break;
                }
                case MIDI_REALTIME_START:
                    recorder.onStart();
                    break;
                default:
                    // STOP/CONTINUE keep the take; with no clock the playhead holds.
                    break;
            }
        }

        __attribute__((cold, noinline)) void bpmChangeCallback(int bpm) override {
            currentBPM = (uint16_t)bpm;
            routing.setBPM(currentBPM);
        }

        void setFX(int8_t index, int8_t value) {
            if (index < 0 || value < 0) return;
            routing.setFX((uint8_t)index, (uint8_t)value, audioManager, currentBPM);
        }

        bool onCommandCallback(const char* cmd) override {
            // Query full sampler capability, memory usage, and FX state snapshot.
            if (strcmp(cmd, "get-sampler-info") == 0) {
                char buf[512];
                snprintf(
                    buf, sizeof(buf),
                    "{\"app\":\"sampler\",\"version\":\"%s\",\"routing\":\"split\","
                    "\"sample_rate\":%u,\"bits\":%u,\"channels\":%u,\"slots\":%u,"
                    "\"group_a\":[0,1,2,3,4,5],\"group_b\":[6,7,8,9,10,11],\"locked_slots\":[0],"
                    "\"max_upload_wav_bytes\":%u,\"max_slot_pcm_bytes\":%u,"
                    "\"max_total_pcm_bytes\":%u,\"used_pcm_bytes\":%u,"
                    "\"fx1\":\"%s\",\"fx2\":\"%s\",\"fx3\":\"%s\","
                    "\"supported_fx\":[\"noop\",\"delay\",\"metalverb\",\"rumble\",\"freqshift\"]}",
                    PICO_PROGRAM_VERSION_STRING,
                    (unsigned)SamplerWav::SAMPLE_RATE,
                    (unsigned)SamplerWav::BITS_PER_SAMPLE,
                    (unsigned)SamplerWav::CHANNELS,
                    (unsigned)SamplerWav::TOTAL_SLOTS,
                    (unsigned)SamplerWav::MAX_UPLOAD_WAV_BYTES,
                    (unsigned)SamplerWav::MAX_SLOT_PCM_BYTES,
                    (unsigned)SamplerWav::MAX_TOTAL_PCM_BYTES,
                    (unsigned)totalUsedPcmBytes(),
                    getConfiguredFxName(CONFIG_FX1_INDEX),
                    getConfiguredFxName(CONFIG_FX2_INDEX),
                    getConfiguredFxName(CONFIG_FX3_INDEX));
                webSerial->sendValue(buf);
                return true;
            }

            // Query loaded PCM16 sample counts for slots 0..11.
            if (strcmp(cmd, "get-samples") == 0) {
                char buf[192];
                int pos = snprintf(buf, sizeof(buf), "%u", (unsigned)defaultSampleLen);
                for (int i = 1; i < TOTAL_SAMPLE_PLAYERS && pos > 0 && (size_t)pos < sizeof(buf); ++i) {
                    pos += snprintf(buf + pos, sizeof(buf) - (size_t)pos, ",%u",
                                    (unsigned)players[i].getLength());
                }
                webSerial->sendValue(buf);
                return true;
            }

            // Parse: delete-sample <slot 1-11>
            if (strncmp(cmd, "delete-sample ", 14) == 0) {
                int sampleId = -1;
                if (sscanf(cmd + 14, "%d", &sampleId) != 1) {
                    webSerial->sendValue("err:invalid_slot");
                    return true;
                }
                if (sampleId == SamplerWav::LOCKED_SLOT) {
                    webSerial->sendValue("err:slot_locked");
                    return true;
                }
                if (sampleId < 1 || sampleId >= TOTAL_SAMPLE_PLAYERS) {
                    webSerial->sendValue("err:invalid_slot");
                    return true;
                }
                audioManager->stop();
                bool ok = SamplePlayer::removeSample((uint8_t)sampleId);
                audioManager->start();
                webSerial->sendValue(ok ? "ok" : "err:flash_delete_failed");
                return true;
            }

            // Parse: set-fx-param <slot 1-3> <param 0-3> <value 0-127>
            if (strncmp(cmd, "set-fx-param ", 13) == 0) {
                int slot = -1, param = -1, val = -1;
                if (sscanf(cmd + 13, "%d %d %d", &slot, &param, &val) != 3 ||
                    slot < 1 || slot > 3 || param < 0 || param > 3 || val < 0 || val > 127) {
                    webSerial->sendValue("err:invalid_args");
                    return true;
                }
                uint8_t cc = MotionRecorder::ccNumber((uint8_t)((slot - 1) * MotionRecorder::MCC_CCS_PER_BANK + param));
                ccChangeCallback(0, cc, (uint8_t)val);
                webSerial->sendValue("ok");
                return true;
            }

            // Parse: reset-fx
            if (strcmp(cmd, "reset-fx") == 0) {
                audioManager->stop();
                config.set(CONFIG_FX1_INDEX, SamplerRouting::defaultFxForSlot(CONFIG_FX1_INDEX));
                config.set(CONFIG_FX2_INDEX, SamplerRouting::defaultFxForSlot(CONFIG_FX2_INDEX));
                config.set(CONFIG_FX3_INDEX, SamplerRouting::defaultFxForSlot(CONFIG_FX3_INDEX));
                config.save();
                audioManager->start();
                webSerial->sendValue("ok");
                return true;
            }

            // Parse: play-sample <sample-id>
            if (strncmp(cmd, "play-sample", 11) == 0) {
                int sampleId = -1;
                if (cmd[11] != ' ' || sscanf(cmd + 12, "%d", &sampleId) != 1 ||
                    sampleId < 0 || sampleId >= TOTAL_SAMPLE_PLAYERS) {
                    printf("ERR play-sample code=invalid_slot msg=Usage: play-sample <sample-id 0-11>\n");
                    return true;
                }

                audioManager->startAudioLock();
                if (sampleId == 0) {
                    defaultSamplePlayhead = 0;
                    velocityOfDefaultSample = 0.8f;
                } else {
                    players[sampleId].play(0.8f);
                }
                audioManager->endAudioLock();

                return true;
            }

            // Parse: set-fx<fx-id> <fx-name>
            if (strncmp(cmd, "set-fx", 6) == 0) {
                int8_t fxIndex = -1;
                char fxId = cmd[6];
                if (fxId == '1') {
                    fxIndex = CONFIG_FX1_INDEX;
                } else if (fxId == '2') {
                    fxIndex = CONFIG_FX2_INDEX;
                } else if (fxId == '3') {
                    fxIndex = CONFIG_FX3_INDEX;
                } else {
                    printf("ERR set-fx code=invalid_slot msg=Usage: set-fx<1-3> <noop|delay|metalverb|rumble|freqshift>\n");
                    return true;
                }

                if (cmd[7] != ' ') {
                    printf("ERR set-fx code=invalid_args msg=Usage: set-fx<1-3> <noop|delay|metalverb|rumble|freqshift>\n");
                    return true;
                }

                const char* fxName = cmd + 8;
                int8_t newFx = SamplerRouting::fxFromName(fxName);
                if (newFx < 0) {
                    printf("ERR set-fx code=unknown_fx msg=No such fx found: %s\n", fxName);
                    return true;
                }

                // Stop the audio manager & save the config.
                // Starting the audio manager reloads this app with the saved FX.
                audioManager->stop();
                config.set(fxIndex, newFx);
                config.save();
                audioManager->start();
                printf("OK set-fx%c %s\n", fxId, SamplerRouting::fxName((uint8_t)newFx));
                return true;
            }

            // Parse: get-fx<fx-id>
            if (strncmp(cmd, "get-fx", 6) == 0 && cmd[7] == '\0') {
                int8_t fxIndex = -1;
                char fxId = cmd[6];
                if (fxId == '1') {
                    fxIndex = CONFIG_FX1_INDEX;
                } else if (fxId == '2') {
                    fxIndex = CONFIG_FX2_INDEX;
                } else if (fxId == '3') {
                    fxIndex = CONFIG_FX3_INDEX;
                } else {
                    printf("Usage: get-fx<1-3>\n");
                    return true;
                }

                webSerial->sendValue(getConfiguredFxName((uint8_t)fxIndex));
                return true;
            }

            // Parse: write-sample-base64 <sample-id> <original-size> <base64-length>
            if (strncmp(cmd, "write-sample-base64 ", 20) == 0) {
                int sampleId = -1, originalSize = -1, base64Size = -1;
                if (sscanf(cmd + 20, "%d %d %d", &sampleId, &originalSize, &base64Size) != 3) {
                    printf("ERR upload slot=-1 code=invalid_args msg=Usage: write-sample-base64 <slot 1-11> <wav-bytes> <base64-length>\n");
                    return true;
                }

                if (sampleId == SamplerWav::LOCKED_SLOT) {
                    printf("ERR upload slot=0 code=slot_locked msg=Slot 0 (C) is the built-in kick and cannot be overwritten\n");
                    return true;
                }

                if (sampleId < 1 || sampleId >= TOTAL_SAMPLE_PLAYERS || originalSize <= 0 || base64Size <= 0) {
                    printf("ERR upload slot=%d code=invalid_args msg=Slot must be 1..11 and sizes positive\n", sampleId);
                    return true;
                }

                if ((size_t)originalSize > SamplerWav::MAX_UPLOAD_WAV_BYTES) {
                    printf("ERR upload slot=%d code=%s msg=%s\n",
                           sampleId,
                           SamplerWav::errorCode(SamplerWav::Error::WAV_TOO_LARGE),
                           SamplerWav::errorMessage(SamplerWav::Error::WAV_TOO_LARGE));
                    return true;
                }

                if ((size_t)base64Size > SamplerWav::MAX_BASE64_BYTES) {
                    printf("ERR upload slot=%d code=base64_too_large msg=Base64 payload exceeds 2097152 byte limit\n", sampleId);
                    return true;
                }

                // Snapshot per-slot loaded PCM sizes BEFORE audio stops and PSRAM is freed.
                pendingUpload = UploadResult{};
                pendingUpload.slot = sampleId;
                for (int i = 1; i < TOTAL_SAMPLE_PLAYERS; ++i) {
                    pendingUpload.slotSizes[i] = players[i].getLoadedBytes();
                }

                bool accepted = webSerial->acceptBinary(
                    originalSize,
                    base64Size,
                    [this, sampleId](uint8_t* data, int size) {
                        SamplerWav::WavSlice slice;
                        SamplerWav::Error wavErr = SamplerWav::parseUploadWav(data, (size_t)size, slice);
                        if (wavErr != SamplerWav::Error::OK) {
                            pendingUpload.wavError = wavErr;
                            return;
                        }
                        SamplerWav::Error budgetErr = SamplerWav::checkTotalBudget(
                            pendingUpload.slotSizes, (uint8_t)sampleId, slice.dataBytes);
                        if (budgetErr != SamplerWav::Error::OK) {
                            pendingUpload.wavError = budgetErr;
                            return;
                        }
                        if (!SamplePlayer::saveSamplePcm((uint8_t)sampleId,
                                                         data + slice.dataOffset,
                                                         slice.dataBytes)) {
                            pendingUpload.flashFailed = true;
                            return;
                        }
                        pendingUpload.saved = true;
                        pendingUpload.samples = slice.sampleCount;
                        pendingUpload.bytes = slice.dataBytes;
                    },
                    [sampleId](const char* code, const char* msg) {
                        printf("ERR upload slot=%d code=%s msg=%s\n", sampleId, code, msg);
                    },
                    [this]() {
                        if (pendingUpload.saved) {
                            printf("Sample %02d saved\n", pendingUpload.slot);
                            printf("OK upload slot=%d samples=%u bytes=%u used_bytes=%u max_total_bytes=%u\n",
                                   pendingUpload.slot,
                                   (unsigned)pendingUpload.samples,
                                   (unsigned)pendingUpload.bytes,
                                   (unsigned)totalUsedPcmBytes(),
                                   (unsigned)SamplerWav::MAX_TOTAL_PCM_BYTES);
                        } else if (pendingUpload.flashFailed) {
                            printf("Failed to save sample %02d\n", pendingUpload.slot);
                            printf("ERR upload slot=%d code=flash_write_failed msg=Failed to write sample to flash\n",
                                   pendingUpload.slot);
                        } else {
                            printf("ERR upload slot=%d code=%s msg=%s\n",
                                   pendingUpload.slot,
                                   SamplerWav::errorCode(pendingUpload.wavError),
                                   SamplerWav::errorMessage(pendingUpload.wavError));
                        }
                    });

                if (!accepted) {
                    return true;
                }

                printf("Ready to receive %d Base64 chars for sample %02d (original %d bytes)\n",
                       base64Size, sampleId, originalSize);
                return true;
            }

            return false;
        }

        void update() override {
            readP1P2Knobs();
            recorder.update(time_us_32() / 1000);
        }
};

SamplerApp* SamplerApp::instance = nullptr;
