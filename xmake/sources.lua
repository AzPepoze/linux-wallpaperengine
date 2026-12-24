-- Source lists used by more than one target (unit tests and diagnostic tools). Paths are relative to the project root.
-- Included before tests.lua and tools.lua, which read the global `lwe_sources`: included files do not share locals.
local lists = {}

lists.texDecoder = {
    "src/shared/assets/tex_decoder.cpp", "src/shared/assets/tex_format.cpp",
    "src/shared/assets/tex_header.cpp", "src/shared/assets/tex_payload.cpp"
}

lists.scriptEngine = {
    "src/wallpaper/2d/script/scene_script.cpp", "src/wallpaper/2d/script/script_engine.cpp",
    "src/wallpaper/2d/script/script_engine_prelude.cpp", "src/wallpaper/2d/script/script_engine_host.cpp",
    "src/wallpaper/2d/script/script_runtime.cpp", "src/wallpaper/2d/script/script_value_js.cpp"
}

lists.sceneParser = {
    "src/wallpaper/2d/parser/scene_parser.cpp", "src/wallpaper/2d/parser/scene_parser_common.cpp",
    "src/wallpaper/2d/parser/scene_parser_objects.cpp", "src/wallpaper/2d/parser/scene_parser_effects.cpp",
    "src/wallpaper/2d/parser/scene_parser_animation.cpp", "src/wallpaper/2d/parser/scene_parser_camera.cpp"
}

-- Concatenates file lists in order, e.g. joinFiles({"tests/a_test.cpp"}, lists.scriptEngine, {"src/b.cpp"}).
local function joinFiles(...)
    local joined = {}
    for _, files in ipairs({...}) do
        for _, file in ipairs(files) do
            table.insert(joined, file)
        end
    end
    return joined
end

-- Anchors root-relative paths with $(projectdir): included xmake files resolve plain paths from their own folder.
local function projectFiles(files)
    local anchored = {}
    for _, file in ipairs(files) do
        table.insert(anchored, "$(projectdir)/" .. file)
    end
    return anchored
end

lwe_sources = {lists = lists, joinFiles = joinFiles, projectFiles = projectFiles}
