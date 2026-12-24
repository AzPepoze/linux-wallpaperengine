#include "wallpaper/web/web_renderer_process.h"

#include <fcntl.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <future>

#include "shared/core/logger.h"
#include "shared/core/user_message.h"
#include "wallpaper/web/web_renderer_shared.h"

extern char** environ;

namespace {
constexpr const char* kRendererName = "linux-wallpaperengine-webrender";
constexpr const char* kMissingHelperTitle =
    "Web wallpapers are unavailable: linux-wallpaperengine-webrender was not found next to linux-wallpaperengine.";
constexpr const char* kMissingHelperFix = "Reinstall, or set LWE_WEB_RENDERER to its path.";
constexpr const char* kMissingQtTitle = "Web wallpapers are unavailable: Qt6 WebEngine is not installed.";
constexpr const char* kMissingQtFix = "Install Qt6 WebEngine to play web wallpapers.";

// Runs `<renderer> --probe` with its output discarded; the helper exits 0 only after its Qt libraries loaded.
bool helperStarts(const std::string& renderer) {
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    char* argv[] = {const_cast<char*>(renderer.c_str()), const_cast<char*>(web_renderer::kProbeArgument), nullptr};
    pid_t child = -1;
    const int spawn_result = posix_spawn(&child, renderer.c_str(), &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (spawn_result != 0) return false;

    int status = 0;
    if (waitpid(child, &status, 0) != child) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// The check itself: a missing helper and a helper that cannot load Qt are different problems.
std::string runProbe() {
    const std::string renderer = web_renderer::rendererPath();
    std::string problem;
    if (access(renderer.c_str(), F_OK) != 0)
        problem = userMessage(kMissingHelperTitle, kMissingHelperFix, {}, "", {});
    else if (!helperStarts(renderer))
        problem = userMessage(kMissingQtTitle, kMissingQtFix, {}, "", {});
    if (!problem.empty()) LOG_W("%s", problem.c_str());
    return problem;
}

// The first call starts runProbe on a worker thread, so startup does not wait for it.
std::shared_future<std::string>& probeResult() {
    static std::shared_future<std::string> result = std::async(std::launch::async, runProbe).share();
    return result;
}
}  // namespace

namespace web_renderer {

std::string rendererPath() {
    const char* override_path = getenv("LWE_WEB_RENDERER");
    if (override_path && override_path[0] != '\0') return override_path;

    char exe[1024];
    const ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (len <= 0) return kRendererName;
    exe[len] = '\0';
    char* slash = strrchr(exe, '/');
    if (!slash) return kRendererName;
    *slash = '\0';
    return std::string(exe) + "/" + kRendererName;
}

void startProbe() {
    probeResult();
}

const std::string& probeProblem() {
    return probeResult().get();
}

std::string describeExit(int status) {
    if (WIFEXITED(status)) return "exit code " + std::to_string(WEXITSTATUS(status));
    if (WIFSIGNALED(status)) {
        const int signal = WTERMSIG(status);
        return "killed by signal " + std::to_string(signal) + " (" + strsignal(signal) + ")";
    }
    return "status " + std::to_string(status);
}

}  // namespace web_renderer
