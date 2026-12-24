#ifndef CONFIG_JSON_H
#define CONFIG_JSON_H

#include <cjson/cJSON.h>

#include <string>

// Parses a config file's text; returns nullptr and warns once per path when it is malformed.
namespace json_config {

cJSON* parse(const char* text, const std::string& path);

}  // namespace json_config

#endif  // CONFIG_JSON_H
