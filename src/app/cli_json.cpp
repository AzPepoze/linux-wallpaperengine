#include "app/cli_json.h"

#include <cjson/cJSON.h>

#include <cctype>
#include <string>
#include <vector>

namespace {
constexpr int kSchemaVersion = 1;
constexpr char kChoiceSeparator = '|';
constexpr char kSpellingPrefix = '-';

// ============================
// Helpers
// ============================

const char* kindName(cli_args::OptionKind kind) {
    switch (kind) {
        case cli_args::OptionKind::Flag:
            return "flag";
        case cli_args::OptionKind::String:
            return "string";
        case cli_args::OptionKind::Int:
            return "int";
        case cli_args::OptionKind::Real:
            return "real";
        case cli_args::OptionKind::Enum:
            return "enum";
        case cli_args::OptionKind::Repeat:
            return "repeat";
    }
    return "string";
}

// Group ids are the title in lowercase, e.g. "Graphics" -> "graphics".
std::string groupId(const char* title) {
    std::string id = title;
    for (char& letter : id) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return id;
}

// Rows a GUI can offer: visible in this build, not ignored, and a real option spelling.
bool listed(const cli_args::CliOption& option) {
    return cli_args::visible(option) && !option.ignored && option.names[0][0] == kSpellingPrefix;
}

std::vector<std::string> splitChoices(const std::string& text) {
    std::vector<std::string> choices;
    std::string current;
    for (char letter : text) {
        if (letter == kChoiceSeparator) {
            choices.push_back(current);
            current.clear();
        } else {
            current += letter;
        }
    }
    if (!current.empty()) choices.push_back(current);
    return choices;
}

std::string choicesText(const cli_args::CliOption& option) {
    if (option.choices_fn) return option.choices_fn();
    return option.choices ? option.choices : "";
}

cJSON* namesJson(const cli_args::CliOption& option) {
    cJSON* names = cJSON_CreateArray();
    for (int i = 0; option.names[i]; ++i) cJSON_AddItemToArray(names, cJSON_CreateString(option.names[i]));
    return names;
}

cJSON* choicesJson(const std::vector<std::string>& values) {
    cJSON* choices = cJSON_CreateArray();
    for (const std::string& choice : values) cJSON_AddItemToArray(choices, cJSON_CreateString(choice.c_str()));
    return choices;
}

std::string longName(const cli_args::CliOption& option) {
    for (int i = 0; option.names[i]; ++i)
        if (std::string(option.names[i]).rfind("--", 0) == 0) return option.names[i];
    return "";
}

// ============================
// Writer
// ============================

cJSON* optionJson(const cli_args::CliOption& option, const cli_args::DetectedChoices& detected) {
    cJSON* node = cJSON_CreateObject();
    cJSON_AddItemToObject(node, "names", namesJson(option));
    cJSON_AddStringToObject(node, "kind", kindName(option.kind));
    cJSON_AddStringToObject(node, "value", option.value ? option.value : "");
    cJSON_AddStringToObject(node, "default", option.def ? option.def : "");
    const std::vector<std::string> found = cli_args::detectedFor(detected, option);
    if (option.kind == cli_args::OptionKind::Enum)
        cJSON_AddItemToObject(node, "choices", choicesJson(splitChoices(choicesText(option))));
    else if (!found.empty())
        cJSON_AddItemToObject(node, "choices", choicesJson(found));
    cJSON_AddStringToObject(node, "description", option.description);
    cJSON_AddBoolToObject(node, "setting", option.page != cli_args::SettingsPage::Hidden);
    cJSON_AddBoolToObject(node, "live", option.page == cli_args::SettingsPage::ShownLive);
    return node;
}

// Null when no row of the group is listed, so the group is left out.
cJSON* groupJson(const cli_args::CliGroupDef& group, const cli_args::DetectedChoices& detected) {
    cJSON* options = cJSON_CreateArray();
    for (const cli_args::CliOption* option = group.options; option->names[0]; ++option)
        if (listed(*option)) cJSON_AddItemToArray(options, optionJson(*option, detected));
    if (cJSON_GetArraySize(options) == 0) {
        cJSON_Delete(options);
        return nullptr;
    }
    cJSON* node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "id", groupId(group.title).c_str());
    cJSON_AddStringToObject(node, "title", group.title);
    cJSON_AddItemToObject(node, "options", options);
    return node;
}

cJSON* settingsGroupJson(const cli_args::SettingsGroupDef& group) {
    cJSON* node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "section", cli_args::settingsSectionId(group.section));
    cJSON_AddStringToObject(node, "heading", group.heading);
    cJSON* options = cJSON_AddArrayToObject(node, "options");
    for (const char* const* key = group.keys; *key; ++key)
        cJSON_AddItemToArray(options, cJSON_CreateString(longName(*cli_args::optionForKey(*key)).c_str()));
    return node;
}

}  // namespace

std::string cliOptionsJson(const char* version, const cli_args::DetectedChoices& detected) {
    cJSON* root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "schema", kSchemaVersion);
    cJSON_AddStringToObject(root, "version", version);
    cJSON* groups = cJSON_AddArrayToObject(root, "groups");
    const cli_args::CliGroupDef* table = cli_args::cliGroups();
    for (size_t g = 0; g < static_cast<size_t>(cli_args::CliGroup::Count); ++g) {
        cJSON* group = groupJson(table[g], detected);
        if (group) cJSON_AddItemToArray(groups, group);
    }
    cJSON* settings = cJSON_AddArrayToObject(root, "settings");
    const cli_args::SettingsGroupDef* layout = cli_args::settingsGroups();
    for (size_t g = 0; g < cli_args::settingsGroupCount(); ++g)
        cJSON_AddItemToArray(settings, settingsGroupJson(layout[g]));
    char* printed = cJSON_Print(root);
    const std::string text = printed;
    cJSON_free(printed);
    cJSON_Delete(root);
    return text;
}
