-- F4SE plugin build (Windows / MSVC only), on libxse CommonLibF4.
-- CommonLibF4 lives in lib/commonlibf4 as a git submodule; see plugin/README.md.
-- The core is still a CMake project for tests; here its sources are compiled in.

set_xmakever("3.0.0")

includes("lib/commonlibf4")

set_project("DPLC")
set_version("0.1.0")
set_languages("c++23")
set_warnings("allextra")
set_encodings("utf-8")

add_rules("mode.debug", "mode.releasedbg")
set_defaultmode("releasedbg")

target("dplc_core")
    set_kind("static")
    add_files("../core/src/*.cpp")
    add_headerfiles("../core/include/(dplc/*.hpp)")
    add_includedirs("../core/include", { public = true })
    add_includedirs("../third_party")

target("DPLC")
    add_rules("commonlibf4.plugin", {
        name = "DPLC",
        author = "aomzamoodkung",
        description = "Dynamic Faction Patrol & Logistics Commander"
    })
    add_deps("dplc_core")
    add_files("src/*.cpp")
    add_headerfiles("src/*.hpp")
    add_includedirs("src")
    add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN")
