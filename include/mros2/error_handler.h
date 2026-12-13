// mros2 error handling
// Centralized error handling for fatal errors in embedded systems

#ifndef MROS2_ERROR_HANDLER_H
#define MROS2_ERROR_HANDLER_H

#include <cstdio>
#include <cstdlib>

#ifdef ESP_PLATFORM
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

namespace mros2 {

enum class ErrorCode {
    NODE_CREATION_FAILED = 1,
    INVALID_QOS_PROFILE = 2,
    WRITER_CREATION_FAILED = 3,
    READER_CREATION_FAILED = 4,
    TRANSPORT_ERROR = 5,
    RESOURCE_EXHAUSTED = 6,
    // A message serialized to more bytes than its calcTotalSize().
    INVALID_MESSAGE_SIZE = 7
};

// Fatal error handler for unrecoverable errors. Logs the error, then restarts
// the board (ESP-IDF) or exits (other platforms, unit tests).
// cppcheck-suppress [noreturn]
[[noreturn]] inline void handle_fatal_error(ErrorCode code, const char* context) {
    printf("\n=== FATAL ERROR ===\n");
    printf("Code: %d\n", static_cast<int>(code));
    printf("Context: %s\n", context);

#ifdef ESP_PLATFORM
    printf("System will restart in 3 seconds...\n");
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_restart();
#else
    printf("Exiting.\n");
    exit(static_cast<int>(code));
#endif
}

} // namespace mros2

#endif // MROS2_ERROR_HANDLER_H
