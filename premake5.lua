local ROOT_DIR = "./"
local APPFRAME_DIR = "./lib/AppFrame/"
local LIVEMOD_DIR = "./lib/LiveModFF7Core/"

-- References to other projects premake5.lua scripts.
includeexternal(APPFRAME_DIR)
includeexternal(LIVEMOD_DIR)

solution "LiveModFF7"
    startproject "LiveModFF7"

    configurations { "Release", "Debug" }
    platforms { "x64" }

    filter "platforms:x64"
        architecture "x86_64"

    filter "configurations:Release*"
        defines { "NDEBUG" }
        optimize "Speed"
        symbols "On"

    filter "configurations:Debug*"
        defines { "_DEBUG" }
        optimize "Debug"
        symbols "On"

    filter {}

project "LiveModFF7"
    kind "WindowedApp"
    language "C++"
    cppdialect "C++17"
    exceptionhandling "Off"
    rtti "Off"
    warnings "Default"
    characterset "ASCII"
    location ("build/" .. _ACTION)

    debugdir "./"

    defines {
        "_CRT_SECURE_NO_WARNINGS",
        "_CRT_NONSTDC_NO_DEPRECATE",
        "_USE_MATH_DEFINES",

        -- Exceptions are off, so the header-only libraries in lib/ need to be told.
        "CPPHTTPLIB_NO_EXCEPTIONS",
        "JSON_NOEXCEPTION",
    }

    includedirs {
        path.join(ROOT_DIR, "src/"),
        path.join(ROOT_DIR, "lib/"),
        path.join(LIVEMOD_DIR, "include/"),
        path.join(APPFRAME_DIR, "include/"),
    }

    files { 
        path.join(ROOT_DIR, "src/**.cpp"),
        path.join(ROOT_DIR, "src/**.c"),
        path.join(ROOT_DIR, "src/**.h")
    }

    removefiles {
        path.join(ROOT_DIR, "src/app/gui/GUI.cpp"),
        path.join(ROOT_DIR, "src/app/gui/imgui_impl_glfw.cpp"),
        path.join(ROOT_DIR, "src/app/gui/imgui_impl_glfw.h"),
        path.join(ROOT_DIR, "src/app/gui/imgui_impl_opengl2.cpp"),
        path.join(ROOT_DIR, "src/app/gui/imgui_impl_opengl2.h"),
    }

    links { 
        "AppFrame",
        "LiveModFF7Core",
    }
    appFrameLinks(APPFRAME_DIR)

    filter {}

group "lib"

project "AppFrame"
    appFrameProject(APPFRAME_DIR)
    location ("build/" .. _ACTION .. "/lib")

project "LiveModFF7Core"
    liveModProject(LIVEMOD_DIR)
    location ("build/" .. _ACTION .. "/lib")
