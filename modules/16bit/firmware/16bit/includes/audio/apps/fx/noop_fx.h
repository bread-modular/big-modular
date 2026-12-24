#pragma once

#include "audio/apps/interfaces/audio_fx.h"

class NoopFX : public AudioFX {
public:
    NoopFX() {
        
    }

    virtual const char* getName() override {
        return "Noop";
    }

    virtual uint8_t getParameterCount() override {
        return 0;
    }

    virtual const char* getParameterName(uint8_t parameter) override {
        (void)parameter;
        return "";
    }

    virtual void init(AudioManager* audioManager) override {
        (void)audioManager;
    }

    virtual float process(float input) override {
        return input;
    }

    virtual void setBPM(uint16_t bpm) override {
        (void)bpm;
    }

    virtual void setParameter(uint8_t parameter, float value) override {
        (void)parameter;
        (void)value;
    }

    virtual float getParameter(uint8_t parameter) override {
        (void)parameter;
        return 0.0f;
    }

    virtual void setGate(bool gate) override {
        (void)gate;
    }
};