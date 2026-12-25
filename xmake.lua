-- CommonLibF4 is downloaded into lib/commonlibf4 by the GitHub workflow
includes("lib/commonlibf4")

set_project("ExitWound")
set_version("0.9.0")
set_license("GPL-3.0")
set_languages("c++23")
set_warnings("allextra")

add_rules("mode.debug", "mode.releasedbg")
set_defaultmode("releasedbg")

target("ExitWound")
    add_rules("commonlibf4.plugin", {
        name = "ExitWound",
        author = "jwvdqx",
        description = "Exit Wound - cinematic killcams for Fallout 4"
    })
    add_files("src/main.cpp")
    add_headerfiles("src/pch.h", "src/core/*.h", "src/fo4/*.h")
    add_includedirs("src")
    set_pcxxheader("src/pch.h")
    -- MCM menu + default settings
    add_installfiles("res/mcm/config.json", { prefixdir = "MCM/Config/ExitWound" })
    add_installfiles("res/mcm/settings.ini", { prefixdir = "MCM/Config/ExitWound" })
    -- the widescreen bars overlay (an empty movie the bars are drawn on; made by tools/make_bars_swf.py)
    add_installfiles("res/interface/ExitWoundBars.swf", { prefixdir = "Interface" })

-- Unit tests for the camera maths (src/core). Run by the workflow: xmake build exitwound_tests && xmake run exitwound_tests
target("exitwound_tests")
    set_kind("binary")
    set_default(false)
    add_files("tests/test_shot.cpp")
