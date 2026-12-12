-- Mikesh's Game of Life 3D - build configuration
-- raylib (GLFW backend) and raygui, both downloaded from GitHub (master)
-- Platforms: Windows x64 (MSYS2 make or Visual Studio), macOS (ARM64/x64),
-- Linux x64
--
-- Usage (from this build/ directory):
--   macOS:    ./premake5.osx gmake     then  make config=debug_arm64  (in ..)
--   Linux:    ./premake5 gmake         then  make config=debug_x64
--   Windows:  premake5.exe gmake       then  mingw32-make config=debug_x64
--             premake5.exe vs2022      then  open the .sln
--   ./premake5.osx ecc                 compile_commands.json for clangd

require "ecc/ecc" -- Export Compile Commands for clangd

--------------------------------------------------------------------------------
-- Configuration
--------------------------------------------------------------------------------

-- Paths (relative to the build/ directory)
RAYLIB_DIR = "external/raylib-master"
RAYGUI_DIR = "external/raygui-master"

-- The shaders of the game need at least OpenGL 3.3
newoption {
    trigger = "graphics",
    value = "OPENGL_VERSION",
    description = "OpenGL version for raylib",
    allowed = {
        { "opengl33", "OpenGL 3.3" },
        { "opengl43", "OpenGL 4.3" },
    },
    default = "opengl33"
}

--------------------------------------------------------------------------------
-- Download raylib
--------------------------------------------------------------------------------

local function download_progress(total, current)
    local ratio = math.min(math.max(current / total, 0), 1)
    print(string.format("Download progress (%d%%/100%%)", math.floor(ratio * 100)))
end

-- Download the master branch of a GitHub repository into external/<name>-master
-- (delete the folder to get a newer version)
local function setup_github_master(repo, name)
    os.chdir("external")

    local folder = name .. "-master"
    local archive = folder .. ".zip"
    if not os.isdir(folder) then
        if not os.isfile(archive) then
            print("Downloading " .. name .. " from GitHub...")
            local result, code = http.download(
                "https://github.com/" .. repo .. "/archive/refs/heads/master.zip",
                archive,
                { progress = download_progress }
            )
            if code ~= 200 then
                os.remove(archive)
                os.chdir("..")
                error("Failed to download " .. name .. " (" .. tostring(result) .. ")")
            end
        end
        print("Extracting " .. name .. "...")
        zip.extract(archive, os.getcwd())
        os.remove(archive)
    else
        print(name .. " found in external/" .. folder)
    end

    os.chdir("..")
end

if not os.isdir("build_files") then os.mkdir("build_files") end
if not os.isdir("external") then os.mkdir("external") end

-- Only when actually generating build files (not for --help and similar)
if _ACTION ~= nil then
    setup_github_master("raysan5/raylib", "raylib")
    setup_github_master("raysan5/raygui", "raygui")
end

--------------------------------------------------------------------------------
-- Workspace
--------------------------------------------------------------------------------

-- Named after the repository folder, e.g. "Mikesh-s-Game-of-Life"
local workspaceName = path.getbasename(path.getdirectory(os.getcwd()))

workspace(workspaceName)
    location "../"
    configurations { "Debug", "Release" }
    platforms { "x64", "ARM64" }
    defaultplatform "x64"
    startproject(workspaceName)

    filter "platforms:x64"
        architecture "x86_64"

    filter "platforms:ARM64"
        architecture "ARM64"

    filter "configurations:Debug"
        defines { "DEBUG" }
        symbols "On"
        runtime "Debug"

    filter "configurations:Release"
        defines { "NDEBUG" }
        optimize "Speed"
        symbols "Off"
        runtime "Release"

    filter { "configurations:Release", "action:vs*" }
        linktimeoptimization "On"
        staticruntime "On"

    filter "options:graphics=opengl33"
        defines { "GRAPHICS_API_OPENGL_33" }

    filter "options:graphics=opengl43"
        defines { "GRAPHICS_API_OPENGL_43" }

    filter {}

--------------------------------------------------------------------------------
-- Game
--------------------------------------------------------------------------------

