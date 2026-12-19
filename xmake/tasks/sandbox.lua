task("sandbox")
    set_menu {
        usage = "xmake sandbox",
        description = "Build the debug binary and launch the effect sandbox"
    }
    on_run(function ()
        print("--> Configuring debug build...")
        os.exec("xmake f -m debug")
        print("--> Building debug sandbox...")
        os.exec("xmake build linux-wallpaperengine")
        print("--> Launching sandbox...")
        os.exec("bin/debug/linux-wallpaperengine --sandbox")
    end)
