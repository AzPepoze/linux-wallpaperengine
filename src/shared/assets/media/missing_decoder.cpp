#include "missing_decoder.h"

#include "shared/core/user_message.h"

std::string missingDecoderMessage(const char* path, AVCodecID codec, bool audio) {
    const std::string file = displayPath(path);
    const std::string subject = audio ? "the audio of " + file : file;
    return "Cannot play " + subject + ": the installed FFmpeg has no " + avcodec_get_name(codec) + " decoder.";
}
