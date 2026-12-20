-- The task reads -y/--yes from xmake's common options, so it declares no options of its own.
task("deps")
    set_menu {
        usage = "xmake deps [-y|--yes]",
        description = "Install the missing build tools and libraries for this distro",
        options = {}
    }
    on_run(function ()
        import("core.base.option")
        local installDeps = import("lwe.deps")
        installDeps(option.get("yes"))
    end)
