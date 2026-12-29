#ifndef CLI_JSON_H
#define CLI_JSON_H

#include <string>

#include "app/cli_args.h"

std::string cliOptionsJson(const char* version, const cli_args::DetectedChoices& detected = {});

#endif  // CLI_JSON_H
