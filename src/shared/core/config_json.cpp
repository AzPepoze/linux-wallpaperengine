#include "config_json.h"

#include <string.h>

#include <set>

#include "logger.h"

namespace json_config {
namespace {

// How much of the text after a JSON syntax error is quoted in the warning.
constexpr size_t kErrorContextChars = 40;
constexpr const char* kEndOfFileNear = "end of file";

std::string nearText(const char* error) {
    if (!error || *error == '\0') return kEndOfFileNear;
    return std::string(error, strnlen(error, kErrorContextChars));
}

}  // namespace

cJSON* parse(const char* text, const std::string& path) {
    cJSON* json = cJSON_Parse(text);
    if (json) return json;
    static std::set<std::string> warned;
    if (warned.insert(path).second) {
        LOG_W("Ignoring %s: not valid JSON near: %s", path.c_str(), nearText(cJSON_GetErrorPtr()).c_str());
    }
    return nullptr;
}

}  // namespace json_config
