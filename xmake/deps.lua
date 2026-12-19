-- ---------------------------------------------------------------------------
-- Dependencies
-- ---------------------------------------------------------------------------
-- Track the upstream heads. Run `xmake require --upgrade` when you want to
-- refresh the cached dependency revisions.
add_requires("sokol 662761bc242382216f8d508cde3d5ee317cc34f3")
add_requires("linmath.h 3eef82841046507e16a0f6194a61cee2eadd34b3")
add_requires("vulkan-headers")
add_requires("stb")
add_requires("miniaudio")
add_requires("imgui", {optional = true})
-- SceneScript (clock/date text) runs on an embedded QuickJS engine.
add_requires("quickjs")

-- ---------------------------------------------------------------------------
-- Build options
-- ---------------------------------------------------------------------------
-- Portable build: FFmpeg, Slang, cJSON and lz4 are built into the binary, so it needs only the stable system libraries
-- (libva, libdrm, Vulkan, X11, Wayland, Qt). Native builds keep the system packages.
option("portable")
    set_showmenu(true)
    set_default(false)
    set_description("Build FFmpeg, Slang, cJSON and lz4 in (static) so the binary is portable")
option_end()

if has_config("portable") then
    -- No GPL and no programs: LGPL FFmpeg libraries with VA-API and libdrm, the same set the engine calls.
    add_requires("lwe-ffmpeg", {system = false, configs = {gpl = false, ffmpeg = false, ffprobe = false, ffplay = false,
                                                             vaapi = true, libdrm = true, vulkan = false, shared = false,
                                                             encoders = false, muxers = false}})
    add_requires("cjson", {system = false})
    add_requires("lz4", {system = false})
else
    add_requires("cjson")
    add_requires("lz4")
    add_requires("pkgconfig::libavformat", "pkgconfig::libavcodec", "pkgconfig::libavutil", "pkgconfig::libswscale", "pkgconfig::libswresample")
end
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
        if get_config("portable") then
            return
        end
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
    -- Slang builds against the xmake miniz, not the system pkg-config copy.
    add_requireconfs("slang.miniz", {system = false})
    add_requires("slang", {system = false, configs = {shared = false, slangrt = false}})
end
