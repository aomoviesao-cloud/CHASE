Scriptname DPLC:Commander3D Hidden
{The field commander in person (2026-11-21): when a 3D battle starts and Preston Garvey or
 Ronnie Shaw leads, their own reference comes to fight beside our men, but only when
 nothing else needs them (not a companion, not in a scene or a Minutemen quest, not
 fighting where they are). Essential in the game: down in the fight = wounded in the war
 (out for a few days), never killed. After the battle they go back to where they stood,
 moved only once the player cannot see them.}

Function BringIn(DPLC:Controller ctl, int aiBattle) global
    if ctl.PCmdActor  ; still out from another battle
        return
    endif
    int who = ctl.PCommanderNow
    if who != 1 && who != 2
        return
    endif
    string name = DPLC:HolotapeUI.CommanderName(ctl)
    if DPLC:Plugin.CommanderWounded()
        DPLC:Plugin.NoteDiagnostic("Field commander " + name + " stays home: wounded")
        return
    endif
    Actor a = CommanderRef(ctl, who)
    string why = WhyNot(ctl, a)
    if why != ""
        DPLC:Plugin.NoteDiagnostic("Field commander " + name + " stays home: " + why)
        return
    endif
    ObjectReference marker = ctl.PBattle3DMarker
    ctl.PCmdHome = None
    if a.GetDistance(marker) > ctl.CMD_HOME_UNSEEN
        ; where they stood, to go back to (persistent: the cell unloads meanwhile)
        ctl.PCmdHome = a.PlaceAtMe(ctl.XMarkerHeading, 1, true)
        float side = ctl.PBattle3DOurSide
        a.MoveTo(marker, ctl.CMD_JOIN_DIST * Math.Sin(side), ctl.CMD_JOIN_DIST * Math.Cos(side), 0.0)
        DPLC:Ground.Settle(a)
    endif
    ctl.PCmdActor = a
    ctl.PCmdBattle = aiBattle
    ctl.PCmdDown = false
    ArmUp(ctl, a, who)
    Attack(ctl, a)
    Debug.Notification(name + " leads the men in person.")
    DPLC:Plugin.NoteDiagnostic("Field commander " + name + " joins battle #" + aiBattle)
EndFunction

; Every tick while one is out: down in the fight = wounded; kept in the fight; after it,
; home again unseen.
Function Watch(DPLC:Controller ctl) global
    Actor a = ctl.PCmdActor
    if !a
        return
    endif
    int battle = ctl.PBattle3DId
    if battle != 0 && battle == ctl.PCmdBattle
        if a.IsBleedingOut()
            if !ctl.PCmdDown
                ctl.PCmdDown = true
                DPLC:Plugin.WoundCommander()  ; its event tells the player
            endif
        elseif !a.IsInCombat()
            Attack(ctl, a)
            ; he leads from the front (seen 2026-11-21 at Faneuil Hall: he stayed at the back)
            ObjectReference marker = ctl.PBattle3DMarker
            if marker && a.GetDistance(marker) > ctl.CMD_FRONT
                Var[] args = new Var[2]
                args[0] = marker
                args[1] = 1.0  ; run
                a.CallFunctionNoWait("PathToReference", args)
            endif
        endif
        return
    endif
    if ctl.PCmdBattle > 0  ; the battle just ended: back to their own ways
        ctl.PCmdBattle = -1
        a.EvaluatePackage()
    endif
    ObjectReference home = ctl.PCmdHome
    if !home  ; they fought where they live
        Clear(ctl)
        return
    endif
    bool unseen = !ctl.PTickOutdoors || !a.Is3DLoaded() || DPLC:WorldData.Me(ctl).GetDistance(a) > ctl.CMD_HOME_UNSEEN
    if unseen && !a.IsInCombat()
        a.MoveTo(home)
        a.EvaluatePackage()
        home.Delete()
        DPLC:Plugin.NoteDiagnostic("Field commander " + DPLC:HolotapeUI.CommanderName(ctl) + " is home again")
        Clear(ctl)
    endif
