#pragma once

#include <stdio.h>
#include <math.h>
#include <algorithm>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/util/queue.h"
#include "audio/dac.h"
#include "hardware/clocks.h"
#include "hardware/adc.h"
#include "hardware/structs/m33.h"
#include <functional>

#define BCK_PIN 1
#define A0 0
#define A1 1

typedef struct {
    float left;
    float right;
} AudioInput;

typedef struct {
    float left;
    float right;
} AudioOutput;

typedef void (*AudioCallbackFn)(AudioInput* input, AudioOutput* output);
typedef void (*OnAudioStartCallbackFn)();

using AudioStopCallbackFn = std::function<void()>;
using OnAudioStopCallbackFn = std::function<void()>;

critical_section_t audioCS;
critical_section_t adcCS;

// Forward declaration of the singleton class for Core1
class AudioManager;
AudioManager* g_audio_manager_instance = nullptr;

class AudioManager {
private:
    // Create queues for communication between cores
    AudioCallbackFn audioCallback = nullptr;
    AudioStopCallbackFn audioStopCallback = nullptr;
    OnAudioStopCallbackFn onAudioStopCallback = nullptr;
    OnAudioStartCallbackFn onAudioStartCallback = nullptr;
    
    DAC dac;
    bool initialized;
    volatile bool running = false;
    volatile bool core1Running = false;
    bool adcEnabled = false;

    // Load meter, written by core 1: cycles per audioCallback (sum / max over
    // the current window) and DAC FIFO underruns since boot.
    volatile uint32_t loadSamples = 0;
    volatile uint64_t loadSumCycles = 0;
    volatile uint32_t loadMaxCycles = 0;
    volatile uint32_t loadUnderruns = 0;
    volatile bool loadResetRequest = false;

    void recordLoad(uint32_t cycles) {
        if (loadResetRequest) {
            loadResetRequest = false;
            loadSamples = 0;
            loadSumCycles = 0;
            loadMaxCycles = 0;
        }
        loadSamples = loadSamples + 1;
        loadSumCycles = loadSumCycles + cycles;
        if (cycles > loadMaxCycles) {
            loadMaxCycles = cycles;
        }
    }
    
    // Private constructor for singleton pattern
    AudioManager() : 
        dac(pio0, 0, BCK_PIN),
        initialized(false) {
    }
    
    // Delete copy constructor and assignment operator
    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    // Helper function called by Core1
    static void core1_main() {
        // Access the singleton instance
        AudioManager* audio_mgr = AudioManager::getInstance();

        adc_init();
        adc_gpio_init(26 + A0);
        adc_gpio_init(26 + A1);

        uint32_t delay_us = 1000000 / audio_mgr->dac.getSampleRate(); // Microseconds between samples
        absolute_time_t next_sample_time = get_absolute_time();

        // Load meter (this module, not BM): core 1's cycle counter.
        m33_hw->demcr |= M33_DEMCR_TRCENA_BITS;
        m33_hw->dwt_ctrl |= M33_DWT_CTRL_CYCCNTENA_BITS;

        while (true) {
            // Calculate next sample time
            // next_sample_time = delayed_by_us(next_sample_time, delay_us);

            AudioInput input;

            if (audio_mgr->adcEnabled) {
                audio_mgr->startAdcLock();
                adc_select_input(A0);
                int16_t a0 = adc_read() - 2048;
                float a0Norm = a0/2048.0f;

                adc_select_input(A1);
                int16_t a1 = adc_read() - 2048;
                float a1Norm = a1/2048.0f;
                audio_mgr->endAdcLock();

                input.left = a0Norm;
                input.right = a1Norm;
            }

            AudioOutput output;
            const uint32_t startCycles = m33_hw->dwt_cyccnt;
            audio_mgr->audioCallback(&input, &output);
            audio_mgr->recordLoad(m33_hw->dwt_cyccnt - startCycles);

            int16_t left = std::clamp(output.left * 32768.0f, -32768.0f, 32767.0f);
            int16_t right = std::clamp(output.right * 32768.0f, -32768.0f, 32767.0f);

            // An empty FIFO here means the DAC ran dry: the sample is late.
            if (pio_sm_is_tx_fifo_empty(audio_mgr->dac.getPio(), audio_mgr->dac.getSm())) {
                audio_mgr->loadUnderruns++;
            }
            audio_mgr->dac.writeMono(left, right);
                                                  
            if (!audio_mgr->running) {
                if (audio_mgr->audioStopCallback) {
                    audio_mgr->audioStopCallback();
                    audio_mgr->audioStopCallback = nullptr;
                    if (audio_mgr->onAudioStopCallback) {
                        audio_mgr->onAudioStopCallback();
                    }
                }
                break;
            }

            // Wait until it's time for the next sample
            // sleep_until(next_sample_time);
        }
        audio_mgr->core1Running = false;
    }

public:
    // Get the singleton instance
    static AudioManager* getInstance() {
        if (g_audio_manager_instance == nullptr) {
            g_audio_manager_instance = new AudioManager();
        }
        return g_audio_manager_instance;
    }

