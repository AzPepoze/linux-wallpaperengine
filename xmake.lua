add_rules("mode.debug", "mode.release", "mode.asan", "mode.ubsan")
set_languages("cxx20")
-- Release links with lld (ThinLTO); other modes link with mold, which is much faster for rebuilds.
set_toolchains("clang")
if is_mode("release") then
    add_ldflags("-fuse-ld=lld")
    add_shflags("-fuse-ld=lld")
else
    add_ldflags("-fuse-ld=mold")
    add_shflags("-fuse-ld=mold")
end
add_moduledirs("xmake/modules")
set_policy("check.auto_ignore_flags", false)
add_rules("plugin.compile_commands.autoupdate", {outputdir = "."})

-- ---------------------------------------------------------------------------
-- Dependencies
-- ---------------------------------------------------------------------------
-- Track the upstream heads. Run `xmake require --upgrade` when you want to
-- refresh the cached dependency revisions.
add_requires("sokol 662761bc242382216f8d508cde3d5ee317cc34f3")
add_requires("linmath.h 3eef82841046507e16a0f6194a61cee2eadd34b3")
add_requires("vulkan-headers")
add_requires("lz4")
add_requires("cjson")
add_requires("stb")
add_requires("miniaudio")
add_requires("imgui", {optional = true})
-- SceneScript (clock/date text) runs on an embedded QuickJS engine.
add_requires("quickjs")

-- ---------------------------------------------------------------------------
-- Build options
-- ---------------------------------------------------------------------------
-- On by default when Qt6 WebEngine is installed: builds the out-of-process helper used by web
-- wallpapers. The core engine keeps no Qt dependency, and the option disables itself when the
-- package is missing so other builds still succeed.
option("web")
    set_showmenu(true)
    set_description("Enable Qt6 WebEngine web wallpaper rendering")
    on_check(function (option)
        import("lib.detect.find_package")
        if find_package("pkgconfig::Qt6WebEngineWidgets") then
            option:enable(true)
        else
            cprint("${yellow}web disabled: install Qt6 WebEngine (e.g. qt6-webengine-dev)")
        end
    end)
option_end()

if has_config("web") then
    add_requires("pkgconfig::Qt6WebEngineWidgets")
    add_requires("pkgconfig::Qt6WebEngineQuick")
end

-- On by default when libwayland-client, wayland-scanner and the third_party/wlr-protocols submodule are present. Draws the wallpaper
-- on a wlr-layer-shell surface when --screen-root/--layer is given and a Wayland session is running.
option("layer_shell")
    set_showmenu(true)
    set_description("Enable the Wayland wlr-layer-shell desktop wallpaper backend")
    on_check(function (option)
        import("lib.detect.find_tool")
        import("lib.detect.find_package")
        if not os.isfile(path.join(os.projectdir(), "third_party/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml")) then
            cprint("${yellow}layer_shell disabled: run `git submodule update --init` to fetch third_party/wlr-protocols")
            return
        end
        if find_tool("wayland-scanner") and find_package("pkgconfig::wayland-client") then
            option:enable(true)
        end
    end)
option_end()

-- On by default when libxkbcommon is installed. Turns layer-surface key codes into text for the debug UI.
option("xkbcommon")
    set_showmenu(true)
    set_description("Use libxkbcommon to type into the debug UI on a layer surface")
    on_check(function (option)
        import("lib.detect.find_package")
        if find_package("pkgconfig::xkbcommon") then
            option:enable(true)
        end
    end)
option_end()

-- On by default when libsystemd is installed. Exposes the MPRIS media session
-- source over sd-bus; disable with `xmake f --mpris=n`.
option("mpris")
    set_showmenu(true)
    set_description("Enable the MPRIS (sd-bus) media session source")
    on_check(function (option)
        import("lib.detect.find_package")
        if find_package("pkgconfig::libsystemd") then
            option:enable(true)
        end
    end)
option_end()

-- On by default when Slang (shader-slang) is installed on the system; otherwise xmake builds it.
-- Slang headers are located by slang-com-ptr.h: slang.h alone can be S-Lang's header (libslang2-dev on Debian/Ubuntu).
option("system_slang")
    set_showmenu(true)
    set_description("Use the system Slang (shader-slang) instead of building it")
    on_check(function (option)
        import("lib.detect.find_path")
        import("lib.detect.find_library")
        local includedir = find_path("slang-com-ptr.h", {"/usr/include/shader-slang", "/usr/local/include/shader-slang", "/usr/include", "/usr/local/include"})
        local library = find_library("slang-compiler", {"/usr/lib", "/usr/local/lib", "/usr/lib64", "/usr/lib/x86_64-linux-gnu"})
        if includedir and library then
            option:enable(true)
            option:add("includedirs", includedir)
        end
    end)
option_end()

