#include "app/control/control_command.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/control/control_endpoint.h"
#include "app/control/control_protocol.h"
#include "test_util.h"

namespace {
constexpr int kPollMs = 20;
constexpr int kSilentHoldMs = 700;  // longer than the 500 ms reply wait, so the client sees no reply
constexpr int kExitOk = 0;
constexpr int kExitFailure = 1;

enum class Reply { Accept, Reject, Silent };

// A stand-in for a running wallpaper: listens on the control socket of one key and answers.
class FakeOwner {
   public:
    FakeOwner(const std::string& key, Reply reply) : key_(key), reply_(reply) {
        std::filesystem::create_directories(controlSocketDir());
        const std::string path = controlSocketPath(key);
        sockaddr_un addr = {};
        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
        listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (listen_fd_ < 0) return;
        ::unlink(path.c_str());
        if (::bind(listen_fd_, (sockaddr*)&addr, sizeof(addr)) != 0 || ::listen(listen_fd_, 8) != 0) {
            ::close(listen_fd_);
            listen_fd_ = -1;
            return;
        }
        worker_ = std::thread([this] { serve(); });
    }

    ~FakeOwner() {
        stop_ = true;
        if (worker_.joinable()) worker_.join();
        if (listen_fd_ >= 0) ::close(listen_fd_);
        ::unlink(controlSocketPath(key_).c_str());
    }

    int requests() const {
        return requests_;
    }

    SwitchRequest lastRequest() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return last_;
    }

   private:
    void serve() {
        while (!stop_) {
            pollfd pfd = {.fd = listen_fd_, .events = POLLIN, .revents = 0};
            if (::poll(&pfd, 1, kPollMs) <= 0) continue;
            const int client = ::accept(listen_fd_, nullptr, nullptr);
            if (client < 0) continue;
            handle(client);
            ::close(client);
        }
    }

    void handle(int client) {
        char buffer[4096];
        const ssize_t received = ::read(client, buffer, sizeof(buffer) - 1);
        if (received <= 0) return;
        std::string error;
        SwitchRequest request;
        if (decodeSwitchRequest(std::string(buffer, (size_t)received), request, error)) {
            std::lock_guard<std::mutex> lock(mutex_);
            last_ = request;
            ++requests_;
        }
        if (reply_ == Reply::Silent) {
            usleep(kSilentHoldMs * 1000);
            return;
        }
        const std::string text = reply_ == Reply::Accept ? encodeReply(true) : encodeReply(false, "busy with a test");
        (void)::send(client, text.data(), text.size(), MSG_NOSIGNAL);
    }

    std::string key_;
    Reply reply_;
    int listen_fd_ = -1;
    std::atomic<bool> stop_{false};
    std::atomic<int> requests_{0};
    mutable std::mutex mutex_;
    SwitchRequest last_;
    std::thread worker_;
};

// Leaves a socket file that no process listens on, as a crashed wallpaper would.
void leaveDeadSocket(const std::string& key) {
    std::filesystem::create_directories(controlSocketDir());
    const std::string path = controlSocketPath(key);
    sockaddr_un addr = {};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    ::bind(fd, (sockaddr*)&addr, sizeof(addr));
    ::close(fd);
}

// Points XDG_RUNTIME_DIR at a private folder for the whole run.
class PrivateRuntimeDir {
   public:
    PrivateRuntimeDir() {
        const auto stamp = std::to_string(::getpid());
        dir_ = std::filesystem::temp_directory_path() / ("lwe-control-command-test-" + stamp);
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
        setenv("XDG_RUNTIME_DIR", dir_.c_str(), 1);
    }

    ~PrivateRuntimeDir() {
        std::filesystem::remove_all(dir_);
        unsetenv("XDG_RUNTIME_DIR");
    }

   private:
    std::filesystem::path dir_;
};

control_command::Options pauseOptions() {
    control_command::Options options;
    options.pause = true;
    return options;
}

control_command::Options resumeOptions() {
    control_command::Options options;
    options.resume = true;
    return options;
}

void checkSingleTarget() {
    {
        FakeOwner owner("DP-1", Reply::Accept);
        CHECK(control_command::run(pauseOptions()) == kExitOk);
        CHECK(owner.requests() == 1);
        CHECK(owner.lastRequest().has_paused && owner.lastRequest().paused);
        CHECK(owner.lastRequest().path.empty());
    }
    {
        FakeOwner owner("DP-1", Reply::Accept);
        CHECK(control_command::run(resumeOptions()) == kExitOk);
        CHECK(owner.requests() == 1);
        CHECK(owner.lastRequest().has_paused && !owner.lastRequest().paused);
    }
    {
        FakeOwner owner("DP-1", Reply::Reject);
        CHECK(control_command::run(pauseOptions()) == kExitFailure);
    }
    {
        FakeOwner owner("DP-1", Reply::Silent);
        CHECK(control_command::run(pauseOptions()) == kExitOk);
    }
}

void checkNothingRunning() {
    CHECK(control_command::run(pauseOptions()) == kExitFailure);

    leaveDeadSocket("DP-2");
    CHECK(control_command::run(pauseOptions()) == kExitFailure);
    std::filesystem::remove(controlSocketPath("DP-2"));
}

void checkTwoTargets() {
    FakeOwner accepted("DP-1", Reply::Accept);
    FakeOwner rejected("DP-2", Reply::Reject);
    CHECK(control_command::run(pauseOptions()) == kExitOk);
    CHECK(accepted.requests() == 1);
    CHECK(rejected.requests() == 1);
}

void checkOutputFilter() {
    FakeOwner first("DP-1", Reply::Accept);
    FakeOwner second("DP-2", Reply::Accept);
    control_command::Options options = pauseOptions();
    options.screen_root = "DP-2";
    CHECK(control_command::run(options) == kExitOk);
    CHECK(first.requests() == 0);
    CHECK(second.requests() == 1);

    options.screen_root = "DP-9";
    CHECK(control_command::run(options) == kExitFailure);
}

void checkBothFlags() {
    FakeOwner owner("DP-1", Reply::Accept);
    control_command::Options options = pauseOptions();
    options.resume = true;
    CHECK(control_command::run(options) == kExitFailure);
    CHECK(owner.requests() == 0);
}

void checkToggleIgnoresWallpaperPath() {
    FakeOwner owner("DP-1", Reply::Accept);
    control_command::Options options;
    options.toggle_debug_ui = true;
    options.has_wallpaper = true;
    CHECK(control_command::run(options) == kExitOk);
    CHECK(owner.requests() == 1);
    CHECK(owner.lastRequest().toggle_debug_ui);
    CHECK(owner.lastRequest().path.empty());
}

void checkRequested() {
    CHECK(!control_command::requested(control_command::Options{}));
    CHECK(control_command::requested(pauseOptions()));
    CHECK(control_command::requested(resumeOptions()));
}
}  // namespace

int main() {
    PrivateRuntimeDir runtime_dir;
    checkRequested();
    checkNothingRunning();
    checkSingleTarget();
    checkTwoTargets();
    checkOutputFilter();
    checkBothFlags();
    checkToggleIgnoresWallpaperPath();
    return test::finish("control command checks");
}