project(workspaceName)
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++17"
    cdialect "C17"
    location "build_files/"
    targetdir "../bin/%{cfg.buildcfg}"

    files {
        "../src/**.c",
        "../src/**.cpp",
        "../src/**.h",
        "../src/**.hpp"
    }

    includedirs { "../src" }
    -- Third party headers as system headers: their warnings are not ours
    externalincludedirs {
        RAYLIB_DIR .. "/src",
        RAYGUI_DIR .. "/src",
        RAYGUI_DIR .. "/styles/cyber"
    }

    links { "raylib" }
    dependson { "raylib" }

    warnings "Extra"

    -- The simulation is the hot path: optimized even in Debug builds,
    -- otherwise large grids get several times slower. (MSVC is left alone,
    -- /O2 conflicts with its Debug runtime checks.)
    filter { "files:../src/automaton.cpp", "configurations:Debug", "action:not vs*" }
        buildoptions { "-O2" }

    -- raygui is third party code: no warnings
    filter { "files:../src/raygui_impl.c", "action:not vs*" }
        buildoptions { "-w" }

    filter { "files:../src/raygui_impl.c", "action:vs*" }
        buildoptions { "/W0" }

    ------------------------------------
    -- Windows
    ------------------------------------
    filter "system:windows"
        links { "winmm", "gdi32", "opengl32" }

    filter { "system:windows", "configurations:Release", "action:gmake*" }
        kind "WindowedApp"
        linkoptions { "-static-libgcc", "-static-libstdc++", "-static", "-Wl,--subsystem,windows" }

    filter { "system:windows", "configurations:Release", "action:vs*" }
        kind "WindowedApp"
        entrypoint "mainCRTStartup"

    filter { "system:windows", "action:vs*" }
        defines { "_CRT_SECURE_NO_WARNINGS" }
        characterset "Unicode"
        buildoptions { "/Zc:__cplusplus", "/utf-8" }
        debugdir "%{cfg.targetdir}"

    ------------------------------------
    -- macOS
    ------------------------------------
    filter "system:macosx"
        links {
            "OpenGL.framework",
            "Cocoa.framework",
            "IOKit.framework",
            "CoreFoundation.framework",
            "CoreAudio.framework",
            "CoreVideo.framework",
            "AudioToolbox.framework",
            "QuartzCore.framework" -- CAMetalLayer, used by newer GLFW
        }
        buildoptions { "-mmacosx-version-min=11.0" }
        linkoptions { "-mmacosx-version-min=11.0" }
        xcodebuildsettings { ["MACOSX_DEPLOYMENT_TARGET"] = "11.0" }
        disablewarnings { "deprecated-declarations" }

    ------------------------------------
    -- Linux
    ------------------------------------
    filter "system:linux"
        links { "pthread", "GL", "m", "dl", "rt", "X11" }

    filter {}

    ------------------------------------
    -- Copy the assets next to the binary
    ------------------------------------
    filter "action:gmake*"
        -- gmake on Windows runs in MSYS2, where cp and mkdir exist too
        postbuildcommands {
            "mkdir -p %{cfg.targetdir}/assets",
            "cp -Rf %{wks.location}/assets/. %{cfg.targetdir}/assets/"
        }

    filter "action:vs*"
        postbuildcommands {
            "{COPYDIR} %{wks.location}assets %{cfg.targetdir}\\assets"
        }

    filter {}

    vpaths {
        ["Header Files/*"] = { "../src/**.h", "../src/**.hpp" },
        ["Source Files/*"] = { "../src/**.c", "../src/**.cpp" }
    }

--------------------------------------------------------------------------------
-- raylib static library (GLFW backend)
--------------------------------------------------------------------------------

project "raylib"
    kind "StaticLib"
    language "C"
    location "build_files/"
    targetdir "../bin/%{cfg.buildcfg}"
    warnings "Off"

    defines { "PLATFORM_DESKTOP_GLFW" }

    files {
        RAYLIB_DIR .. "/src/*.h",
        RAYLIB_DIR .. "/src/*.c"
    }

    -- Platform cores are included by rcore.c itself
    removefiles { RAYLIB_DIR .. "/src/rcore_*.c" }

    includedirs {
        RAYLIB_DIR .. "/src",
        RAYLIB_DIR .. "/src/external/glfw/include"
    }

    vpaths {
        ["Header Files"] = { RAYLIB_DIR .. "/src/**.h" },
        ["Source Files"] = { RAYLIB_DIR .. "/src/**.c" }
    }

    filter { "system:windows", "action:vs*" }
        defines { "_CRT_SECURE_NO_WARNINGS" }
        characterset "Unicode"
        buildoptions { "/Zc:__cplusplus" }

    -- GLFW's Cocoa code is Objective-C
    filter "system:macosx"
        buildoptions { "-mmacosx-version-min=11.0" }

    filter { "system:macosx", "files:" .. RAYLIB_DIR .. "/src/rglfw.c" }
        compileas "Objective-C"

    filter "system:linux"
        defines { "_GLFW_X11" }
        buildoptions { "-fPIC" }

    filter {}
