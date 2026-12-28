#include <unistd.h>

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "app/control/control_client.h"
#include "app/control/control_server.h"
#include "test_util.h"

namespace {
// Polls a server on a worker thread so sendControl can wait for its reply on this thread.
class Responder {
   public:
    explicit Responder(ControlServer& server) : server_(server) {}

    void start() {
        worker_ = std::thread([this] {
            while (!stop_) {
                server_.poll(received_);
                usleep(1000);
            }
        });
    }

    void finish() {
        stop_ = true;
        if (worker_.joinable()) worker_.join();
    }

    const std::vector<SwitchRequest>& received() const {
        return received_;
    }

   private:
    ControlServer& server_;
    std::atomic<bool> stop_{false};
    std::vector<SwitchRequest> received_;
    std::thread worker_;
};

void checkHandoff(const std::string& key) {
    ControlServer server;
    CHECK(server.bind(key));

    std::vector<SwitchRequest> pending;
    server.poll(pending);
    CHECK(pending.empty());

    SwitchRequest request;
    request.path = "/wp/test";
    request.transition = 21;
    CHECK(ControlClient::tryHandoff(key, request));

    server.poll(pending);
    CHECK(pending.size() == 1);
    CHECK(pending[0].path == "/wp/test");
    CHECK(pending[0].transition == 21);

    ControlServer duplicate;
    CHECK(!duplicate.bind(key));

    server.close();
    CHECK(!ControlClient::tryHandoff(key, request));
}

void checkSendControlResults(const std::string& key) {
    SwitchRequest request;
    request.path = "/wp/send";
    std::string error;

    CHECK(ControlClient::sendControl(key + "-absent", request, 500, &error) == ControlResult::NotRunning);
    CHECK(!error.empty());

    {
        ControlServer server;
        CHECK(server.bind(key + "-accept"));
        Responder responder(server);
        responder.start();
        std::string accepted_error = "unset";
        CHECK(ControlClient::sendControl(key + "-accept", request, 2000, &accepted_error) == ControlResult::Accepted);
        CHECK(accepted_error.empty());
        responder.finish();
        CHECK(responder.received().size() == 1);
        server.close();
    }

    {
        ControlServer server;
        CHECK(server.bind(key + "-reject"));
        Responder responder(server);
        responder.start();
        SwitchRequest empty_request;
        std::string reject_error;
        CHECK(ControlClient::sendControl(key + "-reject", empty_request, 2000, &reject_error) ==
              ControlResult::Rejected);
        CHECK(reject_error == "missing path");
        responder.finish();
        CHECK(responder.received().empty());
        server.close();
    }

    {
        ControlServer server;
        CHECK(server.bind(key + "-quiet"));
        std::string quiet_error;
        CHECK(ControlClient::sendControl(key + "-quiet", request, 100, &quiet_error) == ControlResult::Unanswered);
        CHECK(!quiet_error.empty());
        server.close();
    }
}

void checkDebugRefused(const std::string& key) {
    ControlServer server;
    CHECK(server.bind(key));
    server.setDebugAllowed(false);
    Responder responder(server);
    responder.start();

    SwitchRequest toggle;
    toggle.path = "/wp/debug";
    toggle.toggle_debug_ui = true;
    std::string error;
    CHECK(ControlClient::sendControl(key, toggle, 2000, &error) == ControlResult::Rejected);
    CHECK(error == "this wallpaper was started without --debug");
    responder.finish();
    CHECK(responder.received().empty());
    server.close();
}
}  // namespace

int main() {
    char runtime_template[] = "/tmp/lwe-socket-test-XXXXXX";
    const char* runtime_dir = mkdtemp(runtime_template);
    CHECK(runtime_dir != nullptr);
    if (!runtime_dir) return test::finish("control socket checks");
    setenv("XDG_RUNTIME_DIR", runtime_dir, 1);

    const std::string key = "unittest-" + std::to_string((long)getpid());
    checkHandoff(key);
    checkSendControlResults(key);
    checkDebugRefused(key + "-debug");

    std::filesystem::remove_all(runtime_dir);
    unsetenv("XDG_RUNTIME_DIR");
    return test::finish("control socket checks");
}
