Scriptname DPLC:Holotape extends Terminal
{The C.H.A.S.E. holotape's menus (TERM records DPLC_Holotape*, docs/CK_SETUP.md part C).
 Attach this script to every one of them and set MenuPage on each. The CK numbers
 menu items 1, 2, 3... in the order they were added, so the order in the guide matters.
 The work is done by DPLC:Controller (orders, markers) and DPLC:Terminal (reports).
 Plain system text for now: the writer's pages come later.}

Quest Property DPLC_Controller Auto Const Mandatory
int Property MenuPage = 0 Auto Const
{0 DPLC_HolotapeMain, 1 DPLC_HolotapeOrders, 2 DPLC_HolotapeBattles, 3 DPLC_HolotapeReports}

; Actions by code (page offset + item number):
;  4 Establish checkpoint here (main menu item 4; items 1-3 open the sub-menus)
; 10 Assault, 11 Raid, 12 Liberate (pick the kind: target = the nearest)
; 13 Next target, 14 Next plan, 15-19 Troops 5 / 10 / 20 / half / all, 20 Send order,
; 21 Clear the target marker
; 30 Next battle, 31 Next plan, 32 Send the new plan, 33 Retreat,
; 34 No field commander, 35 Preston Garvey, 36 Ronnie Shaw
; 40 Sectors, 41 Battles, 42 Threat, 43 Convoys, 44 Checkpoints, 45 Logistics summary
Event OnMenuItemRun(int auiMenuItemID, ObjectReference akTerminalRef)
    DPLC:Controller ctl = DPLC_Controller as DPLC:Controller
    if !ctl
        return
    endif
    int id = auiMenuItemID
    if MenuPage == 1
        id += 9
    elseif MenuPage == 2
        id += 29
    elseif MenuPage == 3
        id += 39
    endif
    if id == 4
        DPLC:Terminal.EstablishCheckpointHere()
    elseif id >= 10 && id <= 12
        ctl.HoloSetKind(id - 10)
    elseif id == 13
        ctl.HoloNextTarget()
    elseif id == 14
        ctl.HoloNextPlan()
    elseif id == 15
        ctl.HoloSetTroops(5)
    elseif id == 16
        ctl.HoloSetTroops(10)
    elseif id == 17
        ctl.HoloSetTroops(20)
    elseif id == 18
        ctl.HoloSetTroops(-1)
    elseif id == 19
        ctl.HoloSetTroops(-2)
    elseif id == 20
        ctl.HoloSend()
    elseif id == 21
        ctl.HoloClearMarker()
    elseif id == 30
        ctl.HoloNextBattle()
    elseif id == 31
        ctl.HoloNextBattlePlan()
    elseif id == 32
        ctl.HoloSendBattlePlan()
    elseif id == 33
        ctl.HoloRetreat()
    elseif id >= 34 && id <= 36
        DPLC:Terminal.SetCommander(id - 34)
        Debug.MessageBox("C.H.A.S.E.: field commander set.")
    elseif id == 40
        DPLC:Terminal.ShowSectors()
    elseif id == 41
        DPLC:Terminal.ShowBattles()
    elseif id == 42
        DPLC:Terminal.ShowThreat()
    elseif id == 43
        DPLC:Terminal.ShowConvoys()
    elseif id == 44
        DPLC:Terminal.ShowChokepoints()
    elseif id == 45
        DPLC:Terminal.ShowStats()
    endif
EndEvent
