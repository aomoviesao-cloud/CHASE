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
    set_kind("shared")  -- the plugin rule sets this too; tasks read it before rules load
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

-- `xmake dplc-package` (after `xmake build`): mod archive for Vortex / MO2 whose
-- root is the game's Data folder. Output: out/dist/DPLC-<version>.zip
task("dplc-package")
    set_menu({
        usage = "xmake dplc-package [options]",
        description = "Pack DPLC.dll and Data/DPLC/*.json into a mod archive.",
        options = {
            { nil, "no-pdb", "k", nil, "Leave DPLC.pdb out of the archive." }
        }
    })
    on_run(function()
        import("core.base.option")
        import("core.project.config")
        import("core.project.project")
        config.load()

        local target = project.target("DPLC")
        local dll = target:targetfile()
        if not os.isfile(dll) then
            raise("%s not found. Run `xmake build` first.", dll)
        end

        local repo = path.directory(os.projectdir())
        local dist = path.join(repo, "out", "dist")
        local stage = path.join(dist, "DPLC")
        os.tryrm(stage)
        os.cp(dll, path.join(stage, "F4SE", "Plugins") .. "/")
        if not option.get("no-pdb") then
            os.cp(target:symbolfile(), path.join(stage, "F4SE", "Plugins") .. "/")
        end
        for _, f in ipairs({ "roads.json", "zones.json", "balance.json" }) do
            os.cp(path.join(repo, "data", "DPLC", f), path.join(stage, "DPLC") .. "/")
        end

        local zip = path.join(dist, "DPLC-" .. project.version() .. ".zip")
        os.tryrm(zip)
        -- Windows 10+ ships bsdtar, which writes zip files with -a.
        os.execv("tar", { "-a", "-c", "-f", zip, "-C", stage, "F4SE", "DPLC" })
        cprint("${bright green}packed${clear} %s", zip)
        for _, f in ipairs(os.files(path.join(stage, "**"))) do
            print("  " .. path.relative(f, stage))
        end
    end)
