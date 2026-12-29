#include "app/control/control_command.h"

#include <stdio.h>
#include <stdlib.h>

#include <string>
#include <vector>

#include "app/control/control_client.h"
#include "app/control/control_endpoint.h"
#include "shared/core/logger.h"

namespace control_command {
namespace {
constexpr int kReplyTimeoutMs = 500;

// ============================
// Types
// ============================
struct Tally {
    int accepted = 0;
    int unanswered = 0;
    int rejected = 0;
    int running = 0;
};

// ============================
// Request
// ============================
SwitchRequest buildRequest(const Options& options) {
    SwitchRequest request;
    if (options.toggle_debug_ui) request.toggle_debug_ui = true;
    if (options.pause || options.resume) {
        request.paused = options.pause;
        request.has_paused = true;
    }
    return request;
}

// ============================
// Main logic
// ============================
void sendToKey(const std::string& key, const SwitchRequest& request, Tally& tally) {
    std::string error;
    const ControlResult result = ControlClient::sendControl(key, request, kReplyTimeoutMs, &error);
    switch (result) {
        case ControlResult::NotRunning:
            return;
        case ControlResult::Accepted:
            ++tally.accepted;
            break;
        case ControlResult::Unanswered:
            ++tally.unanswered;
            break;
        case ControlResult::Rejected:
            ++tally.rejected;
            fprintf(stderr, "%s: %s\n", key.c_str(), error.c_str());
            break;
    }
    ++tally.running;
}

int exitCodeFor(const Tally& tally, const std::string& screen_root) {
    if (tally.accepted > 0 || tally.unanswered > 0) return EXIT_SUCCESS;
    if (tally.running == 0) {
        const std::string on = screen_root.empty() ? "" : " on " + screen_root;
        fprintf(stderr, "no running wallpaper%s\n", on.c_str());
    }
    return EXIT_FAILURE;
}
}  // namespace

bool requested(const Options& options) {
    return options.pause || options.resume || options.toggle_debug_ui;
}

int run(const Options& options) {
    if (options.pause && options.resume) {
        fprintf(stderr, "error: --pause and --resume cannot be used together\n");
        return EXIT_FAILURE;
    }
    if (options.has_wallpaper)
        LOG_TAG_W("CONTROL", "ignoring the wallpaper path: --pause, --resume and --debug-toggle-ui never start one");

    const SwitchRequest request = buildRequest(options);
    Tally tally;
    for (const std::string& key : controlTargets(options.screen_root)) sendToKey(key, request, tally);
    return exitCodeFor(tally, options.screen_root);
}

}  // namespace control_command
