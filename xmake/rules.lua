-- ---------------------------------------------------------------------------
-- Version
-- ---------------------------------------------------------------------------
-- Base version from the VERSION file, extended with git: "0.1.1" on the tag itself,
-- "0.1.1-<n>-g<sha>" after it, and "0.1.1-<commits>-g<sha>" when no tag exists.
-- Without git the base version alone is used (source tarball, no .git).
-- git(args) returns the trimmed output, or nil when git or the repository is unavailable.
local function projectVersion(base, git)
    local described = git({"describe", "--tags", "--long", "--match", "v*"})
    local tag, count, sha
    if described then
        tag, count, sha = described:match("^(v.-)%-(%d+)%-g(%x+)$")
    end
    if tag then
        if count == "0" and tag == "v" .. base then
            return base
        end
        return base .. "-" .. count .. "-g" .. sha
    end
    local commits = git({"rev-list", "--count", "HEAD"})
    local shortSha = git({"rev-parse", "--short", "HEAD"})
    if commits and shortSha then
        return base .. "-" .. commits .. "-g" .. shortSha
    end
    return base
end

-- The version goes into one generated header, so a new commit recompiles only the files that include it.
rule("lwe.version")
    on_load(function (target)
        local writeIfChanged = import("lwe.write_if_changed")
        local readText = import("lwe.read_text")
        local base = readText(path.join(os.projectdir(), "VERSION")):trim()
        local function gitOutput(args)
            local output
            try {
                function ()
                    output = os.iorunv("git", args, {curdir = os.projectdir()}):trim()
                end,
                catch {
                    function (errors)
                    end
                }
            }
            return output
        end
        local outdir = target:autogendir()
        os.mkdir(outdir)
        writeIfChanged(path.join(outdir, "lwe_version.h"), "#define LWE_VERSION \"" .. projectVersion(base, gitOutput) .. "\"\n")
        target:add("includedirs", outdir)
    end)
rule_end()

-- ---------------------------------------------------------------------------
-- Shared target settings
-- ---------------------------------------------------------------------------
-- Every binary and plugin builds into bin/<mode> and sees the src headers.
rule("lwe.common")
    on_load(function (target)
        target:set("targetdir", "bin/$(mode)")
        target:add("includedirs", "src")
    end)
rule_end()

-- DEBUG_BUILD is 1 in the debug-like modes; the layer and engine must agree on it.
local debugModes = {debug = true, asan = true, ubsan = true}
rule("lwe.debug_define")
    on_load(function (target)
        local config = import("core.project.config")
        local mode = config.get("mode")
        target:add("defines", debugModes[mode] and "DEBUG_BUILD=1" or "DEBUG_BUILD=0")
    end)
rule_end()

-- Packages and the libdrm headers that the engine binary and the Wayland plugin both compile against.
rule("lwe.engine_deps")
    on_load(function (target)
        target:add("packages", "sokol", "linmath.h", "vulkan-headers", "lz4", "cjson", "stb", "miniaudio", "quickjs")
        target:add("includedirs", "/usr/include/libdrm")
    end)
rule_end()

-- Slang headers: the system option's include dir, or the xmake-built package (xmake/deps.lua).
rule("lwe.slang")
    on_load(function (target)
        local config = import("core.project.config")
        target:add("options", "system_slang")
        if not config.get("system_slang") then
            target:add("packages", "slang")
        end
    end)
rule_end()

-- ---------------------------------------------------------------------------
-- Plugin install helper
-- ---------------------------------------------------------------------------
-- Plugins are installed to lib/linux-wallpaperengine, where the engine looks for them (plugin.cpp).
rule("lwe.plugin")
    on_install(function (target)
        local plugindir = target:installdir("lib", "linux-wallpaperengine")
        os.mkdir(plugindir)
        os.cp(target:targetfile(), plugindir)
    end)
rule_end()

-- ---------------------------------------------------------------------------
-- Embedded shaders
-- ---------------------------------------------------------------------------
-- Vendored shader sources (third_party/) are embedded as C strings, so the binary needs no file at runtime.
rule("lwe.embed_shaders")
    on_load(function (target)
        local writeIfChanged = import("lwe.write_if_changed")
        local readText = import("lwe.read_text")
        local outdir = target:autogendir()
        os.mkdir(outdir)
        local function embed(source, include_name, variable, delimiter, patch)
            local text = readText(path.join(os.projectdir(), source))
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
rule_end()
