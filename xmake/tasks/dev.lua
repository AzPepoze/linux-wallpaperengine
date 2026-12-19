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
        os.exec("xmake f -m debug")
        print("--> Building debug binaries...")
        os.exec("xmake build")
        local args = option.get("args") or {}
        os.execv(path.join(os.projectdir(), "bin/debug/linux-wallpaperengine"), args)
    end)
