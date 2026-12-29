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
    local viewporter = path.join(shared, "stable/viewporter/viewporter.xml")
    local fractional_scale = path.join(shared, "staging/fractional-scale/fractional-scale-v1.xml")
    if os.isfile(viewporter) and os.isfile(fractional_scale) then
        table.insert(protocols, viewporter)
        table.insert(protocols, fractional_scale)
        target:add("defines", "LWE_HAVE_FRACTIONAL_SCALE=1")
    end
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

    -- Some distros keep these headers outside /usr/include; pkg-config prints only those folders.
    local header_packages = {"wayland-client"}
    if has_config("xkbcommon") then
        table.insert(header_packages, "xkbcommon")
    end
    for _, package in ipairs(header_packages) do
        local cflags = os.iorunv("pkg-config", {"--cflags-only-I", package}):trim()
        for flag in cflags:gmatch("%S+") do
            target:add("includedirs", flag:sub(3))
        end
    end
end

-- ---------------------------------------------------------------------------
-- Plugin targets
-- ---------------------------------------------------------------------------
local src = "$(projectdir)/src/"

-- Wayland layer-shell wallpaper (-r on Wayland): a plugin, so the main binary does not link libwayland or xkbcommon.
if has_config("layer_shell") then
    target("wayland")
        set_kind("shared")
        set_group("plugins")
        set_warnings("all", "extra")
        add_rules("lwe.common", "lwe.engine_deps", "lwe.slang", "lwe.plugin")
        add_syslinks("wayland-client", "vulkan")
        add_defines("LWE_LAYER_SHELL=1")
        if has_config("xkbcommon") then
            add_packages("pkgconfig::xkbcommon")
            add_syslinks("xkbcommon")
            add_defines("LWE_HAVE_XKBCOMMON=1")
        end
        add_files(src .. "app/platform/wayland_layer/**.cpp", src .. "app/platform/layer_options.cpp", src .. "shared/core/logger.cpp",
                  src .. "shared/core/user_message.cpp")
        on_load(generate_wayland_protocols)
    target_end()
end

-- X11 desktop window (-r on X11): a plugin, so the main binary does not link libXrandr.
target("x11")
    set_kind("shared")
    set_group("plugins")
    set_warnings("all", "extra")
    add_rules("lwe.common", "lwe.plugin")
    add_syslinks("X11", "Xrandr")
    add_files(src .. "app/platform/x11_desktop/x11_desktop.cpp")
target_end()

-- MPRIS media session: a plugin, so the main binary does not link libsystemd. Missing plugin = no media session.
if has_config("mpris") then
    target("mpris")
        set_kind("shared")
        set_group("plugins")
        set_warnings("all", "extra")
        add_rules("lwe.common", "lwe.plugin")
        add_packages("stb")
        add_defines("LWE_MPRIS=1")
        add_syslinks("systemd", "dl")
        add_files(src .. "shared/media/mpris_source.cpp", src .. "shared/media/mpris_stb_image.cpp",
                  src .. "shared/media/mpris_metadata.cpp", src .. "shared/media/thumbnail_colors.cpp",
                  src .. "shared/core/plugin.cpp", src .. "shared/core/logger.cpp",
                  src .. "shared/core/user_message.cpp")
    target_end()
end
