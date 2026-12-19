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
        os.execv(path.join(os.projectdir(), "bin/debug/linux-wallpaperengine"), {"--sandbox"})
    end)
