#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "fs/pico_lfs.h"
#include "utils/base64.h"
#include "psram.h"
#include "utils/crc32.h"
#include "audio/manager.h"
#include <functional>

#define WEB_SERIAL_BUFFER_SIZE (2 * 1024 * 1024) // 2MB per buffer
// TODO: Implement a better way to initialize this buffer (may be from the psram)
char binStoreBuffer[1024 * 2];

// Return true if the command was handled, false if it was not
typedef std::function<bool(const char*)> CommandCallback;
typedef std::function<void(uint8_t*, int)> BinaryCallback;
typedef std::function<void(const char*, const char*)> BinaryErrorCallback;
typedef std::function<void()> BinaryCompleteCallback;

class WebSerial {
    private:
        static WebSerial* instance;
        CommandCallback onCommandCallback;
        BinaryCallback onBinaryCallback;
        BinaryErrorCallback onBinaryErrorCallback;
        BinaryCompleteCallback onBinaryCompleteCallback;
        WebSerial() {
            psram = PSRAM::getInstance();
            encodedBuffer = nullptr;
            decodedBuffer = nullptr;
        }
        ~WebSerial() {}
        
    public:
        static WebSerial* getInstance() {
            if (instance == nullptr) {
                instance = new WebSerial();
            }
            return instance;
        }

        void init() {
            resetTransferState();
            commandBufferPos = 0;
        }

        void sendValue(int value) {
            printf("::val::%d::val::\n", value);
        }

        void sendValue(float value) {
            printf("::val::%f::val::\n", value);
        }

        void sendValue(const char* value) {
            printf("::val::%s::val::\n", value);
        }

        void sendBinary(uint8_t* data, int size) {
            if (size > WEB_SERIAL_BUFFER_SIZE) {
                printf("Error: Data size too large (%d > %d)\n", size, WEB_SERIAL_BUFFER_SIZE);
                return;
            }
            base64_encode(data, size, binStoreBuffer, sizeof(binStoreBuffer));
            printf("::bin::%s::bin::\n", binStoreBuffer);
        }

        void sendList(int* values, int length) {
            printf("::list::");
            for (int i = 0; i < length; i++) {
                printf("%d,", values[i]);
            }
            printf("::list::\n");
        }

        void sendList(float* values, int length) {
            printf("::list::");
            for (int i = 0; i < length; i++) {
                printf("%f,", values[i]);
            }
            printf("::list::\n");
        }

        void sendList(const char** values, int length) {
            printf("::list::");
            for (int i = 0; i < length; i++) {
                printf("%s,", values[i]);
            }
            printf("::list::\n");
        }

        void onCommand(CommandCallback callback) {
            onCommandCallback = callback;
        }

        bool acceptBinary(int size, int base64Size, BinaryCallback callback,
                          BinaryErrorCallback errorCallback = nullptr,
                          BinaryCompleteCallback completeCallback = nullptr) {
            if (size <= 0 || base64Size <= 0) {
                if (errorCallback) {
                    errorCallback("invalid_args", "Invalid transfer size");
                } else {
                    printf("Error: Invalid transfer size\n");
                }
                return false;
            }
            if (base64Size > WEB_SERIAL_BUFFER_SIZE) {
                if (errorCallback) {
                    errorCallback("base64_too_large", "Base64 payload exceeds 2 MiB buffer limit");
                } else {
                    printf("Error: Base64 data too large (%d > %d)\n", base64Size, WEB_SERIAL_BUFFER_SIZE);
                }
                return false;
            }

            // Stop audio first (waits for Core 1 halt), then reclaim PSRAM so
            // transfer buffers never collide with active audio or overflow 8 MiB.
            audioManager->stop();
            psram->freeall();

            if (!allocateMemory()) {
                audioManager->start();
                if (errorCallback) {
                    errorCallback("out_of_memory", "Failed to allocate PSRAM upload buffers");
                } else {
                    printf("Error: Out of PSRAM for upload buffers\n");
                }
                return false;
            }

            onBinaryCallback = callback;
            onBinaryErrorCallback = errorCallback;
            onBinaryCompleteCallback = completeCallback;
            transferMode = true;
            originalSize = size;
            currentTransferSize = base64Size;
            totalBytesTransferred = 0;
            commandBufferPos = 0;
            encodedPos = 0;
            return true;
        }
        