    // Initialize the audio manager
    void init(uint32_t sample_rate) {
        if (initialized) {
            return;
        }

        critical_section_init(&audioCS);
        critical_section_init(&adcCS);
        
        // Initialize DAC
        dac.init(sample_rate);
        
        initialized = true;
        start();
    }

    void setAudioCallback(AudioCallbackFn callback) {
        audioCallback = callback;
    }

    void setOnAudioStartCallback(OnAudioStartCallbackFn callback) {
        onAudioStartCallback = callback;
    }

    void setOnAudioStopCallback(OnAudioStopCallbackFn callback) {
        onAudioStopCallback = callback;
    }

    void setAdcEnabled(bool enabled) {
        adcEnabled = enabled;
    }

    bool isAdcEnabled() {
        return adcEnabled;
    }
    
    // Get the DAC instance
    DAC* getDac() {
        return &dac;
    }

    // Load meter: average and peak audioCallback time in percent of one
    // sample period, DAC underruns since boot; starts a new window.
    void getLoad(float* averagePercent, float* peakPercent, uint32_t* underruns) {
        const float budget = clock_get_hz(clk_sys) / (float)dac.getSampleRate();
        const uint32_t samples = loadSamples;
        *averagePercent = samples ? 100.0f * (float)loadSumCycles / samples / budget : 0.0f;
        *peakPercent = 100.0f * loadMaxCycles / budget;
        *underruns = loadUnderruns;
        loadResetRequest = true;
    }

    void startAudioLock() {
        critical_section_enter_blocking(&audioCS);
    }

    void endAudioLock() {
        critical_section_exit(&audioCS);
    }

    void startAdcLock() {
        critical_section_enter_blocking(&adcCS);
    }
    
    void endAdcLock() {
        critical_section_exit(&adcCS);
    }

    void stop(AudioStopCallbackFn callback = nullptr) {
        running = false;
        audioStopCallback = callback;
        if (!callback) {
            absolute_time_t deadline = make_timeout_time_ms(50);
            while (core1Running && !time_reached(deadline)) {
                tight_loop_contents();
            }
            multicore_reset_core1();
            core1Running = false;
        }
    }

    void start() {
        if (onAudioStartCallback) {
            onAudioStartCallback();
        }
        running = true;
        core1Running = true;
        // Launch Core1 with our static helper function
        multicore_reset_core1();
        multicore_launch_core1(core1_main);
    }

    // Relaunch Core1 WITHOUT invoking the onAudioStartCallback (which would
    // re-run app->init() and tear down/re-create all voices). Used when the
    // audio engine must be stopped briefly (e.g. a flash write) but app state
    // must be preserved.
    void restart() {
        running = true;
        core1Running = true;
        multicore_reset_core1();
        multicore_launch_core1(core1_main);
    }
};