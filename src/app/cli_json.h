#ifndef CLI_JSON_H
#define CLI_JSON_H

#include <string>

#include "app/cli_args.h"

// The option table as the --help-json document, which a GUI reads to build its settings page.
// Detected values become the choices of their option.
std::string cliOptionsJson(const char* version, const cli_args::DetectedChoices& detected = {});

#endif  // CLI_JSON_H
