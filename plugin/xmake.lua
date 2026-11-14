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
            { nil, "no-pdb", "k", nil, "Leave DPLC.pdb out of the archive." },
            { nil, "full", "k", nil, "For players: also DPLC.esp and the holotape's fragment scripts (from esp/), as DPLC-<version>-full.zip." }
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
        for _, f in ipairs({ "roads.json", "zones.json", "balance.json", "road_pieces.json", "site_refs.json", "names.json", "sites.json" }) do
            os.cp(path.join(repo, "data", "DPLC", f), path.join(stage, "DPLC") .. "/")
        end
        local roots = { "F4SE", "DPLC" }
        local pex = path.join(repo, "out", "papyrus", "Scripts")
        if os.isdir(pex) then
            os.cp(pex, stage)
            -- Sources too, so the Creation Kit can show and edit the scripts.
            os.cp(path.join(repo, "papyrus", "Source", "User", "DPLC", "*.psc"),
                  path.join(stage, "Scripts", "Source", "User", "DPLC") .. "/")
            table.insert(roots, "Scripts")
        else
            cprint("${yellow}no compiled scripts${clear} (run `xmake dplc-papyrus` first)")
        end

        -- The command window (ui/, built by `xmake dplc-ui`).
        local swf = path.join(repo, "out", "ui", "DPLCMenu.swf")
        if os.isfile(swf) then
            os.cp(swf, path.join(stage, "Interface") .. "/")
            local map = path.join(repo, "out", "ui", "DPLC", "WorldMap.dds")
            if os.isfile(map) then
                os.cp(map, path.join(stage, "Interface", "DPLC") .. "/")
            end
            table.insert(roots, "Interface")
        else
            cprint("${yellow}no command window${clear} (run `xmake dplc-ui` first)")
        end

        -- A local install keeps the esp loose (the CK edits it in Data); a
        -- player needs it in the archive, with the CK-compiled terminal fragments.
        local name = "DPLC-" .. project.version()
        if option.get("full") then
            os.cp(path.join(repo, "esp", "DPLC.esp"), stage .. "/")
            os.cp(path.join(repo, "esp", "Scripts", "Fragments", "Terminals", "*.pex"),
                  path.join(stage, "Scripts", "Fragments", "Terminals") .. "/")
            os.cp(path.join(repo, "docs", "PLAYER_README.txt"), stage .. "/")
            table.join2(roots, { "DPLC.esp", "PLAYER_README.txt" })
            name = name .. "-full"
        end
        local zip = path.join(dist, name .. ".zip")
        os.tryrm(zip)
        -- Windows 10+ ships bsdtar, which writes zip files with -a.
        local argv = { "-a", "-c", "-f", zip, "-C", stage }
        table.join2(argv, roots)
        os.execv("tar", argv)
        cprint("${bright green}packed${clear} %s", zip)
        for _, f in ipairs(os.files(path.join(stage, "**"))) do
            print("  " .. path.relative(f, stage))
        end
    end)

