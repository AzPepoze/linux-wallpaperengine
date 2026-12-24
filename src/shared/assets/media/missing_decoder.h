#pragma once

#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
}

// The error for a video or audio track the installed FFmpeg has no decoder for.
std::string missingDecoderMessage(const char* path, AVCodecID codec, bool audio);