-- Static Slang without the runtime library: the engine links it into its own binary and needs no extra .so files.
if not has_config("system_slang") then
    add_requires("slang", {system = false, configs = {shared = false, slangrt = false}})
end

-- ---------------------------------------------------------------------------
-- Wayland protocol generation
-- ---------------------------------------------------------------------------
-- Generates the client protocol C glue with wayland-scanner at configure time into the build tree.
local function generate_wayland_protocols(target)
    local scanner = import("lib.detect.find_tool")("wayland-scanner")
    local shared = os.iorunv("pkg-config", {"--variable=pkgdatadir", "wayland-protocols"}):trim()
    local outdir = path.join(target:autogendir(), "wayland")
    os.mkdir(outdir)

    -- The request argument "namespace" is a C++ keyword in the generated header, so the build uses a copy of the
    -- upstream XML (third_party/wlr-protocols submodule) with that argument spelled "namespace_".
    local layer_shell = path.join(outdir, "wlr-layer-shell-unstable-v1.xml")
    local patched = (io.readfile(path.join(os.projectdir(), "third_party/wlr-protocols/unstable/wlr-layer-shell-unstable-v1.xml"))
                         :gsub('name="namespace"', 'name="namespace_"'))
    if not os.isfile(layer_shell) or io.readfile(layer_shell) ~= patched then
        io.writefile(layer_shell, patched)
    end

    local protocols = {
        layer_shell,
        path.join(shared, "stable/xdg-shell/xdg-shell.xml")
    }
    for _, xml in ipairs(protocols) do
        local name = path.basename(xml)
        local header = path.join(outdir, name .. "-client-protocol.h")
        local code = path.join(outdir, name .. "-protocol.c")
        if not os.isfile(code) or os.mtime(xml) > os.mtime(code) then
            os.vrunv(scanner.program, {"client-header", xml, header})
            os.vrunv(scanner.program, {"private-code", xml, code})
        end
        target:add("files", code)
    end
    target:add("includedirs", outdir)
end

-- Sources that build into plugins instead of the main binary (see the mpris target below).
local plugin_exclude = "|app/platform/wayland_layer/**.cpp" ..
                       "|shared/media/mpris_source.cpp|shared/media/mpris_stb_image.cpp|app/platform/x11_desktop/x11_desktop.cpp"

-- Version reported by --whoareyou, taken from the git tag and falling back to
-- "unknown" when git or the repository is unavailable (source tarball, no .git).
-- A rule keeps its own on_load sandbox (where os.iorunv exists) without
-- clobbering the target's on_load used for Wayland protocol generation.
-- The version goes into one generated header, so a new commit recompiles only the files that include it.
rule("lwe.version")
    on_load(function (target)
        local writeIfChanged = import("lwe.write_if_changed")
        local version = "unknown"
        try {
            function ()
                local detected = os.iorunv("git", {"describe", "--tags", "--always"}):trim()
                if detected ~= "" then
                    version = detected
                end
            end,
            catch {
                function (errors)
                end
            }
        }
        local outdir = target:autogendir()
        os.mkdir(outdir)
        writeIfChanged(path.join(outdir, "lwe_version.h"), "#define LWE_VERSION \"" .. version .. "\"\n")
        target:add("includedirs", outdir)
    end)
rule_end()

-- ---------------------------------------------------------------------------
-- Plugin install helper
-- ---------------------------------------------------------------------------
-- Plugins are installed to lib/linux-wallpaperengine, where the engine looks for them (plugin.cpp).
local function install_plugin(target)
    local plugindir = target:installdir("lib", "linux-wallpaperengine")
    os.mkdir(plugindir)
    os.cp(target:targetfile(), plugindir)
end

-- Slang headers: the system option's include dir, or the xmake-built package (add_requires above).
local function add_slang()
    add_options("system_slang")
    if not has_config("system_slang") then
        add_packages("slang")
    end
end

