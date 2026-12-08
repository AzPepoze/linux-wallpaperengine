#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "shared/assets/providers/asset_provider.h"
#include "shared/core/vfs.h"
#include "test_util.h"

namespace {

void writeFile(const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path);
    out << "x";
}

void writeU32(std::ofstream& out, uint32_t value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

struct PkgFile {
    std::string name;
    std::string contents;
};

// Same PKGV0001 layout vfs_package_test.cpp writes.
std::filesystem::path writePackage(const std::filesystem::path& dir, const std::vector<PkgFile>& files,
                                   const char* filename = "scene.pkg") {
    const auto path = dir / filename;
    std::ofstream out(path, std::ios::binary);
    out.write("PKGV0001", 8);
    writeU32(out, static_cast<uint32_t>(files.size()));
    uint32_t offset = 0;
    for (const auto& file : files) {
        writeU32(out, static_cast<uint32_t>(file.name.size()));
        out.write(file.name.data(), static_cast<std::streamsize>(file.name.size()));
        writeU32(out, offset);
        writeU32(out, static_cast<uint32_t>(file.contents.size()));
        offset += static_cast<uint32_t>(file.contents.size());
    }
    for (const auto& file : files) out.write(file.contents.data(), static_cast<std::streamsize>(file.contents.size()));
    return path;
}

bool resolveTo(const IAssetProvider& provider, const char* rel, std::string& out) {
    char buffer[1024];
    if (!provider.resolvePath(rel, buffer, static_cast<int>(sizeof(buffer)))) return false;
    out = buffer;
    return true;
}

void testLooseFilesystem(const std::filesystem::path& dir) {
    const auto wp = dir / "wp";
    writeFile(wp / "materials/models/hubble/AO_1_baseColor.json");
    writeFile(wp / "ambig/Foo.txt");
    writeFile(wp / "ambig/foo.txt");
    writeFile(dir / "SECRET.txt");

    const WallpaperAssetProvider provider(wp.string());
    std::string out;

    test::expect("asset provider", resolveTo(provider, "materials/models/hubble/AO_1_baseColor.json", out) &&
                                         out == (wp / "materials/models/hubble/AO_1_baseColor.json").string(),
                 "exact hit returns the exact path");

    test::expect("asset provider",
                 resolveTo(provider, "materials/models/hubble/ao_1_basecolor.json", out) &&
                     out == (wp / "materials/models/hubble/AO_1_baseColor.json").string(),
                 "single-component case miss resolves on the filesystem");

    test::expect("asset provider",
                 resolveTo(provider, "materials/models/HUBBLE/AO_1_baseColor.json", out) &&
                     out == (wp / "materials/models/hubble/AO_1_baseColor.json").string(),
                 "multi-component case miss resolves on the filesystem");

    test::expect("asset provider", !resolveTo(provider, "materials/models/hubble/nope.json", out),
                 "true miss still fails on the filesystem");

    // An exact hit at a later root beats a case-insensitive hit at an
    // earlier root: resolutions that worked before keep their result.
    writeFile(wp / "Models/Hubble/X.JSON");
    writeFile(wp / "materials/models/hubble/x.json");
    test::expect("asset provider",
                 resolveTo(provider, "models/hubble/x.json", out) &&
                     out == (wp / "materials/models/hubble/x.json").string(),
                 "exact hit at a later root beats a case-insensitive hit at an earlier root");

    test::expect("asset provider",
                 resolveTo(provider, "ambig/FOO.TXT", out) && out == (wp / "ambig/Foo.txt").string(),
                 "ambiguous case variants pick the lexicographically first entry");

    // The fallback must not turn a traversal into a case-insensitive escape:
    // dir/SECRET.txt exists, but from wp/deep it is only reachable via ".."
    // plus a case miss (secret.txt vs SECRET.txt).
    writeFile(wp / "deep/.keep");
    const WallpaperAssetProvider nested((wp / "deep").string());
    test::expect("asset provider", !resolveTo(nested, "../../secret.txt", out),
                 "traversal with a case miss is not resolved by the fallback");

    char tiny[8];
    test::expect("asset provider",
                 !provider.resolvePath("materials/models/hubble/AO_1_baseColor.json", tiny,
                                       static_cast<int>(sizeof(tiny))),
                 "result longer than the output buffer fails");
}

void testEngineAndInternal(const std::filesystem::path& dir) {
    const auto engine = dir / "engine";
    writeFile(engine / "assets/models/hubble/x.mdl");

    const EngineAssetProvider engine_provider(engine.string());
    std::string out;
    test::expect("asset provider",
                 resolveTo(engine_provider, "MODELS/HUBBLE/X.MDL", out) &&
                     out == (engine / "assets/models/hubble/x.mdl").string(),
                 "engine provider resolves a multi-component case miss");

    const InternalAssetProvider internal;
    const std::string wrong_case = (dir / "ENGINE/assets/models/hubble/x.mdl").string();
    test::expect("asset provider",
                 resolveTo(internal, wrong_case.c_str(), out) &&
                     out == (engine / "assets/models/hubble/x.mdl").string(),
                 "internal provider resolves an absolute case miss");
}

void testPackage(const std::filesystem::path& dir) {
    const auto pkg_path = writePackage(dir,
                                       {{"scene.json", "{}"},
                                        {"materials/models/hubble/AO_1_baseColor.json", "material"}});
    const auto package = vfs::loadPackage(pkg_path.c_str());
    test::expect("asset provider", package != nullptr, "test package loads");
    if (!package) return;
    vfs::bindPackage(package);

    const WallpaperAssetProvider provider(vfs::kRoot);
    std::string out;

    test::expect("asset provider",
                 resolveTo(provider, "materials/models/hubble/AO_1_baseColor.json", out) &&
                     out == "pkg:/materials/models/hubble/AO_1_baseColor.json",
                 "exact hit returns the exact package path");

    test::expect("asset provider",
                 resolveTo(provider, "materials/models/HUBBLE/AO_1_baseColor.json", out) &&
                     out == "pkg:/materials/models/hubble/AO_1_baseColor.json",
                 "multi-component case miss resolves inside the package");

    std::vector<uint8_t> bytes;
    test::expect("asset provider", vfs::readAll(out.c_str(), bytes) &&
                                       std::string(bytes.begin(), bytes.end()) == "material",
                 "resolved package path reads back through the exact lookup");

    test::expect("asset provider", !resolveTo(provider, "materials/models/hubble/nope.json", out),
                 "true miss still fails inside the package");

    test::expect("asset provider", !resolveTo(provider, "pkg:/materials/../SECRET.txt", out),
                 "traversal inside a package path is not resolved by the fallback");

    vfs::unmount();

    // Two entries differing only by case: the lexicographically first wins.
    const auto ambiguous_path = writePackage(dir,
                                             {{"materials/models/hubble/AO_1_baseColor.json", "lower"},
                                              {"Materials/Models/Hubble/ao_1_basecolor.json", "variant"}},
                                             "ambiguous.pkg");
    const auto ambiguous = vfs::loadPackage(ambiguous_path.c_str());
    test::expect("asset provider", ambiguous != nullptr, "ambiguous test package loads");
    if (!ambiguous) return;
    vfs::bindPackage(ambiguous);
    test::expect("asset provider",
                 resolveTo(provider, "MATERIALS/MODELS/HUBBLE/AO_1_BASECOLOR.JSON", out) &&
                     out == "pkg:/Materials/Models/Hubble/ao_1_basecolor.json",
                 "ambiguous package variants pick the lexicographically first entry");
    vfs::unmount();
}
}  // namespace

int main() {
    char pattern[] = "/tmp/lwe-asset-provider-XXXXXX";
    const char* created = mkdtemp(pattern);
    test::expect("asset provider", created != nullptr, "temporary directory created");
    if (!created) return 1;
    const std::filesystem::path dir(created);

    testLooseFilesystem(dir);
    testEngineAndInternal(dir);
    testPackage(dir);

    std::filesystem::remove_all(dir);
    return test::finish("asset_provider_tests");
}
