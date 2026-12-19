#ifndef WEB_RENDERER_PROCESS_H
#define WEB_RENDERER_PROCESS_H

#include <string>

// The out-of-process web renderer helper: where it lives, whether it starts, and how its exits read.
namespace web_renderer {

// LWE_WEB_RENDERER when set, else linux-wallpaperengine-webrender next to this executable, else the bare name.
std::string rendererPath();

// Starts the startup check in the background; it logs a WARN when web wallpapers cannot run.
void startProbe();

// Waits for the startup check. Empty when web wallpapers can run; otherwise the reason, which is also the ERROR text.
const std::string& probeProblem();

// Reads a waitpid status as "exit code N" or "killed by signal N (name)".
std::string describeExit(int status);

}  // namespace web_renderer

#endif  // WEB_RENDERER_PROCESS_H
