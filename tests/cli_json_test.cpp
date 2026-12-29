#include "app/cli_json.h"

#include <cjson/cJSON.h>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "shared/core/build_config.h"
#include "test_util.h"

namespace {
std::map<std::string, const cJSON*> optionsByName(const cJSON* root) {
    std::map<std::string, const cJSON*> rows;
    const cJSON* groups = cJSON_GetObjectItemCaseSensitive(root, "groups");
    for (const cJSON* group = groups ? groups->child : nullptr; group; group = group->next) {
        const cJSON* options = cJSON_GetObjectItemCaseSensitive(group, "options");
        for (const cJSON* option = options ? options->child : nullptr; option; option = option->next) {
            const cJSON* names = cJSON_GetObjectItemCaseSensitive(option, "names");
            rows[cJSON_GetArrayItem(names, 0)->valuestring] = option;
        }
    }
    return rows;
}

std::set<std::string> namesWhere(const cJSON* root, const char* field) {
    std::set<std::string> names;
    for (const auto& [name, row] : optionsByName(root))
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(row, field))) names.insert(name);
    return names;
}

std::vector<std::string> stringsOf(const cJSON* array) {
    std::vector<std::string> values;
    for (const cJSON* item = array ? array->child : nullptr; item; item = item->next)
        values.push_back(item->valuestring);
    return values;
}

std::string textOf(const cJSON* row, const char* field) {
    return cJSON_GetObjectItemCaseSensitive(row, field)->valuestring;
}
}  // namespace

int main() {
    cJSON* root = cJSON_Parse(cliOptionsJson("test-version").c_str());
    CHECK(root != nullptr);
    if (!root) return test::finish("cli json checks");

    CHECK(cJSON_GetObjectItemCaseSensitive(root, "schema")->valuedouble == 1);
    CHECK(textOf(root, "version") == "test-version");

    const auto rows = optionsByName(root);

    {
        const cJSON* scaling = rows.at("--scaling");
        CHECK(textOf(scaling, "kind") == "enum");
        CHECK(textOf(scaling, "value") == "<default|fit|fill|stretch>");
        CHECK(textOf(scaling, "default").empty());
        CHECK((stringsOf(cJSON_GetObjectItemCaseSensitive(scaling, "choices")) ==
               std::vector<std::string>{"default", "fit", "fill", "stretch"}));
        CHECK(textOf(scaling, "description") == "fill crops to cover, fit letterboxes");
        CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(scaling, "setting")));
        CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(scaling, "live")));
        CHECK(cJSON_GetObjectItemCaseSensitive(scaling, "names")->child->valuestring == std::string("--scaling"));
    }

    {
        const cJSON* resolution = rows.at("--resolution");
        CHECK(textOf(resolution, "kind") == "string");
        CHECK((stringsOf(cJSON_GetObjectItemCaseSensitive(resolution, "choices")) ==
               std::vector<std::string>{"auto", "native"}));
        CHECK(namesWhere(root, "custom") == std::set<std::string>{"--resolution"});
    }

    {
        CHECK(cJSON_GetObjectItemCaseSensitive(rows.at("--gpu"), "choices") == nullptr);
        cJSON* detected_root = cJSON_Parse(cliOptionsJson("test-version", {{"gpu", {"Card A", "Card B"}}}).c_str());
        const auto detected_rows = optionsByName(detected_root);
        const cJSON* gpu = detected_rows.at("--gpu");
        CHECK(textOf(gpu, "kind") == "string");
        CHECK((stringsOf(cJSON_GetObjectItemCaseSensitive(gpu, "choices")) ==
               std::vector<std::string>{"Card A", "Card B"}));
        cJSON_Delete(detected_root);
    }

    {
        const cJSON* transition = rows.at("--transition");
        CHECK(textOf(transition, "kind") == "enum");
        const std::vector<std::string> choices = stringsOf(cJSON_GetObjectItemCaseSensitive(transition, "choices"));
        CHECK(choices.size() == 29);
        CHECK(choices.size() >= 3 && choices[0] == "none" && choices[1] == "random" && choices[2] == "fade");
    }

    {
        const cJSON* mode = rows.at("--transition-mode");
        CHECK(textOf(mode, "default") == "freeze");
        CHECK((stringsOf(cJSON_GetObjectItemCaseSensitive(mode, "choices")) ==
               std::vector<std::string>{"freeze", "continue"}));
        CHECK(textOf(rows.at("--transition-duration"), "default") == "1000");
    }

    {
        CHECK(textOf(rows.at("--help-json"), "kind") == "flag");
        CHECK(rows.count("--noautomute") == 0);
        CHECK(rows.count("--bg") == 0);
    }

    CHECK((rows.count("--sandbox") == 1) == (DEBUG_BUILD != 0));

    CHECK(rows.count("<wallpaper>") == 0);

    {
        const std::set<std::string> setting = namesWhere(root, "setting");
        const std::set<std::string> live = namesWhere(root, "live");
        CHECK(setting.count("--list-gpus") == 0);
        CHECK(setting.count("--gpu") == 1 && live.count("--gpu") == 0);
        CHECK(setting.count("--volume") == 1 && live.count("--volume") == 1);
        CHECK(std::includes(setting.begin(), setting.end(), live.begin(), live.end()));
    }

    {
        std::set<std::string> ids;
        const cJSON* groups = cJSON_GetObjectItemCaseSensitive(root, "groups");
        for (const cJSON* group = groups->child; group; group = group->next) ids.insert(textOf(group, "id"));
        CHECK(ids.count("graphics") == 1);
        CHECK(ids.count("compatibility") == 0);
        CHECK(ids.count("diagnostics") == 1);
    }

    {
        const cJSON* settings = cJSON_GetObjectItemCaseSensitive(root, "settings");
        std::vector<std::string> ordered;
        for (const cJSON* group = settings->child; group; group = group->next)
            for (const std::string& name : stringsOf(cJSON_GetObjectItemCaseSensitive(group, "options")))
                ordered.push_back(name);
        const std::set<std::string> listed(ordered.begin(), ordered.end());
        CHECK(listed.size() == ordered.size());

        std::set<std::string> flagged;
        for (const auto& [name, row] : rows)
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(row, "setting")))
                for (const std::string& spelling : stringsOf(cJSON_GetObjectItemCaseSensitive(row, "names")))
                    if (spelling.rfind("--", 0) == 0) {
                        flagged.insert(spelling);
                        break;
                    }
        CHECK(listed == flagged);

        const cJSON* first = settings->child;
        CHECK(textOf(first, "section") == "general");
        CHECK(textOf(first, "heading") == "Picture");
        CHECK(stringsOf(cJSON_GetObjectItemCaseSensitive(first, "options")).front() == "--fps");
    }

    cJSON_Delete(root);
    return test::finish("cli json checks");
}
