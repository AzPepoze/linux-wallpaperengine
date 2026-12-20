-- ============================
-- Config
-- ============================

local OS_RELEASE_ENV = "LWE_OS_RELEASE"
local OS_RELEASE_FILE = "/etc/os-release"

local TOOLS = {"c++", "pkg-config", "git", "cmake", "curl"}
local MODULES = {
    "vulkan", "x11", "xcursor", "xi", "libavformat", "libavcodec", "libavutil",
    "libswscale", "libswresample", "libva", "libva-drm", "libdrm",
}

local DISTRO_IDS = {
    arch = {"arch"},
    debian = {"debian", "ubuntu"},
    fedora = {"fedora"},
    opensuse = {"opensuse", "opensuse-tumbleweed", "opensuse-leap", "suse"},
}

local PACKAGES = {
    arch = {
        "gcc", "pkgconf", "git", "cmake",
        "vulkan-icd-loader", "shader-slang",
        "libx11", "libxcursor", "libxi",
        "ffmpeg", "libva", "libdrm",
        "wayland", "wayland-protocols", "libxkbcommon",
        "systemd", "libxrandr", "qt6-webengine",
    },
    debian = {
        "build-essential", "pkg-config", "git", "cmake", "curl",
        "libvulkan-dev", "libx11-dev", "libxcursor-dev", "libxi-dev",
        "libavformat-dev", "libavcodec-dev", "libavutil-dev", "libswscale-dev", "libswresample-dev",
        "libva-dev", "libdrm-dev",
        "libwayland-dev", "wayland-protocols", "libxkbcommon-dev",
        "libsystemd-dev", "libxrandr-dev", "qt6-webengine-dev",
    },
    fedora = {
        "gcc-c++", "git", "pkgconf-pkg-config", "cmake", "curl",
        "vulkan-loader-devel",
        "libX11-devel", "libXcursor-devel", "libXi-devel",
        "libva-devel", "libdrm-devel",
        "wayland-devel", "wayland-protocols-devel", "libxkbcommon-devel",
        "systemd-devel", "libXrandr-devel", "qt6-qtwebengine-devel",
    },
    opensuse = {
        "gcc-c++", "git", "pkgconf-pkg-config", "cmake", "curl",
        "vulkan-devel",
        "libX11-devel", "libXcursor-devel", "libXi-devel",
        "libva-devel", "libdrm-devel",
        "wayland-devel", "wayland-protocols-devel", "libxkbcommon-devel",
        "systemd-devel", "libXrandr-devel",
        "qt6-webenginewidgets-devel", "qt6-webenginequick-devel",
    },
}

local FFMPEG_LIBS = {"libavcodec", "libavformat", "libavutil", "libswscale", "libswresample"}
local FEDORA_FFMPEG = "ffmpeg-devel"
local FEDORA_FFMPEG_FREE = "ffmpeg-free-devel"
local FEDORA_FFMPEG_PREVIEW = FEDORA_FFMPEG .. "|" .. FEDORA_FFMPEG_FREE
local FFMPEG_MAJOR_PLACEHOLDER = "<N>"
local RPM_FUSION_URLS = {
    "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-%s.noarch.rpm",
    "https://mirrors.rpmfusion.org/nonfree/fedora/rpmfusion-nonfree-release-%s.noarch.rpm",
}
local RPM_FUSION_REPOS = {"rpmfusion-free", "rpmfusion-nonfree"}

local MSG_ALL_INSTALLED = "All build libraries are installed."
local MSG_RUN_AGAIN = "Run the command above, then run xmake deps again."
local MSG_OTHER_DISTRO = "Install these with your package manager (pkg-config names shown)."
local MSG_INSTALL_QUESTION = "Install them now? [y/N] "
local MSG_RPM_QUESTION = "Enable RPM Fusion for full video support (H.264/HEVC)? [y/N] "
local MSG_RPM_WARNING = "Some video wallpapers (H.264/HEVC) may not play without RPM Fusion."
local MSG_PACKMAN = "Some video wallpapers (H.264/HEVC) may not play with openSUSE FFmpeg. For full codecs add Packman: https://en.opensuse.org/Additional_package_repositories"

