-- ---------------------------------------------------------------------------
-- Main engine target
-- ---------------------------------------------------------------------------
local src = "$(projectdir)/src/"

-- Sources that build into plugins instead of the main binary.
local plugin_exclude = "|app/platform/wayland_layer/**.cpp" ..
                       "|shared/media/mpris_source.cpp|shared/media/mpris_stb_image.cpp|app/platform/x11_desktop/x11_desktop.cpp"

target("linux-wallpaperengine")
    set_kind("binary")
    set_group("engine")
    set_rundir("$(projectdir)")
    set_warnings("all", "extra")
    set_license("GPL-3.0")
    -- Static LGPL-3.0 FFmpeg in a GPL-3.0 program is allowed; xmake's check only knows shared LGPL use.
    set_policy("check.target_package_licenses", false)
    add_rules("lwe.common", "lwe.engine_deps", "lwe.debug_define", "lwe.slang", "lwe.version", "lwe.embed_shaders")
    if has_config("system_slang") then
        add_syslinks("slang-compiler", "slang-rt")
    end
    add_syslinks("vulkan", "X11", "Xcursor", "Xi", "va", "va-drm", "drm", "dl", "m", "pthread")
    -- Portable builds link FFmpeg statically (xmake/deps.lua); native builds use the system FFmpeg through pkg-config,
    -- which also supplies the header directory.
    if has_config("portable") then
        add_packages("lwe-ffmpeg")
    else
        add_packages("pkgconfig::libavformat", "pkgconfig::libavcodec", "pkgconfig::libavutil", "pkgconfig::libswscale", "pkgconfig::libswresample")
    end
    add_defines("LWE_WEB=" .. (has_config("web") and "1" or "0"))
    add_defines("LWE_LAYER_SHELL=" .. (has_config("layer_shell") and "1" or "0"))
    -- Plugins call back into the binary, so its host API symbols must be in the dynamic symbol table.
    add_ldflags("-rdynamic", {force = true})
    -- The GNOME Shell extension is copied into the user's extensions folder at run time (gnome_extension.cpp).
    add_installfiles("$(projectdir)/compositors/gnome/lwe-gnome@azpepoze/*",
                     {prefixdir = "share/linux-wallpaperengine/compositors/gnome/lwe-gnome@azpepoze"})

    local web_helper_sources =
        "|wallpaper/web/web_renderer_main.cpp|wallpaper/web/web_widget_backend.cpp|wallpaper/web/web_render_control.cpp|wallpaper/web/web_vulkan_backend.cpp|wallpaper/web/web_quick_view.cpp|wallpaper/web/web_renderer_shared.cpp|wallpaper/web/web_local_server.cpp"
    -- The debug UI (src/ui) is in every build; --debug switches it on at run time.
    add_packages("imgui")
    if is_mode("debug", "asan", "ubsan") then
        add_files(src .. "**.cpp" .. web_helper_sources .. "|shared/graphics/diagnostics/**.cpp" ..
                      "|wallpaper/2d/layers/text/text_raster.cpp" .. plugin_exclude)
        -- Capture export hashes and diffs every pass image pixel by pixel, which takes minutes unoptimised.
        add_files(src .. "shared/graphics/diagnostics/**.cpp", {cxxflags = "-O2"})
        -- Keep expensive CPU asset/shader preparation responsive in debug builds.
        add_files(src .. "shared/graphics/shader/**.cpp", src .. "shared/assets/tex*.cpp", {cxxflags = "-O2"})
        -- Glyph rasterisation runs per character on every text rebuild, which is too slow unoptimised.
        add_files(src .. "wallpaper/2d/layers/text/text_raster.cpp", {cxxflags = "-O2"})
    else
        add_files(src .. "**.cpp" .. web_helper_sources .. plugin_exclude)
        set_symbols("hidden")
        set_optimize("fastest")
        set_strip("all")
        add_cxflags("-flto=thin")
        add_ldflags("-flto=thin", "-Wl,--thinlto-cache-dir=$(builddir)/.thinlto-cache")
    end
target_end()

-- ---------------------------------------------------------------------------
-- Web wallpaper renderer helper
-- ---------------------------------------------------------------------------
-- Optional out-of-process QtWebEngine renderer for web wallpapers. Kept in a
-- separate target so Qt headers and warning flags never touch the core build.
if has_config("web") then
    target("linux-wallpaperengine-webrender")
        set_kind("binary")
        set_group("engine")
        set_rundir("$(projectdir)")
        add_rules("lwe.common", "lwe.debug_define")
        add_files(src .. "wallpaper/web/web_renderer_main.cpp", src .. "wallpaper/web/web_widget_backend.cpp",
                  src .. "wallpaper/web/web_render_control.cpp", src .. "wallpaper/web/web_vulkan_backend.cpp",
                  src .. "wallpaper/web/web_quick_view.cpp", src .. "wallpaper/web/web_dmabuf_ipc.cpp",
                  src .. "wallpaper/web/web_renderer_shared.cpp", src .. "wallpaper/web/web_local_server.cpp")
        add_packages("pkgconfig::Qt6WebEngineWidgets", "pkgconfig::Qt6WebEngineQuick", "vulkan-headers")
        add_syslinks("pthread", "dl", "vulkan")
        -- Recent clang emits copy relocations against Qt's protected
        -- staticMetaObject symbols; a PIC object avoids them.
        add_cxflags("-fPIC")
        add_ldflags("-pie")
        if not is_mode("debug", "asan", "ubsan") then
            set_optimize("fastest")
            set_strip("all")
        end
    target_end()
end
