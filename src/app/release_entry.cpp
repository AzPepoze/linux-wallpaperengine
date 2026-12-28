#include "app/platform/headless/headless_runner.h"
#include "sokol_app.h"

extern "C" sapp_desc lwe_app_descriptor(int argc, char* argv[]);
extern "C" bool lwe_headless_requested();

int main(int argc, char* argv[]) {
    const sapp_desc desc = lwe_app_descriptor(argc, argv);
    if (lwe_headless_requested()) return headless::run(desc);
    sapp_run(&desc);
    return 0;
}
