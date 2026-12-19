#include "shared/core/user_message.h"

#include <stdlib.h>

namespace {
constexpr const char* kSectionIndent = "\n  ";
constexpr const char* kItemIndent = "\n    ";
}  // namespace

std::string userMessage(const std::string& title, const std::string& fixIntro, const std::vector<std::string>& fixes,
                        const std::string& listTitle, const std::vector<std::string>& items) {
    std::string message = title;
    if (!fixIntro.empty()) {
        message += kSectionIndent + fixIntro;
        for (const std::string& fix : fixes) message += kItemIndent + fix;
    }
    if (!listTitle.empty() && !items.empty()) {
        message += kSectionIndent + listTitle;
        for (const std::string& item : items) message += kItemIndent + item;
    }
    return message;
}

std::string displayPath(const std::string& path) {
    const char* home = getenv("HOME");
    if (!home || !home[0]) return path;
    const std::string home_str = home;
    if (path == home_str) return "~";
    if (path.compare(0, home_str.size() + 1, home_str + "/") == 0) return "~" + path.substr(home_str.size());
    return path;
}

std::vector<std::string> displayPaths(const std::vector<std::string>& paths) {
    std::vector<std::string> shown;
    shown.reserve(paths.size());
    for (const std::string& path : paths) shown.push_back(displayPath(path));
    return shown;
}