-- `xmake dplc-papyrus --game="<Fallout 4 folder>"` (or set XSE_FO4_GAME_PATH):
-- compiles papyrus/Source/User/DPLC/*.psc with the Creation Kit's PapyrusCompiler.
-- Imports: our sources, F4SE's sources (Data/Scripts/Source), vanilla Base sources
-- extracted from the CK's Base.zip into out/papyrus-src/Base (never into the game).
-- Output: out/papyrus/Scripts/DPLC/*.pex
task("dplc-papyrus")
    set_menu({
        usage = "xmake dplc-papyrus [options]",
        description = "Compile the DPLC Papyrus scripts.",
        options = {
            { "g", "game", "kv", nil, "Fallout 4 install folder (default: XSE_FO4_GAME_PATH)." }
        }
    })
    on_run(function()
        import("core.base.option")
        import("utils.archive")

        local game = option.get("game") or os.getenv("XSE_FO4_GAME_PATH")
        if not game then
            raise("Pass --game=\"<Fallout 4 folder>\" or set XSE_FO4_GAME_PATH.")
        end
        local compiler = path.join(game, "Papyrus Compiler", "PapyrusCompiler.exe")
        if not os.isfile(compiler) then
            raise("%s not found. Install the Fallout 4 Creation Kit.", compiler)
        end

        local repo = path.directory(os.projectdir())
        local user = path.join(repo, "papyrus", "Source", "User")
        local f4se = path.join(game, "Data", "Scripts", "Source")
        local base = path.join(repo, "out", "papyrus-src", "Base")
        if not os.isfile(path.join(base, "Institute_Papyrus_Flags.flg")) then
            local zip = path.join(f4se, "Base", "Base.zip")
            if not os.isfile(zip) then
                raise("%s not found. Install the Fallout 4 Creation Kit.", zip)
            end
            print("extracting %s -> %s", zip, base)
            archive.extract(zip, base)
        end

        local out = path.join(repo, "out", "papyrus", "Scripts")
        os.mkdir(out)
        os.execv(compiler, {
            user, "-all",
            "-f=Institute_Papyrus_Flags.flg",
            "-i=" .. table.concat({ user, f4se, base }, ";"),
            "-o=" .. out
        })
        cprint("${bright green}compiled${clear} -> %s", out)
    end)

-- `xmake dplc-ui --game="<Fallout 4 folder>" --ffdec="<JPEXS FFDec folder>"` (or
-- XSE_FO4_GAME_PATH / FFDEC_PATH): builds the command window on the game's own
-- Workshop supply line menu. Takes Interface/Workshop_CaravanMenu.swf out of
-- "Fallout4 - Interface.ba2" with the Creation Kit's Archive2 (into out/vanilla-ui,
-- never into git), compiles ui/vanilla/scripts/Workshop_CaravanMenu.as into it with
-- FFDec and writes out/ui/DPLCMenu.swf (installed to Data/Interface by dplc-package).
task("dplc-ui")
    set_menu({
        usage = "xmake dplc-ui [options]",
        description = "Build the DPLC command window from the game's supply line menu.",
        options = {
            { "g", "game", "kv", nil, "Fallout 4 install folder (default: XSE_FO4_GAME_PATH)." },
            { nil, "ffdec", "kv", nil, "JPEXS FFDec folder (default: FFDEC_PATH)." }
        }
    })
    on_run(function()
        import("core.base.option")
        local game = option.get("game") or os.getenv("XSE_FO4_GAME_PATH")
        local ffdec = option.get("ffdec") or os.getenv("FFDEC_PATH")
        if not game or not ffdec then
            raise("Pass --game=\"<Fallout 4 folder>\" and --ffdec=\"<FFDec folder>\".")
        end
        local repo = path.directory(os.projectdir())
        local vanilla = path.join(repo, "out", "vanilla-ui")
        local base = path.join(vanilla, "Interface", "Workshop_CaravanMenu.swf")
        if not os.isfile(base) then
            local archive2 = path.join(game, "Tools", "Archive2", "Archive2.exe")
            if not os.isfile(archive2) then
                raise("%s not found. Install the Fallout 4 Creation Kit.", archive2)
            end
            os.mkdir(vanilla)
            os.execv(archive2, { path.join(game, "Data", "Fallout4 - Interface.ba2"), "-extract=" .. vanilla, "-quiet" })
        end
        local out = path.join(repo, "out", "ui")
        os.mkdir(out)
        local compiled = path.join(out, "DPLCMenu.code.swf")
        os.execv("java", { "-jar", path.join(ffdec, "ffdec-cli.jar"), "-importScript", base,
                           compiled, path.join(repo, "ui", "vanilla") })
        -- The war map's picture: the game's own "img://WorldMap" is only there while
        -- the Pip-Boy is open, so the Pip-Boy's map texture is taken out of the game's
        -- archive and put into the SWF as the bitmap class DPLCWarMapImage.
        local map = path.join(out, "DPLC", "WorldMap.dds")
        if not os.isfile(map) then
            os.mkdir(path.join(out, "DPLC"))
            os.execv("python", { "-I", path.join(repo, "tools", "esm", "ba2_dds.py"),
                                 path.join(game, "Data", "Fallout4 - Textures6.ba2"), path.join(out, "DPLC"), "pip-boy\\worldmap" })
            local got = path.join(out, "DPLC", "WorldMap_d.DDS")
            if os.isfile(got) then
                os.mv(got, map)
            end
        end
        -- (the water outlines in Workshop_CaravanMenu.as come from the same texture:
        -- tools/map/worldmap.py <dds> <png> ui/vanilla/scripts/Workshop_CaravanMenu.as)
        local png = path.join(out, "worldmap.png")
        os.execv("python", { "-I", path.join(repo, "tools", "map", "worldmap.py"), map, png })
        os.execv("python", { "-I", path.join(repo, "tools", "map", "swf_embed.py"), compiled,
                             path.join(out, "DPLCMenu.swf"), png, "DPLCWarMapImage" })
        os.rm(compiled)
        cprint("${bright green}built${clear} -> %s", path.join(out, "DPLCMenu.swf"))
    end)