        void update() {
            static int poll_counter = 0;
            const int POLL_INTERVAL = 300;
            if (transferMode) {
                // Audio is stopped during upload: drain USB CDC rapidly so
                // host chunks never overrun RX FIFOs.
                for (int n = 0; n < 256; ++n) {
                    int c = getchar_timeout_us(0);
                    if (c == PICO_ERROR_TIMEOUT) {
                        break;
                    }
                    if (c == '\n' || c == '\r') {
                        // Ignore stray leading LF/CR (e.g. CRLF from command line).
                        if (encodedPos == 0) {
                            continue;
                        }
                        printf("Received %d bytes of data, now decoding...\n", totalBytesTransferred);
                        finishTransfer();
                        return;
                    }
                    if (c == ' ' || c == '\t') {
                        continue;
                    }
                    if (encodedPos < WEB_SERIAL_BUFFER_SIZE) {
                        encodedBuffer[encodedPos++] = (char)c;
                        totalBytesTransferred++;
                    } else {
                        failTransfer("buffer_overflow", "Base64 upload exceeded 2 MiB transfer buffer");
                        return;
                    }
                }
                return;
            }

            if (++poll_counter >= POLL_INTERVAL) {
                poll_counter = 0;
                int c = getchar_timeout_us(0);
                if (c != PICO_ERROR_TIMEOUT) {
                    if (c == '\n' || c == '\r') {
                        if (commandBufferPos > 0) {
                            commandBuffer[commandBufferPos] = '\0';
                            commandBufferPos = 0;
                            processCommand(commandBuffer);
                        }
                    } else {
                        if (commandBufferPos < (int)sizeof(commandBuffer) - 1) {
                            commandBuffer[commandBufferPos++] = (char)c;
                        }
                    }
                }
            }
        }
        
    public:
        uint8_t* decodedBuffer = nullptr; // 2MB for decoded data (PSRAM)
        size_t decodedSize = 0;
        int originalSize = 0;

    private:
        PSRAM* psram;
        char commandBuffer[1024];
        int commandBufferPos = 0;
        bool transferMode = false;
        int currentTransferSize = 0;
        int totalBytesTransferred = 0;
        int sampleId = -1;
        char* encodedBuffer = nullptr; // 2MB for encoded data (PSRAM)
        size_t encodedPos = 0;
        AudioManager* audioManager = AudioManager::getInstance();

        void resetTransferState() {
            transferMode = false;
            currentTransferSize = 0;
            totalBytesTransferred = 0;
            sampleId = -1;
            originalSize = 0;
            commandBufferPos = 0;
            encodedPos = 0;
            encodedBuffer = nullptr;
            decodedBuffer = nullptr;
            onBinaryCallback = nullptr;
            onBinaryErrorCallback = nullptr;
            onBinaryCompleteCallback = nullptr;
        }

        bool allocateMemory() {
            volatile uint8_t* base = psram->alloc(WEB_SERIAL_BUFFER_SIZE);
            volatile uint8_t* dec = psram->alloc(WEB_SERIAL_BUFFER_SIZE);
            if (base == nullptr || dec == nullptr) {
                encodedBuffer = nullptr;
                decodedBuffer = nullptr;
                return false;
            }
            encodedBuffer = (char*)base;
            decodedBuffer = (uint8_t*)dec;
            return true;
        }

        void failTransfer(const char* code, const char* msg) {
            BinaryErrorCallback errCb = onBinaryErrorCallback;
            resetTransferState();
            audioManager->start();
            if (errCb) {
                errCb(code, msg);
            } else {
                printf("Error: %s (%s)\n", msg, code);
            }
        }

        void finishTransfer() {
            if (!encodedBuffer || !decodedBuffer) {
                failTransfer("out_of_memory", "Upload buffers not allocated");
                return;
            }
            decodedSize = base64_decode(encodedBuffer, encodedPos, decodedBuffer, WEB_SERIAL_BUFFER_SIZE);
            if (decodedSize < 4 || decodedSize < (size_t)originalSize + 4) {
                failTransfer("truncated_transfer", "Decoded upload shorter than expected payload + CRC32");
                return;
            }

            uint32_t receivedCrc =
                (uint32_t)decodedBuffer[0] |
                ((uint32_t)decodedBuffer[1] << 8) |
                ((uint32_t)decodedBuffer[2] << 16) |
                ((uint32_t)decodedBuffer[3] << 24);
            uint32_t calculatedCrc = 0xFFFFFFFF;
            size_t dataLength = (size_t)originalSize;
            calculatedCrc = crc32(calculatedCrc, decodedBuffer + 4, dataLength);
            calculatedCrc = ~calculatedCrc;

            if (calculatedCrc != receivedCrc) {
                printf("Checksum FAILED, received=0x%08x, calculated=0x%08x\n", receivedCrc, calculatedCrc);
                failTransfer("checksum_mismatch", "CRC32 checksum mismatch on uploaded payload");
                return;
            }

            BinaryCallback binCb = onBinaryCallback;
            BinaryCompleteCallback doneCb = onBinaryCompleteCallback;
            uint8_t* payload = decodedBuffer + 4;
            int payloadLen = (int)dataLength;

            if (binCb) {
                binCb(payload, payloadLen);
            }

            // Always reset transfer state and restart audio (reloads samples & FX).
            resetTransferState();
            audioManager->start();

            if (doneCb) {
                doneCb();
            }
        }

        void processCommand(const char* cmd) {
            if (onCommandCallback) {
                if(!onCommandCallback(cmd)) {
                    printf("Unknown command: %s\n", cmd);
                }
            } else {
                printf("Unknown command: %s\n", cmd);
            }
        }
};

WebSerial* WebSerial::instance = nullptr;
