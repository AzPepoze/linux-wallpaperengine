#include "app/control/control_client.h"

#include <cjson/cJSON.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "app/control/control_endpoint.h"

namespace {
void setError(std::string* error, const char* message) {
    if (error) *error = message;
}

// Returns the connected socket with the request already sent, or -1 with `error` set.
int connectAndSend(const std::string& key, const SwitchRequest& request, std::string* error) {
    const std::string path = controlSocketPath(key);
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) {
        setError(error, "invalid control path");
        return -1;
    }

    sockaddr_un addr = {};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        setError(error, "socket() failed");
        return -1;
    }

    if (::connect(fd, (sockaddr*)&addr, sizeof(addr)) != 0) {
        setError(error, std::strerror(errno));
        ::close(fd);
        return -1;
    }

    const std::string payload = encodeSwitchRequest(request);
    if (::send(fd, payload.data(), payload.size(), MSG_NOSIGNAL) < 0) {
        setError(error, "send failed");
        ::close(fd);
        return -1;
    }
    return fd;
}

// Waits up to timeout_ms for the reply; false when none arrives or the peer closes first.
bool readReply(int fd, int timeout_ms, std::string& reply) {
    pollfd pfd = {.fd = fd, .events = POLLIN, .revents = 0};
    if (::poll(&pfd, 1, timeout_ms) <= 0) return false;

    char buffer[4096];
    const ssize_t received = ::read(fd, buffer, sizeof(buffer));
    if (received <= 0) return false;
    reply.assign(buffer, (size_t)received);
    return true;
}

// A reply that is not a clear yes or no counts as unanswered.
ControlResult parseReply(const std::string& text, std::string* error) {
    cJSON* root = cJSON_Parse(text.c_str());
    if (!root) {
        setError(error, "invalid reply");
        return ControlResult::Unanswered;
    }

    ControlResult result = ControlResult::Unanswered;
    const cJSON* ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
    if (cJSON_IsBool(ok) && cJSON_IsTrue(ok)) {
        result = ControlResult::Accepted;
        if (error) error->clear();
    } else if (cJSON_IsBool(ok) && cJSON_IsFalse(ok)) {
        result = ControlResult::Rejected;
        const cJSON* reason = cJSON_GetObjectItemCaseSensitive(root, "error");
        setError(error,
                 cJSON_IsString(reason) && reason->valuestring ? reason->valuestring : "owner rejected the request");
    } else {
        setError(error, "reply has no ok field");
    }
    cJSON_Delete(root);
    return result;
}
}  // namespace

bool ControlClient::tryHandoff(const std::string& key, const SwitchRequest& request, std::string* error) {
    const int fd = connectAndSend(key, request, error);
    if (fd < 0) return false;

    // Read the ack only if already available; the owner drains its socket from the frame loop.
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    char reply[4096];
    const ssize_t received = ::read(fd, reply, sizeof(reply) - 1);
    ::close(fd);

    if (received > 0) {
        const std::string text(reply, (size_t)received);
        if (text.find("\"ok\":false") != std::string::npos) {
            setError(error, "owner rejected the request");
            return false;
        }
    }
    if (error) error->clear();
    return true;
}

ControlResult ControlClient::sendControl(const std::string& key, const SwitchRequest& request, int timeout_ms,
                                         std::string* error) {
    const int fd = connectAndSend(key, request, error);
    if (fd < 0) return ControlResult::NotRunning;

    std::string text;
    const bool answered = readReply(fd, timeout_ms, text);
    ::close(fd);
    if (!answered) {
        setError(error, "no reply from the running wallpaper");
        return ControlResult::Unanswered;
    }
    return parseReply(text, error);
}
