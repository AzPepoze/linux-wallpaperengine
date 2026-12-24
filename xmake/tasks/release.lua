task("release")
    set_menu {
        usage = "xmake release",
        description = "Build the release binaries"
    }
    on_run(function ()
        print("--> Configuring release build...")
        os.execv("xmake", {"f", "-P", os.projectdir(), "-m", "release"})
        print("--> Building release binaries...")
        os.execv("xmake", {"build", "-P", os.projectdir()})
    end)
