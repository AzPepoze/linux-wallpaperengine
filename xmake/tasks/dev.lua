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
        os.execv("xmake", {"f", "-P", os.projectdir(), "-m", "debug"})
        print("--> Building debug binaries...")
        os.execv("xmake", {"build", "-P", os.projectdir()})
        local args = option.get("args") or {}
        local program = path.join(os.projectdir(), "bin/debug/linux-wallpaperengine")
        -- `try` returns the program's exit code instead of raising, so xmake adds no error line for a failed run.
        local code, reason = os.execv(program, args, {try = true})
        if not code then os.raise("cannot start " .. program .. ": " .. (reason or "unknown reason")) end
        os.exit(code)
    end)
