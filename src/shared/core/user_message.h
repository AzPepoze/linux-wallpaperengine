#ifndef USER_MESSAGE_H
#define USER_MESSAGE_H

#include <string>
#include <vector>

// List title for the places a missing file was looked for.
constexpr const char* kSearchedTitle = "Searched:";

// Lays out a user-facing error or warning: a title, an optional fix section and an optional list.
// The fix section shows only when fixIntro is set; the list shows only when listTitle and items are set.
std::string userMessage(const std::string& title, const std::string& fixIntro, const std::vector<std::string>& fixes,
                        const std::string& listTitle, const std::vector<std::string>& items);

// Shows the $HOME prefix of a path as ~.
std::string displayPath(const std::string& path);
std::vector<std::string> displayPaths(const std::vector<std::string>& paths);

#endif  // USER_MESSAGE_H
