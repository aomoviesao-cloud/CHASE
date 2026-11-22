Scriptname DPLC:Soldiers Hidden
{The command window's Soldiers tab (2026-11-22): every named soldier's record; posts to
 give them (front commander, the commander of a held sector's garrison or of one of our
 posts); the ones to go with the next order; how long records are kept.}

string[] Function LengthNames() global
    string[] k = new string[3]
    k[0] = "Short (8 lines)"
    k[1] = "Long (32 lines)"
    k[2] = "Full"
    return k
EndFunction

Function Render(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.SoldierIds()
    string[] rows = DPLC:Plugin.SoldierRows()
    string[] dutyRows = DPLC:Plugin.DutyRows()
    if ctl.PSoldierIndex < 0 || ctl.PSoldierIndex >= ids.Length
        ctl.PSoldierIndex = 0
    endif
    if ctl.PDutyIndex < 0 || ctl.PDutyIndex >= dutyRows.Length
        ctl.PDutyIndex = 0
    endif
    string info = "NAMED SOLDIERS\n"
    int pick = -1
    if ids.Length == 0
        info += "No named soldiers yet. They come as the army grows: one a day at most.\n"
    else
        pick = ctl.PSoldierIndex
        info += DPLC:Plugin.SoldierProfile(ids[pick], ctl.PRecordSkip, ctl.SOLDIER_RECORD_LINES)
    endif
    string[] lengths = LengthNames()
    info += "\nRecords kept: " + lengths[DPLC:Plugin.HistoryLength()] + " for each soldier; the oldest lines go first. A new soldier has only a line or two."
    if dutyRows.Length > 0
        info += "\nPost picked: " + dutyRows[ctl.PDutyIndex]
    endif
    string picked = DPLC:Plugin.OrderPickNames()
    if picked == ""
        picked = "none picked: the best free men go"
    endif
    info += "\nWith the next order: " + picked
    info += "\n\nThe front commander (a Sergeant or higher) runs the front by the stance in the Command tab; nobody appointed, it waits. A garrison or post commander leads its defense. Up to three go with the next order you send."
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Enter|X|Give the post")
    b.Add("R|Y|Relieve")
    b.Add("G|Select|With the next order")
    b.Add("Q|L2|Record: newer")
    b.Add("E|R2|Record: older")
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Soldiers", info, "Soldier", rows, pick, "Post", dutyRows, ctl.PDutyIndex, "Records kept", LengthNames(), DPLC:Plugin.HistoryLength(), b)
EndFunction

Function Row(DPLC:Controller ctl, int aiList, int aiIndex) global
    if aiIndex < 0
        return
    endif
    if aiList == 1
        ctl.PSoldierIndex = aiIndex
        ctl.PRecordSkip = 0
    elseif aiList == 2
        ctl.PDutyIndex = aiIndex
    elseif aiList == 3 && aiIndex <= 2
        DPLC:Plugin.SetHistoryLength(aiIndex)
    endif
EndFunction

int Function PickedId(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.SoldierIds()
    if ctl.PSoldierIndex < 0 || ctl.PSoldierIndex >= ids.Length
        return 0
    endif
    return ids[ctl.PSoldierIndex]
EndFunction

; True when the window closed.
bool Function Button(DPLC:Controller ctl, int aiIndex) global
    string note = ""
    int id = PickedId(ctl)
    string name = DPLC:Plugin.SoldierName(id)
    if aiIndex == 0
        string[] keys = DPLC:Plugin.DutyKeys()
        if id <= 0 || ctl.PDutyIndex < 0 || ctl.PDutyIndex >= keys.Length
            note = "Pick a soldier and a post."
        else
            string why = DPLC:Plugin.AppointTo(id, keys[ctl.PDutyIndex])
            if why == ""
                note = name + " takes the post."
            else
                note = why
            endif
        endif
    elseif aiIndex == 1
        if DPLC:Plugin.RelieveSoldier(id)
            note = name + " is relieved and free."
        else
            note = name + " holds no post to leave."
        endif
    elseif aiIndex == 2
        bool was = DPLC:Plugin.IsOrderPick(id)
        if DPLC:Plugin.ToggleOrderPick(id) == 1
            note = name + " goes with the next order."
        elseif was
            note = name + " stays back."
        else
            note = name + " cannot go: busy, or three are picked already."
        endif
    elseif aiIndex == 3
        ctl.PRecordSkip -= ctl.SOLDIER_RECORD_LINES
        if ctl.PRecordSkip < 0
            ctl.PRecordSkip = 0
        endif
    elseif aiIndex == 4
        ctl.PRecordSkip += ctl.SOLDIER_RECORD_LINES
        if ctl.PRecordSkip > 500
            ctl.PRecordSkip = 500
        endif
    else
        DPLC:CommandWindow.CloseWindow(ctl)
        return true
    endif
    ctl.PWindowNote = note
    if note != ""
        DPLC:CommandWindow.WindowToast(ctl, note)
    endif
    return false
EndFunction

; ---------------------------------------------------------------- pickers in other tabs

; The next free named soldier after aiNow (0: none / the first), 0 after the last.
int Function NextFree(int aiNow) global
    int[] free = DPLC:Plugin.FreeSoldierIds()
    if free.Length == 0
        return 0
    endif
    int at = free.Find(aiNow)
    if aiNow == 0 || at < 0
        return free[0]
    elseif at + 1 < free.Length
        return free[at + 1]
    endif
    return 0
EndFunction

; The pick, or 0 if he is no longer free.
int Function StillFree(int aiId) global
    if aiId > 0 && !DPLC:Plugin.SoldierFree(aiId)
        return 0
    endif
    return aiId
EndFunction
