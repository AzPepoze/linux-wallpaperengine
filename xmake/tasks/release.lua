task("release")
    set_menu {
        usage = "xmake release",
        description = "Build the release binaries"
    }
    on_run(function ()
        print("--> Configuring release build...")
        os.exec("xmake f -m release")
        print("--> Building release binaries...")
        os.exec("xmake build")
    end)