-- ---------------------------------------------------------------------------
-- Main engine target
-- ---------------------------------------------------------------------------
target("linux-wallpaperengine")
    set_kind("binary")
    set_group("engine")
    set_targetdir("bin/$(mode)")
    set_rundir("$(projectdir)")
    set_warnings("all", "extra")
    add_packages("sokol", "linmath.h", "vulkan-headers", "lz4", "cjson", "stb", "miniaudio", "quickjs")
    add_includedirs("src", "/usr/include/libdrm")
    add_slang()
    if has_config("system_slang") then
        add_syslinks("slang-compiler", "slang-rt")
    end
    add_syslinks("vulkan", "X11", "Xcursor", "Xi", "avformat", "avcodec", "avutil", "swscale", "swresample", "va", "va-drm", "drm", "dl", "m", "pthread")
    add_defines("LWE_WEB=" .. (has_config("web") and "1" or "0"))
    add_defines("LWE_LAYER_SHELL=" .. (has_config("layer_shell") and "1" or "0"))
    add_rules("lwe.version")
    -- Vendored shader sources (third_party/) are embedded as C strings, so the binary needs no file at runtime.
    on_load(function (target)
        local writeIfChanged = import("lwe.write_if_changed")
        local outdir = target:autogendir()
        os.mkdir(outdir)
        local function embed(source, include_name, variable, delimiter, patch)
            local text = io.readfile(path.join(os.projectdir(), source), {encoding = "binary"})
            if patch then text = patch(text) end
            writeIfChanged(path.join(outdir, include_name),
                           "const char " .. variable .. "[] = R\"" .. delimiter .. "(" .. text .. ")" .. delimiter .. "\";\n")
        end
        -- Documented patches (third_party/README.md): samplers arrive as LweCombinedSampler2D, and offsets are
        -- applied in UV space because the shader compiler needs constant texture offsets.
        local function replaceOnce(text, from, to)
            local patched, count = text:gsub(from, to, 1)
            if count ~= 1 then raise("SMAA.hlsl changed: '" .. from .. "' not found, review the patches") end
            return patched
        end
        embed("third_party/smaa/SMAA.hlsl", "smaa_source.inc", "kSmaaHlsl", "SMAA", function (text)
            -- One line ending for the embedded shader source.
            text = (text:gsub("\r", ""))
            -- The upstream file has Latin-1 middle dots (0xB7) in its comments; clang rejects them as invalid UTF-8.
            text = (text:gsub("\183", "\194\183"))
            -- Both the HLSL and GLSL branches define it; only the GLSL one is compiled, but patching all keeps them in step.
            local patched, count = text:gsub("#define SMAATexture2D%(tex%) sampler2D tex",
                                             "#define SMAATexture2D(tex) LweCombinedSampler2D tex")
            if count < 1 then raise("SMAA.hlsl changed: SMAATexture2D not found, review the patches") end
            text = patched
            text = replaceOnce(text, "#define SMAASampleLevelZeroOffset%(tex, coord, offset%) textureLodOffset%(tex, coord, 0%.0, offset%)",
                               "#define SMAASampleLevelZeroOffset(tex, coord, offset) textureLod(tex, coord + (offset) * SMAA_RT_METRICS.xy, 0.0)")
            text = replaceOnce(text, "#define SMAASampleOffset%(tex, coord, offset%) texture%(tex, coord, offset%)",
                               "#define SMAASampleOffset(tex, coord, offset) texture(tex, coord + (offset) * SMAA_RT_METRICS.xy)")
            return text
        end)
        -- The one documented patch (third_party/fxaa/README.md): the engine passes samplers as LweCombinedSampler2D.
        embed("third_party/fxaa/FXAA3_11.h", "fxaa_source.inc", "kFxaaHeader", "FXAA", function (text)
            local patched, count = text:gsub("#define FxaaTex sampler2D", "#define FxaaTex LweCombinedSampler2D", 1)
            if count ~= 1 then raise("FXAA3_11.h changed: the FxaaTex define was not found, review the patch") end
            return patched
        end)
        target:add("includedirs", outdir, path.join(os.projectdir(), "third_party/smaa"))
    end)
    -- Plugins call back into the binary, so its host API symbols must be in the dynamic symbol table.
    add_ldflags("-rdynamic", {force = true})

    local web_helper_sources =
        "|wallpaper/web/web_renderer_main.cpp|wallpaper/web/web_widget_backend.cpp|wallpaper/web/web_render_control.cpp|wallpaper/web/web_vulkan_backend.cpp|wallpaper/web/web_quick_view.cpp|wallpaper/web/web_renderer_shared.cpp|wallpaper/web/web_local_server.cpp"
    if is_mode("debug", "asan", "ubsan") then
        add_files("src/**.cpp" .. web_helper_sources .. "|shared/graphics/diagnostics/**.cpp" ..
                      "|wallpaper/2d/layers/text/text_raster.cpp" .. plugin_exclude)
        -- Capture export hashes and diffs every pass image pixel by pixel, which takes minutes unoptimised.
        add_files("src/shared/graphics/diagnostics/**.cpp", {cxxflags = "-O2"})
        -- Keep expensive CPU asset/shader preparation responsive in debug builds.
        add_files("src/shared/graphics/shader/**.cpp", "src/shared/assets/tex*.cpp", {cxxflags = "-O2"})
        -- Glyph rasterisation runs per character on every text rebuild, which is too slow unoptimised.
        add_files("src/wallpaper/2d/layers/text/text_raster.cpp", {cxxflags = "-O2"})
        add_defines("DEBUG_BUILD=1")
        add_packages("imgui")
    else
        add_files("src/**.cpp|ui/**.cpp" .. web_helper_sources .. plugin_exclude)
        add_defines("DEBUG_BUILD=0")
        set_symbols("hidden")
        set_optimize("fastest")
        set_strip("all")
        add_cxflags("-flto=thin")
        add_ldflags("-flto=thin", "-Wl,--thinlto-cache-dir=$(builddir)/.thinlto-cache")
    end

