#ifndef CLI_JSON_H
#define CLI_JSON_H

#include <string>

// The option table as the --help-json document, which a GUI reads to build its settings page.
std::string cliOptionsJson(const char* version);

#endif  // CLI_JSON_H
