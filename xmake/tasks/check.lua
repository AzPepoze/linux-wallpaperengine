task("check")
    set_menu {
        usage = "xmake check",
        description = "Run fast static analysis (cppcheck)"
    }
    on_run(function ()
        print("--> Running static analysis (cppcheck)...")
        os.execv("sh", {"-c", "cppcheck -j 8 --quiet --enable=warning --error-exitcode=1 " ..
                             "'-D__has_feature(x)=0' " ..
                             "--suppress=preprocessorErrorDirective " ..
                             "--suppress=uninitMemberVarNoCtor " ..
                             "src/"})
        print("All checks passed!")
    end)
