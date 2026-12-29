task("sandbox")
    set_menu {
        usage = "xmake sandbox",
        description = "Build the debug binary and launch the effect sandbox"
    }
    on_run(function ()
        print("--> Configuring debug build...")
        os.execv("xmake", {"f", "-P", os.projectdir(), "-m", "debug"})
        print("--> Building debug sandbox...")
        os.execv("xmake", {"build", "-P", os.projectdir(), "linux-wallpaperengine"})
        print("--> Launching sandbox...")
        local program = path.join(os.projectdir(), "bin/debug/linux-wallpaperengine")
        -- `try` returns the program's exit code instead of raising, so xmake adds no error line for a failed run.
        local code, reason = os.execv(program, {"--debug-sandbox"}, {try = true})
        if not code then os.raise("cannot start " .. program .. ": " .. (reason or "unknown reason")) end
        os.exit(code)
    end)
