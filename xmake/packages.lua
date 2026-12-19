-- ---------------------------------------------------------------------------
-- Local packages
-- ---------------------------------------------------------------------------
-- Reuses the xmake-repo ffmpeg package plus a vulkan switch: its Vulkan hwcontext fails to build against Vulkan 1.4.3xx headers.
package("lwe-ffmpeg")
    set_base("ffmpeg")
    add_configs("vulkan", {description = "Enable the Vulkan hwcontext.", default = false, type = "boolean"})
    -- The engine only decodes, so the encoders and muxers stay out of the static build by default.
    add_configs("encoders", {description = "Enable all encoders.", default = false, type = "boolean"})
    add_configs("muxers", {description = "Enable all muxers.", default = false, type = "boolean"})
    -- set_base does not carry the base add_deps, so the FFmpeg configure build tools are declared here too.
    add_deps("nasm", "pkg-config")
    -- Static VA-API needs these at link time (the base adds only dl and pthread); each library precedes its dependencies.
    add_syslinks("va-drm", "va-x11", "va", "drm", "X11")
package_end()
