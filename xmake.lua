-- One DLL for SE 1.5.97, AE 1.6.x/1.7.x and VR 1.4.15: CommonLibSSE-NG picks the right addresses at runtime.
set_config("skyrim_se", true)
set_config("skyrim_ae", true)
set_config("skyrim_vr", true)

-- OpenVR 1.0.15 headers, the version CommonLibSSE-NG pins as a submodule of its own (needed for VR).
package("openvr-headers")
    set_kind("library", { headeronly = true })
    set_homepage("https://github.com/ValveSoftware/openvr")
    set_description("OpenVR SDK 1.0.15 headers matching CommonLibSSE-NG")
    set_license("BSD-3-Clause")
    add_urls("https://github.com/ValveSoftware/openvr.git")
    add_versions("1.0.15", "60eb187801956ad277f1cae6680e3a410ee0873b")
    on_install(function(package)
        os.cp("headers/*.h", package:installdir("include"))
    end)
package_end()
add_requires("openvr-headers 1.0.15")

-- include subprojects
includes("lib/commonlibsse-ng")
target("commonlibsse-ng")
    add_packages("openvr-headers", { public = true })
target_end()

-- set project constants
set_project("Dovahmon")
set_version("1.0.0")
set_license("GPL-3.0-or-later")
set_languages("c++23")
set_warnings("allextra")

-- add common rules
add_rules("mode.debug", "mode.release", "mode.releasedbg")
add_rules("plugin.vsxmake.autoupdate")

-- define targets
target("Dovahmon")
    add_rules("commonlibsse-ng.plugin", {
        name = "Dovahmon",
        author = "hasaryo",
        description = "Capture, store and summon rideable dragons"
    })

    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/pch.h")

    -- Compile the Papyrus helper and copy everything into the MO2 mod folder.
    -- Edit these two paths if yours differ; missing ones are skipped.
    after_build(function (target)
        local skyrim_dir = [[F:\SteamLibrary\steamapps\common\Skyrim Special Edition]]
        local deploy_dir = [[F:\Facti\mods\Dovahmon]]

        local pex_dir = path.join(os.projectdir(), "build", "pex")
        local compiler = path.join(skyrim_dir, "Papyrus Compiler", "PapyrusCompiler.exe")
        if os.isfile(compiler) then
            os.mkdir(pex_dir)
            -- The compiler fails outright on a missing import folder, so pass only those that exist.
            local imports = {}
            for _, dir in ipairs({
                path.join(os.projectdir(), "scripts", "Source"),
                path.join(skyrim_dir, "Data", "Scripts", "Source"),  -- SKSE sources
                path.join(skyrim_dir, "Data", "Source", "Scripts"),  -- vanilla + DLC sources
                "F:/Facti/Game Root/Data/source/scripts"             -- MO2 game root copy (fallback)
            }) do
                if os.isdir(dir) then
                    table.insert(imports, dir)
                end
            end
            imports = table.concat(imports, ";")
            os.execv(compiler, {
                path.join(os.projectdir(), "scripts", "Source", "DovahmonUtil.psc"),
                "-f=TESV_Papyrus_Flags.flg", "-i=" .. imports, "-o=" .. pex_dir, "-op", "-q"
            })
            -- The compiler writes this PC's user and computer name into the PEX header. Mask both, keeping their length.
            -- Layout: 16 bytes, then source name, user name and computer name, each with a 2-byte length in front.
            local pex = path.join(pex_dir, "DovahmonUtil.pex")
            local data = io.readfile(pex, {encoding = "binary"})
            local pos = 17
            for i = 1, 3 do
                local length = data:byte(pos) * 256 + data:byte(pos + 1)
                if i > 1 then
                    data = data:sub(1, pos + 1) .. ("x"):rep(length) .. data:sub(pos + 2 + length)
                end
                pos = pos + 2 + length
            end
            io.writefile(pex, data, {encoding = "binary"})
        else
            print("Note: Papyrus compiler not found, skipping DovahmonUtil.pex: " .. compiler)
        end

        if not os.isdir(path.directory(deploy_dir)) then
            print("Note: MO2 mods folder not present, skipping deploy: " .. deploy_dir)
            return
        end
        local plugin_dir = path.join(deploy_dir, "SKSE", "Plugins")
        local script_dir = path.join(deploy_dir, "Scripts")
        os.mkdir(plugin_dir)
        os.mkdir(script_dir)

        os.cp(target:targetfile(), plugin_dir)
        if os.isfile(target:symbolfile()) then
            os.cp(target:symbolfile(), plugin_dir)
        end
        -- keep the player's own INI edits across rebuilds
        if not os.isfile(path.join(plugin_dir, "Dovahmon.ini")) then
            os.cp(path.join(os.projectdir(), "config", "Dovahmon.ini"), plugin_dir)
        end
        -- translator template: ours, always refreshed (the DLL never reads it)
        os.cp(path.join(os.projectdir(), "config", "Dovahmon_Translation_Template.ini"), plugin_dir)
        -- PT-BR ships as its own MO2 mod so it can be toggled on its own
        local ptbr_dir = path.join(path.directory(deploy_dir), "Dovahmon - PT-BR", "SKSE", "Plugins")
        os.mkdir(ptbr_dir)
        os.cp(path.join(os.projectdir(), "translations", "pt-br", "Dovahmon_Translation.ini"), ptbr_dir)
        local pex = path.join(pex_dir, "DovahmonUtil.pex")
        if os.isfile(pex) then
            os.cp(pex, script_dir)
        end
        print("Deployed to " .. deploy_dir)
    end)
