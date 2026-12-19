add_rules("mode.debug", "mode.release", "mode.asan", "mode.ubsan")
set_languages("cxx20")
-- Every mode uses clang and lld; release adds ThinLTO in xmake/engine.lua.
set_toolchains("clang")
add_ldflags("-fuse-ld=lld")
add_shflags("-fuse-ld=lld")
add_moduledirs("xmake/modules")
set_policy("check.auto_ignore_flags", false)
add_rules("plugin.compile_commands.autoupdate", {outputdir = "."})

includes("xmake/rules.lua", "xmake/packages.lua", "xmake/deps.lua", "xmake/engine.lua", "xmake/plugins.lua", "xmake/sources.lua", "xmake/tests.lua", "xmake/tools.lua")
includes("xmake/tasks/*.lua")