-- ---------------------------------------------------------------------------
-- Web wallpaper renderer helper
-- ---------------------------------------------------------------------------
-- Optional out-of-process QtWebEngine renderer for web wallpapers. Kept in a
-- separate target so Qt headers and warning flags never touch the core build.
if has_config("web") then
    target("linux-wallpaperengine-webrender")
        set_kind("binary")
        set_group("engine")
        set_targetdir("bin/$(mode)")
        set_rundir("$(projectdir)")
        add_files("src/wallpaper/web/web_renderer_main.cpp", "src/wallpaper/web/web_widget_backend.cpp",
                  "src/wallpaper/web/web_render_control.cpp", "src/wallpaper/web/web_vulkan_backend.cpp",
                  "src/wallpaper/web/web_quick_view.cpp", "src/wallpaper/web/web_dmabuf_ipc.cpp",
                  "src/wallpaper/web/web_renderer_shared.cpp", "src/wallpaper/web/web_local_server.cpp")
        add_includedirs("src")
        add_packages("pkgconfig::Qt6WebEngineWidgets", "pkgconfig::Qt6WebEngineQuick", "vulkan-headers")
        add_syslinks("pthread", "dl", "vulkan")
        -- Recent GCC emits copy relocations against Qt's protected
        -- staticMetaObject symbols; a PIC object avoids them.
        add_cxflags("-fPIC")
        add_ldflags("-pie")
        if is_mode("debug", "asan", "ubsan") then
            add_defines("DEBUG_BUILD=1")
        else
            add_defines("DEBUG_BUILD=0")
            set_optimize("fastest")
            set_strip("all")
        end
    target_end()
end

-- ---------------------------------------------------------------------------
-- Unit tests
-- ---------------------------------------------------------------------------
-- Plain-main unit checks. None build by default: `xmake build <name>` builds one, `xmake test` builds and runs them all.
-- Each takes its own source list so it links only what it exercises.
local function add_test(name, files, packages, syslinks)
    target(name)
        set_kind("binary")
        set_default(false)
        set_group("tests")
        set_targetdir("bin/$(mode)")
        set_rundir("$(projectdir)")
        set_warnings("all", "extra")
        add_includedirs("src")
        if packages then add_packages(table.unpack(packages)) end
        if syslinks then add_syslinks(table.unpack(syslinks)) end
        add_files(table.unpack(files))
        add_tests("default")
        if is_mode("debug", "asan", "ubsan") then
            add_defines("DEBUG_BUILD=1")
        else
            add_defines("DEBUG_BUILD=0")
        end
    target_end()
end

add_test("tests", {"tests/tex_video_detect_test.cpp", "src/shared/assets/tex_decoder.cpp",
                   "src/shared/assets/tex_format.cpp", "src/shared/assets/tex_header.cpp",
                   "src/shared/assets/tex_payload.cpp", "src/shared/core/logger.cpp", "src/shared/core/vfs.cpp"},
         {"lz4", "stb"})

add_test("alpha_tests", {"tests/alpha_curve_test.cpp", "src/wallpaper/2d/alpha_curve.cpp",
                         "src/wallpaper/2d/animation_curve.cpp"})

add_test("cli_tests", {"tests/cli_args_test.cpp", "src/app/cli_args.cpp"})
add_test("backend_select_tests", {"tests/backend_select_test.cpp", "src/app/platform/backend_select.cpp"})
add_test("capture_options_tests", {"tests/capture_options_test.cpp", "src/capture/capture_options.cpp"})
add_test("capture_schedule_tests", {"tests/capture_schedule_test.cpp", "src/capture/capture_schedule.cpp", "src/capture/capture_options.cpp"})
add_test("capture_output_tests", {"tests/capture_output_test.cpp", "src/capture/capture_output.cpp"}, {"cjson"})

