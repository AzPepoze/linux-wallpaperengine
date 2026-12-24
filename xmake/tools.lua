-- ---------------------------------------------------------------------------
-- Diagnostic tools
-- ---------------------------------------------------------------------------
-- Loads every SceneScript block of a Workshop folder and reports script errors (no GPU). See utils/script_corpus.cpp.
local sources = lwe_sources
local lists = sources.lists

local corpusFiles = sources.joinFiles(
    {"utils/script_corpus.cpp", "utils/script_corpus_scan.cpp"},
    lists.scriptEngine,
    {"src/shared/assets/unpack.cpp", "src/shared/core/utils.cpp", "src/shared/core/config_json.cpp",
     "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
    lists.sceneParser,
    {"src/wallpaper/user_properties.cpp", "src/wallpaper/2d/animation/animation_timelines.cpp",
     "src/wallpaper/2d/animation_curve.cpp"})

target("script_corpus")
    set_kind("binary")
    set_default(false)
    set_group("tools")
    set_warnings("all", "extra")
    add_rules("lwe.common", "lwe.debug_define")
    add_packages("cjson", "quickjs")
    add_files(table.unpack(sources.projectFiles(corpusFiles)))
target_end()
