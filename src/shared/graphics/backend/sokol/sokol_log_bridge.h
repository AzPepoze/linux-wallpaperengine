#ifndef SOKOL_LOG_BRIDGE_H
#define SOKOL_LOG_BRIDGE_H

#include <stdint.h>

// Logger callback for every sokol desc (sg, sapp, simgui); routes sokol messages into the project logger.
void sokolLogBridge(const char* tag, uint32_t log_level, uint32_t log_item, const char* message, uint32_t line_nr,
                    const char* filename, void* user_data);

#endif  // SOKOL_LOG_BRIDGE_H