add_test("identity_tests", {"tests/identity_test.cpp", "src/app/identity.cpp"})
-- Wayland layer-shell wallpaper (-r on Wayland): a plugin, so the main binary does not link libwayland or xkbcommon.
if has_config("layer_shell") then
    target("wayland")
        set_kind("shared")
        set_group("plugins")
        set_targetdir("bin/$(mode)")
        set_warnings("all", "extra")
        add_packages("sokol", "linmath.h", "vulkan-headers", "lz4", "cjson", "stb", "miniaudio", "quickjs")
        add_includedirs("src", "/usr/include/libdrm")
        add_slang()
        add_syslinks("wayland-client", "vulkan")
        add_defines("LWE_LAYER_SHELL=1")
        -- The layer asks for keyboard focus only in debug builds (DEBUG_BUILD), so the plugin must match the main binary.
        if is_mode("debug", "asan", "ubsan") then
            add_defines("DEBUG_BUILD=1")
        else
            add_defines("DEBUG_BUILD=0")
        end
        if has_config("xkbcommon") then
            add_packages("pkgconfig::xkbcommon")
            add_syslinks("xkbcommon")
            add_defines("LWE_HAVE_XKBCOMMON=1")
        end
        add_files("src/app/platform/wayland_layer/**.cpp", "src/app/platform/layer_options.cpp", "src/shared/core/logger.cpp")
        on_load(generate_wayland_protocols)
        on_install(install_plugin)
end

-- X11 desktop window (-r on X11): a plugin, so the main binary does not link libXrandr.
target("x11")
    set_kind("shared")
    set_group("plugins")
    set_targetdir("bin/$(mode)")
    set_warnings("all", "extra")
    add_includedirs("src")
    add_syslinks("X11", "Xrandr")
    add_files("src/app/platform/x11_desktop/x11_desktop.cpp")
    on_install(install_plugin)

-- MPRIS media session: a plugin, so the main binary does not link libsystemd. Missing plugin = no media session.
if has_config("mpris") then
    target("mpris")
        set_kind("shared")
        set_group("plugins")
        set_targetdir("bin/$(mode)")
        set_warnings("all", "extra")
        add_packages("stb")
        add_includedirs("src")
        add_defines("LWE_MPRIS=1")
        add_syslinks("systemd", "dl")
        add_files("src/shared/media/mpris_source.cpp", "src/shared/media/mpris_stb_image.cpp",
                  "src/shared/media/mpris_metadata.cpp", "src/shared/media/thumbnail_colors.cpp",
                  "src/shared/core/plugin.cpp", "src/shared/core/logger.cpp")
        on_install(install_plugin)
end

target("identity_tests")
    add_rules("lwe.version")
target_end()

add_test("frame_rate_tests", {"tests/frame_rate_test.cpp", "src/app/frame_rate.cpp"})
add_test("effect_resolution_tests", {"tests/effect_resolution_test.cpp"})
add_test("resolution_tests", {"tests/resolution_test.cpp"})
add_test("antialias_tests", {"tests/antialias_test.cpp"})
add_test("downscale_tests", {"tests/downscale_test.cpp"})
add_test("texture_resize_tests", {"tests/texture_resize_test.cpp", "src/shared/assets/texture_resize.cpp"})
add_test("tex_mips_tests", {"tests/tex_mips_test.cpp", "src/shared/assets/tex_decoder.cpp",
                            "src/shared/assets/tex_format.cpp", "src/shared/assets/tex_header.cpp",
                            "src/shared/assets/tex_payload.cpp", "src/shared/core/logger.cpp", "src/shared/core/vfs.cpp"},
         {"lz4", "stb"})
add_test("content_bounds_tests", {"tests/content_bounds_test.cpp"})
add_test("gpu_timing_tests", {"tests/gpu_timing_test.cpp"})
add_test("performance_profile_tests", {"tests/performance_profile_test.cpp",
    "src/shared/graphics/backend/performance_profile.cpp", "src/shared/core/logger.cpp"})

add_test("web_devtools_tests", {"tests/web_devtools_test.cpp", "src/shared/core/web_devtools.cpp"})

add_test("web_renderer_tests", {"tests/web_renderer_shared_test.cpp", "src/wallpaper/web/web_renderer_shared.cpp",
                                "src/wallpaper/web/web_dmabuf_ipc.cpp"})

add_test("flag_config_tests", {"tests/flag_config_test.cpp", "src/app/flag_config.cpp"}, {"cjson"})

add_test("live_fields_tests", {"tests/live_fields_test.cpp", "src/wallpaper/live_fields.cpp"}, {"cjson"})

add_test("cli_options_tests", {"tests/cli_options_test.cpp", "src/app/cli_options.cpp", "src/app/cli_args.cpp",
                               "src/app/flag_config.cpp", "src/app/platform/layer_options.cpp",
                               "src/app/platform/backend_select.cpp", "src/app/platform/pointer/pointer_source.cpp",
                               "src/capture/capture_options.cpp", "src/shared/core/logger.cpp"}, {"cjson"})

add_test("layer_tests", {"tests/layer_options_test.cpp", "src/app/platform/layer_options.cpp"})

add_test("pointer_input_tests", {"tests/pointer_input_test.cpp", "src/wallpaper/2d/input/pointer_input.cpp"})
add_test("text_raster_tests", {"tests/text_raster_test.cpp", "src/wallpaper/2d/layers/text/text_raster.cpp",
                               "src/wallpaper/2d/layers/text/font_repository.cpp", "src/shared/core/logger.cpp",
                               "src/shared/core/vfs.cpp"},
         {"stb"}, {"pthread"})

