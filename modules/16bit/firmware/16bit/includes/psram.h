#pragma once

#include "pico/stdlib.h"
#include "hardware/structs/xip.h"

volatile uint8_t* PSRAM_BASE = (volatile uint8_t*)0x11000000;

class PSRAM;
PSRAM* psram_instance = nullptr;

class PSRAM {
    public:
        static constexpr uint32_t PSRAM_SIZE_BYTES = 8 * 1024 * 1024;

        PSRAM() {

        }

        void init() {
            gpio_set_function(0, GPIO_FUNC_XIP_CS1); 
            // Make sure PSRAM range is writable
            xip_ctrl_hw->ctrl |= XIP_CTRL_WRITABLE_M1_BITS;
        }

        // Bump allocator with 4-byte alignment and strict 8 MiB bounds check.
        // Returns nullptr instead of wrapping/corrupting memory on overflow.
        volatile uint8_t* alloc(uint32_t size) {
            uint32_t aligned = (current_position + 3u) & ~3u;
            if (size > PSRAM_SIZE_BYTES || aligned > PSRAM_SIZE_BYTES - size) {
                return nullptr;
            }
            volatile uint8_t* ptr = PSRAM_BASE + aligned;
            current_position = aligned + size;
            return ptr;
        }

        // We have a very simple allocator, so we need to free all the memory when we're done
        void freeall() {
            current_position = 0;
        }

        static PSRAM* getInstance() {
            if (psram_instance == nullptr) {
                psram_instance = new PSRAM();
            }
            return psram_instance;
        }

        uint32_t getUsageInBytes() const {
            return current_position;
        }

        uint32_t getCapacityInBytes() const {
            return PSRAM_SIZE_BYTES;
        }

        uint32_t getFreeInBytes() const {
            return PSRAM_SIZE_BYTES - current_position;
        }

    private:
        uint32_t current_position = 0;
};