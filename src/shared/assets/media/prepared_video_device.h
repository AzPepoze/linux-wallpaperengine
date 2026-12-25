#pragma once

#include <functional>
#include <string>

struct AVBufferRef;

// Opens the video driver on a worker thread when `is_needed` (run on that thread) says so.
void prepareVideoDevice(const std::string& drm_node, std::function<bool()> is_needed);

// Hands the prepared driver to the caller, waiting for it to finish opening. Null when there is none for `drm_node`.
AVBufferRef* takePreparedVideoDevice(const std::string& drm_node);

// Closes a prepared driver that no video took.
void releasePreparedVideoDevice();