add_test("particle_data_tests", {"tests/particle_data_test.cpp", "src/wallpaper/2d/layers/particle/particle_parser.cpp"},
         {"cjson", "linmath.h"})
add_test("particle_simulation_tests", {"tests/particle_simulation_test.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_simulation.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_spawner.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_parser.cpp"},
         {"sokol", "cjson", "linmath.h"})
add_test("media_thumbnail_texture_tests", {"tests/media_thumbnail_texture_test.cpp",
                                         "src/shared/media/media_thumbnail_texture.cpp"}, {"sokol"})
add_test("readback_pixels_tests", {"tests/readback_pixels_test.cpp"}, {"sokol"})

add_test("scene_script_tests", {"tests/scene_script_test.cpp", "src/wallpaper/2d/script/scene_script.cpp",
                                "src/wallpaper/2d/script/script_engine.cpp",
                                "src/wallpaper/2d/script/script_engine_prelude.cpp",
                                "src/wallpaper/2d/script/script_engine_host.cpp",
                                "src/wallpaper/2d/script/script_runtime.cpp",
                                "src/wallpaper/2d/script/script_value_js.cpp", "src/shared/core/logger.cpp"},
         {"quickjs"})

add_test("script_manifest_tests", {"tests/script_manifest_test.cpp", "src/wallpaper/2d/script/scene_script.cpp",
                                   "src/wallpaper/2d/script/script_engine.cpp",
                                   "src/wallpaper/2d/script/script_engine_prelude.cpp",
                                   "src/wallpaper/2d/script/script_engine_host.cpp",
                                   "src/wallpaper/2d/script/script_runtime.cpp",
                                   "src/wallpaper/2d/script/script_value_js.cpp", "src/shared/core/logger.cpp"},
         {"quickjs"})

add_test("mdl_tests", {"tests/mdl/*.cpp", "src/wallpaper/2d/puppet/mdl_parser.cpp",
                       "src/wallpaper/2d/puppet/mdl_mesh.cpp", "src/wallpaper/2d/puppet/puppet_pose.cpp",
                       "src/wallpaper/2d/tree/scene_tree.cpp"},
         {"linmath.h"})

add_test("static_model_tests", {"tests/static_model_test.cpp", "src/wallpaper/2d/camera/perspective_camera.cpp",
                                "src/wallpaper/2d/layers/model/static_mesh.cpp",
                                "src/wallpaper/2d/layers/model/model_material.cpp",
                                "src/wallpaper/user_properties.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"},
         {"linmath.h", "sokol", "cjson"})

add_test("shader_tests", {"tests/shader_preprocess_test.cpp", "src/shared/graphics/shader/shader_processor.cpp",
                          "src/shared/graphics/shader/shader_processor_metadata.cpp",
                          "src/shared/graphics/shader/shader_preprocessor_fix.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite_args.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite_infer.cpp",
                          "src/shared/graphics/shader/shader_swizzle_rewrite.cpp", "src/shared/core/vfs.cpp",
                          "src/shared/core/logger.cpp", "src/shared/core/disk_cache.cpp"},
         {"sokol"})

add_test("vulkan_source_tests", {"tests/vulkan_source_test.cpp", "src/shared/graphics/shader/shader_vulkan_source.cpp",
                                  "src/shared/core/logger.cpp", "src/shared/core/disk_cache.cpp"},
         {"sokol"})
target("vulkan_source_tests")
    add_slang()
target_end()