-- ============================
-- Entry point
-- ============================

task("deps")
    set_menu {
        usage = "xmake deps [-y|--yes]",
        description = "Install the missing build tools and libraries for this distro",
        options = {
            {"y", "yes", "k", nil, "Install without asking"}
        }
    }
    on_run(function ()
        import("core.base.option")
        local find_program = import("lib.detect.find_program")

        local function unquote(value)
            local inner = value:match('^"(.*)"$') or value:match("^'(.*)'$")
            return inner or value
        end

        local function parseOsRelease(text)
            local values = {}
            for line in text:gmatch("[^\n]+") do
                local key, value = line:match("^([%w_]+)=(.*)$")
                if key then
                    values[key] = unquote(value)
                end
            end
            return values
        end

        local function readOsRelease()
            local path = os.getenv(OS_RELEASE_ENV) or OS_RELEASE_FILE
            if not os.isfile(path) then
                return {}
            end
            return parseOsRelease(io.readfile(path))
        end

        local function distroForId(id)
            if not id then
                return nil
            end
            for distro, ids in pairs(DISTRO_IDS) do
                if table.contains(ids, id) then
                    return distro
                end
            end
            return nil
        end

        local function commandExists(name)
            return find_program(name) ~= nil
        end

        local function moduleExists(name)
            local code = os.execv("pkg-config", {"--exists", name},
                {try = true, stdout = os.nuldev(), stderr = os.nuldev()})
            return code == 0
        end

        local function askYesNo(question)
            io.write(question)
            io.flush()
            local answer = (io.read("l") or ""):trim()
            return answer == "y" or answer == "Y"
        end

        local function runCommand(argv)
            local line = table.concat(argv, " ")
            print("--> " .. line)
            local code = os.execv(argv[1], table.slice(argv, 2), {try = true})
            if code ~= 0 then
                print("error: command failed: " .. line)
                os.exit(1)
            end
        end

        local function runCommands(commands)
            for _, argv in ipairs(commands) do
                runCommand(argv)
            end
        end

        local function ffmpegPackages(major)
            local packages = {}
            for _, lib in ipairs(FFMPEG_LIBS) do
                table.insert(packages, "ffmpeg-" .. major .. "-" .. lib .. "-devel")
            end
            return packages
        end

        local function repoEnabled(repolist, name)
            for line in repolist:gmatch("[^\n]+") do
                if line:match("^(%S+)") == name then
                    return true
                end
            end
            return false
        end

        local function rpmFusionEnabled()
            local repolist = os.iorunv("dnf", {"repolist", "--enabled"})
            for _, name in ipairs(RPM_FUSION_REPOS) do
                if not repoEnabled(repolist, name) then
                    return false
                end
            end
            return true
        end

        local function enableRpmFusion()
            local release = os.iorunv("rpm", {"-E", "%fedora"}):trim()
            local urls = {}
            for _, template in ipairs(RPM_FUSION_URLS) do
                table.insert(urls, string.format(template, release))
            end
            runCommand(table.join({"sudo", "dnf", "install", "-y"}, urls))
        end

        local function latestFfmpegMajor()
            local output = try { function ()
                return os.iorunv("zypper", {"--non-interactive", "search", "-t", "package", "libavcodec-devel"})
            end } or ""
            local latest = nil
            for major in output:gmatch("ffmpeg%-(%d+)%-libavcodec%-devel") do
                if latest == nil or tonumber(major) > tonumber(latest) then
                    latest = major
                end
            end
            if latest == nil then
                print("error: no ffmpeg-N-libavcodec-devel package found in the openSUSE repositories")
                os.exit(1)
            end
            return latest
        end

        local function archCommands()
            return {table.join({"sudo", "pacman", "-S", "--needed", "--noconfirm"}, PACKAGES.arch)}
        end

        local function debianCommands()
            return {
                {"sudo", "apt-get", "update"},
                table.join({"sudo", "apt-get", "install", "-y"}, PACKAGES.debian),
            }
        end

        local function fedoraCommands(ffmpeg)
            return {table.join({"sudo", "dnf", "install", "-y"}, PACKAGES.fedora, {ffmpeg})}
        end

        local function opensuseCommands(ffmpegList)
            return {table.join({"sudo", "zypper", "--non-interactive", "install"}, PACKAGES.opensuse, ffmpegList)}
        end

        local function commandsFor(distro, ffmpeg)
            if distro == "arch" then
                return archCommands()
            end
            if distro == "debian" then
                return debianCommands()
            end
            if distro == "fedora" then
                return fedoraCommands(ffmpeg)
            end
            return opensuseCommands(ffmpeg)
        end


        local function detectDistro()
            local release = readOsRelease()
            local distro = distroForId(release.ID)
            if distro then
                return distro
            end
            for word in (release.ID_LIKE or ""):gmatch("%S+") do
                distro = distroForId(word)
                if distro then
                    return distro
                end
            end
            return "other"
        end

        local function findMissing()
            local missing = {}
            for _, tool in ipairs(TOOLS) do
                if not commandExists(tool) then
                    table.insert(missing, tool)
                end
            end
            for _, module in ipairs(MODULES) do
                if not moduleExists(module) then
                    table.insert(missing, module)
                end
            end
            return missing
        end

        local function printMissing(missing)
            print("Missing: " .. table.concat(missing, " "))
        end

        -- The ffmpeg package shown before the prompt; openSUSE and Fedora pick the real one during install.
        local function previewFfmpeg(distro)
            if distro == "fedora" then
                return FEDORA_FFMPEG_PREVIEW
            end
            if distro == "opensuse" then
                return ffmpegPackages(FFMPEG_MAJOR_PLACEHOLDER)
            end
            return nil
        end

        local function printInstallCommands(distro)
            for _, argv in ipairs(commandsFor(distro, previewFfmpeg(distro))) do
                print(table.concat(argv, " "))
            end
        end

        local function chooseFedoraFfmpeg(assumeYes)
            if rpmFusionEnabled() then
                return FEDORA_FFMPEG
            end
            if not assumeYes and askYesNo(MSG_RPM_QUESTION) then
                enableRpmFusion()
                return FEDORA_FFMPEG
            end
            print(MSG_RPM_WARNING)
            return FEDORA_FFMPEG_FREE
        end

        local function resolveFfmpeg(distro, assumeYes)
            if distro == "fedora" then
                return chooseFedoraFfmpeg(assumeYes)
            end
            if distro == "opensuse" then
                return ffmpegPackages(latestFfmpegMajor())
            end
            return nil
        end

        local function installPackages(distro, assumeYes)
            local ffmpeg = resolveFfmpeg(distro, assumeYes)
            runCommands(commandsFor(distro, ffmpeg))
            if distro == "opensuse" then
                print(MSG_PACKMAN)
            end
        end

        local function main(assumeYes)
            local distro = detectDistro()
            local missing = findMissing()
            if #missing == 0 then
                print(MSG_ALL_INSTALLED)
                return
            end
            printMissing(missing)
            if distro == "other" then
                print(MSG_OTHER_DISTRO)
                os.exit(1)
            end
            printInstallCommands(distro)
            if not assumeYes and not askYesNo(MSG_INSTALL_QUESTION) then
                print(MSG_RUN_AGAIN)
                os.exit(1)
            end
            installPackages(distro, assumeYes)
            local stillMissing = findMissing()
            if #stillMissing > 0 then
                printMissing(stillMissing)
                os.exit(1)
            end
            print(MSG_ALL_INSTALLED)
        end

        main(option.get("yes"))
    end)
