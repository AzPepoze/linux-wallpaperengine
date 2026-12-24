task("format")
    set_menu {
        usage = "xmake format",
        description = "Format all source files"
    }
    on_run(function ()
        print("--> Formatting files...")
        os.execv("sh", {"-c", "find src -name '*.[ch]*' | xargs clang-format -i"})
        print("Done!")
    end)
