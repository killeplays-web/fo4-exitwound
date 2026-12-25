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

-- WeaponFOV (Pip-Boy safe): a separate small plugin, a drop-in replacement for WeaponFOV 0.1.0 that keeps
-- the game's own first-person field of view for the Pip-Boy. Not part of Exit Wound.
target("WeaponFOV")
    set_version("0.3.0")
    add_rules("commonlibf4.plugin", {
        name = "WeaponFOV",
        author = "jwvdqx",
        description = "WeaponFOV - first-person weapon field of view, never applied to the Pip-Boy"
    })
    add_files("tools/weaponfov/main.cpp")
    set_default(false)  -- built in its own workflow step

-- CombatAimFix: a separate small plugin that stops the companion combat cleanup crash
-- (CombatProjectileAimController holding a freed weapon node). Not part of Exit Wound.
target("CombatAimFix")
    set_version("1.1.0")
    add_rules("commonlibf4.plugin", {
        name = "CombatAimFix",
        author = "jwvdqx",
        description = "CombatAimFix - stops the aim controller cleanup crash (freed weapon node)"
    })
    add_files("tools/aimfix/main.cpp")
    set_default(false)  -- built in its own workflow step

-- Unit tests for the camera maths (src/core). Run by the workflow: xmake build exitwound_tests && xmake run exitwound_tests
target("exitwound_tests")
    set_kind("binary")
    set_default(false)
    add_files("tests/test_shot.cpp")