EndFunction

Function Clear(DPLC:Controller ctl) global
    ctl.PCmdActor = None
    ctl.PCmdHome = None
    ctl.PCmdBattle = 0
    ctl.PCmdDown = false
EndFunction

Actor Function CommanderRef(DPLC:Controller ctl, int aiWho) global
    int id = ctl.PRESTON_REF
    if aiWho == 2
        id = ctl.RONNIE_REF
    endif
    return Game.GetFormFromFile(id, "Fallout4.esm") as Actor
EndFunction

; Why they cannot come now ("" = they can).
string Function WhyNot(DPLC:Controller ctl, Actor akWho) global
    if !akWho
        return "not found"
    elseif akWho.IsDead()
        return "dead"
    elseif akWho.IsDisabled()
        return "not in the world yet"
    elseif !ctl.PTickOutdoors
        return "the player is indoors"
    endif
    Faction companions = Game.GetFormFromFile(ctl.CURRENT_COMPANION_FACTION, "Fallout4.esm") as Faction
    if (companions && akWho.IsInFaction(companions)) || akWho.IsPlayerTeammate()
        return "travelling with the player"
    elseif akWho.IsInScene() || akWho.IsInDialogueWithPlayer() || akWho.IsDoingFavor()
        return "busy in a scene"
    elseif akWho.IsInCombat()
        return "fighting where they are"
    elseif QuestNeedsThem(ctl)
        return "a Minutemen quest needs them now"
    endif
    return ""
EndFunction

; The quests that use Preston or Ronnie where they are (moving them away could stall it).
bool Function QuestNeedsThem(DPLC:Controller ctl) global
    int[] ids = new int[5]
    ids[0] = ctl.MIN02_TAKING_INDEPENDENCE
    ids[1] = ctl.MIN03_OLD_GUNS
    ids[2] = ctl.MINDEFENDCASTLE_DEFEND_THE_CASTLE
    ids[3] = ctl.MQ302MIN_NUCLEAR_OPTION
    ids[4] = ctl.MINDESTBOS_WITH_OUR_POWERS_COMBINED
    int i = 0
    while i < ids.Length
        Quest q = Game.GetFormFromFile(ids[i], "Fallout4.esm") as Quest
        if q && q.IsRunning() && !q.IsCompleted()
            return true
        endif
        i += 1
    endwhile
    return false
EndFunction

; Seen 2026-11-21 at Faneuil Hall: Preston came with no gun in his hands (his musket can
; be gone from his inventory, taken while he was a companion). His own musket for him, a
; laser musket for Ronnie, and cells for it, if none is in hand.
Function ArmUp(DPLC:Controller ctl, Actor akWho, int aiWho) global
    if akWho.GetEquippedWeapon()
        return
    endif
    int gunId = 0x0001DACF  ; LaserMusket
    if aiWho == 1
        gunId = 0x00062AA6  ; CompPrestonLaserMusket
    endif
    Weapon gun = Game.GetFormFromFile(gunId, "Fallout4.esm") as Weapon
    Ammo cells = Game.GetFormFromFile(0x000C1897, "Fallout4.esm") as Ammo  ; AmmoFusionCell
    if !gun
        return
    endif
    if akWho.GetItemCount(gun) == 0
        akWho.AddItem(gun, 1, true)
    endif
    if cells && akWho.GetItemCount(cells) < 30
        akWho.AddItem(cells, 30, true)
    endif
    akWho.EquipItem(gun, false, true)
    DPLC:Plugin.NoteDiagnostic("Field commander had no gun in hand: armed")
EndFunction

Function Attack(DPLC:Controller ctl, Actor akWho) global
    Actor[] enemies = ctl.PEnemy3D
    int k = 0
    while enemies && k < enemies.Length
        Actor foe = enemies[k]
        if foe && !foe.IsDead()
            akWho.StartCombat(foe)
            return
        endif
        k += 1
    endwhile
EndFunction
