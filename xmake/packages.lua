-- ---------------------------------------------------------------------------
-- Local packages
-- ---------------------------------------------------------------------------
-- The xmake-repo ffmpeg package has no vulkan config and always builds the Vulkan hwcontext, which fails
-- against Vulkan 1.4.3xx headers (FFmpeg 7.1). This package reuses that package and adds the vulkan switch.
package("lwe-ffmpeg")
    set_base("ffmpeg")
    add_configs("vulkan", {description = "Enable the Vulkan hwcontext.", default = false, type = "boolean"})
    -- The engine only decodes, so the encoders and muxers stay out of the static build by default.
    add_configs("encoders", {description = "Enable all encoders.", default = false, type = "boolean"})
    add_configs("muxers", {description = "Enable all muxers.", default = false, type = "boolean"})
    -- set_base does not carry the base add_deps, so the FFmpeg configure build tools are declared here too.
    add_deps("nasm", "pkg-config")
    -- The static VA-API code calls libva, libva-drm and libva-x11 (hwcontext_vaapi opens an X display) at link
    -- time; the base package adds only dl and pthread. Each library comes before the ones it depends on.
    add_syslinks("va-drm", "va-x11", "va", "drm", "X11")
package_end()