add_test("project_tests", {"tests/project_info_test.cpp", "src/wallpaper/project_info.cpp",
                           "src/wallpaper/video/video_properties.cpp", "src/shared/core/vfs.cpp",
                           "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("vfs_package_tests", {"tests/vfs_package_test.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"})

add_test("asset_provider_tests", {"tests/asset_provider_test.cpp", "src/shared/assets/providers/asset_provider.cpp",
                                  "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"})

add_test("user_properties_tests", {"tests/user_properties_test.cpp", "src/wallpaper/user_properties.cpp",
                                   "src/wallpaper/project_info.cpp", "src/wallpaper/video/video_properties.cpp",
                                   "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("property_listing_tests", {"tests/property_listing_test.cpp", "src/wallpaper/property_listing.cpp",
                                    "src/wallpaper/user_properties.cpp", "src/wallpaper/project_info.cpp",
                                    "src/wallpaper/video/video_properties.cpp", "src/shared/core/vfs.cpp",
                                    "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("scene_parser_tests", {"tests/scene_parser_test.cpp", "src/wallpaper/2d/parser/scene_parser.cpp",
                                "src/app/package_extractor.cpp", "src/shared/assets/unpack.cpp",
                                "src/wallpaper/project_info.cpp", "src/wallpaper/video/video_properties.cpp",
                                "src/wallpaper/2d/parser/scene_parser_common.cpp",
                                "src/wallpaper/2d/parser/scene_parser_objects.cpp",
                                "src/wallpaper/2d/parser/scene_parser_effects.cpp",
                                "src/wallpaper/2d/parser/scene_parser_animation.cpp",
                                "src/wallpaper/2d/parser/scene_parser_camera.cpp",
                                "src/wallpaper/user_properties.cpp", "src/shared/core/utils.cpp",
                                "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("video_tests", {"tests/video_test.cpp", "src/wallpaper/video/video_properties.cpp"}, {"cjson"})

add_test("media_tests", {"tests/media_source_test.cpp", "src/shared/assets/media/media_source.cpp",
                         "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
         nil, {"avformat", "avutil"})

add_test("animation_timelines_tests", {"tests/animation_timelines_test.cpp",
                                       "src/wallpaper/2d/animation/animation_timelines.cpp",
                                       "src/wallpaper/2d/animation_curve.cpp"})

add_test("transition_catalog_tests", {"tests/transition_catalog_test.cpp",
                                      "src/wallpaper/transition/transition_catalog.cpp"})

add_test("transition_audio_tests", {"tests/transition_audio_test.cpp",
                                    "src/wallpaper/transition/transition_audio.cpp",
                                    "src/wallpaper/transition/transition_catalog.cpp"})

add_test("wallpaper_instance_tests", {"tests/wallpaper_instance_test.cpp", "src/wallpaper/wallpaper_instance.cpp",
                                      "src/wallpaper/user_properties.cpp", "src/shared/core/vfs.cpp",
                                      "src/shared/core/logger.cpp"},
         {"cjson", "sokol", "vulkan-headers", "linmath.h"})

add_test("prepared_load_tests", {"tests/prepared_load_test.cpp"})

add_test("audio_engine_tests", {"tests/audio_engine_test.cpp", "src/shared/audio/audio_engine.cpp",
                                "src/shared/audio/miniaudio_impl.cpp",
                                "src/shared/audio/audio_engine_stream.cpp", "src/shared/audio/audio_engine_spectrum.cpp",
                                "src/shared/audio/ogg_decoder.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"},
         {"miniaudio", "lz4", "stb"}, {"dl", "m", "pthread"})

add_test("intro_zoom_tests", {"tests/intro_zoom_test.cpp"})

add_test("camera_path_tests", {"tests/camera_path_test.cpp", "src/wallpaper/2d/camera/camera_path.cpp"})

add_test("ogg_decoder_tests", {"tests/ogg_decoder_test.cpp", "src/shared/audio/ogg_decoder.cpp"}, {"stb"})

add_test("control_protocol_tests", {"tests/control_protocol_test.cpp", "src/app/control/control_protocol.cpp",
                                    "src/wallpaper/transition/transition_catalog.cpp"}, {"cjson"})

add_test("global_pointer_tests", {"tests/global_pointer_test.cpp", "src/app/platform/pointer/global_pointer.cpp",
                                 "src/app/platform/pointer/exact_pointer.cpp",
                                 "src/app/platform/pointer/hyprland_pointer.cpp",
                                 "src/app/platform/pointer/evdev_pointer.cpp",
                                 "src/app/platform/pointer/pointer_source.cpp",
                                 "src/app/platform/x11_desktop/x11_desktop_loader.cpp",
                                 "src/shared/core/plugin.cpp", "src/shared/core/logger.cpp"}, {"cjson"})

add_test("hyprland_pointer_tests", {"tests/hyprland_pointer_test.cpp", "src/app/platform/pointer/hyprland_pointer.cpp",
                                   "src/shared/core/logger.cpp"}, {"cjson"})

add_test("control_endpoint_tests", {"tests/control_endpoint_test.cpp", "src/app/control/control_endpoint.cpp"})

add_test("control_socket_tests", {"tests/control_socket_test.cpp", "src/app/control/control_server.cpp",
                                  "src/app/control/control_client.cpp", "src/app/control/control_protocol.cpp",
                                  "src/app/control/control_endpoint.cpp",
                                  "src/wallpaper/transition/transition_catalog.cpp"}, {"cjson"})

add_test("transition_cli_tests", {"tests/transition_cli_test.cpp",
                                  "src/wallpaper/transition/transition_catalog.cpp"})

add_test("media_session_tests", {"tests/media_session_test.cpp", "src/shared/media/thumbnail_colors.cpp",
                                 "src/shared/media/mpris_metadata.cpp", "src/shared/core/logger.cpp"}, {"stb"})

add_test("plugin_loader_tests", {"tests/plugin_loader_test.cpp", "src/shared/core/plugin.cpp", "src/shared/core/logger.cpp"})

add_test("media_events_tests", {"tests/media_events_test.cpp", "src/wallpaper/2d/script/scene_script.cpp",
                                "src/wallpaper/2d/script/script_engine.cpp",
                                "src/wallpaper/2d/script/script_engine_prelude.cpp",
                                "src/wallpaper/2d/script/script_engine_host.cpp",
                                "src/wallpaper/2d/script/script_runtime.cpp",
                                "src/wallpaper/2d/script/media_events.cpp",
                                "src/wallpaper/2d/script/script_value_js.cpp",
                                "src/shared/media/mpris_loader.cpp", "src/shared/core/plugin.cpp",
                                "src/shared/core/logger.cpp"},
         {"quickjs"})

-- ---------------------------------------------------------------------------
-- Diagnostic tools
-- ---------------------------------------------------------------------------
-- Loads every SceneScript block of a Workshop folder and reports script errors (no GPU). See utils/script_corpus.cpp.
target("script_corpus")
    set_kind("binary")
    set_default(false)
    set_group("tools")
    set_targetdir("bin/$(mode)")
    set_warnings("all", "extra")
    add_includedirs("src")
    add_packages("cjson", "quickjs")
    add_files("utils/script_corpus.cpp", "utils/script_corpus_scan.cpp",
              "src/wallpaper/2d/script/scene_script.cpp",
              "src/wallpaper/2d/script/script_engine.cpp", "src/wallpaper/2d/script/script_engine_prelude.cpp",
              "src/wallpaper/2d/script/script_engine_host.cpp", "src/wallpaper/2d/script/script_runtime.cpp",
              "src/wallpaper/2d/script/script_value_js.cpp",
              "src/shared/assets/unpack.cpp",
              "src/shared/core/utils.cpp", "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp",
              "src/wallpaper/2d/parser/scene_parser.cpp", "src/wallpaper/2d/parser/scene_parser_common.cpp",
              "src/wallpaper/2d/parser/scene_parser_objects.cpp", "src/wallpaper/2d/parser/scene_parser_effects.cpp",
              "src/wallpaper/2d/parser/scene_parser_animation.cpp", "src/wallpaper/2d/parser/scene_parser_camera.cpp",
              "src/wallpaper/user_properties.cpp", "src/wallpaper/2d/animation/animation_timelines.cpp",
              "src/wallpaper/2d/animation_curve.cpp")
    if is_mode("debug", "asan", "ubsan") then
        add_defines("DEBUG_BUILD=1")
    else
        add_defines("DEBUG_BUILD=0")
    end
target_end()

-- ---------------------------------------------------------------------------
-- Developer tasks
-- ---------------------------------------------------------------------------
task("check")
    set_menu {
        usage = "xmake check",
        description = "Run fast static analysis (cppcheck)"
    }
    on_run(function ()
        print("--> Running static analysis (cppcheck)...")
        os.execv("sh", {"-c", "cppcheck -j 8 --quiet --enable=warning --error-exitcode=1 " ..
                             "'-D__has_feature(x)=0' " ..
                             "--suppress=preprocessorErrorDirective " ..
                             "--suppress=uninitMemberVarNoCtor " ..
                             "src/"})
        print("All checks passed!")
    end)

task("format")
    set_menu {
        usage = "xmake format",
        description = "Format all source files"
    }
    on_run(function ()
        print("--> Formatting files...")
        os.execv("sh", {"-c", "find src -name '*.[ch]*' | xargs clang-format -i"})
        print("Done!")
    end)

task("dev")
    set_menu {
        usage = "xmake dev [args...]",
        description = "Build the debug binaries and run linux-wallpaperengine",
        options = {
            {nil, "args", "vs", nil, "Arguments passed to linux-wallpaperengine"}
        }
    }
    on_run(function ()
        import("core.base.option")
        print("--> Configuring debug build...")
        os.exec("xmake f -m debug")
        print("--> Building debug binaries...")
        os.exec("xmake build")
        local args = option.get("args") or {}
        os.execv(path.join(os.projectdir(), "bin/debug/linux-wallpaperengine"), args)
    end)

task("release")
    set_menu {
        usage = "xmake release",
        description = "Build the release binaries"
    }
    on_run(function ()
        print("--> Configuring release build...")
        os.exec("xmake f -m release")
        print("--> Building release binaries...")
        os.exec("xmake build")
    end)

task("sandbox")
    set_menu {
        usage = "xmake sandbox",
        description = "Build the debug binary and launch the effect sandbox"
    }
    on_run(function ()
        print("--> Configuring debug build...")
        os.exec("xmake f -m debug")
        print("--> Building debug sandbox...")
        os.exec("xmake build linux-wallpaperengine")
        print("--> Launching sandbox...")
        os.exec("bin/debug/linux-wallpaperengine --sandbox")
    end)
