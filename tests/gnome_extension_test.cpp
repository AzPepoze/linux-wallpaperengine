#include "app/platform/gnome_extension.h"

#include <stdlib.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "test_util.h"

namespace fs = std::filesystem;

namespace {

void writeFile(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << text;
}

std::string readFile(const fs::path& path) {
    std::ifstream file(path);
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return text;
}

std::string metadataWithVersion(int version) {
    return "{\"uuid\": \"lwe-gnome@azpepoze\", \"version\": " + std::to_string(version) + "}";
}

// A bundled extension at the given version, with a marker in extension.js to tell copies apart.
void writeBundled(const fs::path& dir, int version) {
    writeFile(dir / "metadata.json", metadataWithVersion(version));
    writeFile(dir / "extension.js", "bundled " + std::to_string(version));
}

}  // namespace

int main() {
    const fs::path base = fs::temp_directory_path() / ("lwe-gnome-test-" + std::to_string(getpid()));
    const fs::path bundled = base / "bundled";
    const fs::path data_home = base / "data";
    const fs::path target = data_home / "gnome-shell" / "extensions" / "lwe-gnome@azpepoze";
    fs::remove_all(base);

    // No gnome-extensions on PATH, so the enable step fails and only logs.
    fs::create_directories(base / "empty-bin");
    setenv("PATH", (base / "empty-bin").c_str(), 1);
    setenv("LWE_GNOME_EXTENSION_DIR", bundled.c_str(), 1);
    setenv("XDG_DATA_HOME", data_home.c_str(), 1);
    setenv("XDG_CURRENT_DESKTOP", "KDE", 1);
    unsetenv("GNOME_DESKTOP_SESSION_ID");

    writeBundled(bundled, 2);

    ensureGnomeExtension(false);
    CHECK(!fs::exists(target));

    CHECK(ensureGnomeExtension(true));
    CHECK(fs::exists(target / "metadata.json"));
    CHECK(readFile(target / "extension.js") == "bundled 2");

    writeFile(target / "extension.js", "local edit");
    setenv("XDG_CURRENT_DESKTOP", "GNOME", 1);
    ensureGnomeExtension(false);
    CHECK(readFile(target / "extension.js") == "local edit");

    writeFile(target / "metadata.json", metadataWithVersion(1));
    ensureGnomeExtension(false);
    CHECK(readFile(target / "extension.js") == "bundled 2");
    CHECK(readFile(target / "metadata.json") == metadataWithVersion(2));

    writeFile(target / "extension.js", "forced edit");
    ensureGnomeExtension(true);
    CHECK(readFile(target / "extension.js") == "bundled 2");

    writeBundled(bundled, 2);
    writeFile(target / "metadata.json", metadataWithVersion(0));
    writeFile(target / "extension.js", "old");
    ensureGnomeExtension(false);
    CHECK(readFile(target / "extension.js") == "bundled 2");

    // A stand-in for gsettings that keeps each key in its own file.
    const fs::path command = base / "stub-bin" / "gsettings";
    const fs::path settings = base / "settings";
    const fs::path enabled = settings / "enabled-extensions";
    const fs::path disabled = settings / "disabled-extensions";
    writeFile(command, "#!/bin/sh\ncd '" + settings.string() +
                           "' || exit 1\n[ -f \"$3\" ] || exit 1\n"
                           "if [ \"$1\" = get ]; then read -r list < \"$3\"; echo \"$list\"; else echo \"$4\" > \"$3\"; fi\n");
    fs::permissions(command, fs::perms::owner_all);
    setenv("PATH", command.parent_path().c_str(), 1);

    writeFile(enabled, "@as []\n");
    writeFile(disabled, "['lwe-gnome@azpepoze']\n");
    CHECK(ensureGnomeExtension(true));
    CHECK(readFile(enabled) == "@as ['lwe-gnome@azpepoze']\n");
    CHECK(readFile(disabled) == "[]\n");

    writeFile(enabled, "['dock@one', 'tray@two']\n");
    writeFile(disabled, "['a@b', 'lwe-gnome@azpepoze', 'c@d']\n");
    ensureGnomeExtension(true);
    ensureGnomeExtension(true);
    CHECK(readFile(enabled) == "['dock@one', 'tray@two', 'lwe-gnome@azpepoze']\n");
    CHECK(readFile(disabled) == "['a@b', 'c@d']\n");

    writeFile(enabled, "['dock@one']\n");
    writeFile(disabled, "['a@b', 'lwe-gnome@azpepoze']\n");
    ensureGnomeExtension(true);
    CHECK(readFile(disabled) == "['a@b']\n");

    writeFile(enabled, "['dock@one']\n");
    fs::remove(disabled);
    ensureGnomeExtension(true);
    CHECK(readFile(enabled) == "['dock@one']\n");

    fs::remove_all(bundled);
    CHECK(!ensureGnomeExtension(true));

    fs::remove_all(base);
    return test::finish("gnome extension");
}
