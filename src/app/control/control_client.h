#ifndef CONTROL_CLIENT_H
#define CONTROL_CLIENT_H

#include <string>

#include "app/control/control_protocol.h"

enum class ControlResult { Accepted, Rejected, Unanswered, NotRunning };

class ControlClient {
   public:
    // Returns true only when a live instance accepted the request.
    static bool tryHandoff(const std::string& key, const SwitchRequest& request, std::string* error = nullptr);
    // Waits up to timeout_ms for the owner's reply; `error` gets the reason on Rejected.
    static ControlResult sendControl(const std::string& key, const SwitchRequest& request, int timeout_ms,
                                     std::string* error);
};

#endif  // CONTROL_CLIENT_H
