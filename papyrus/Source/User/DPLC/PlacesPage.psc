Scriptname DPLC:PlacesPage Hidden
{The Places page of the command window (2026-12-04): the places we hold that are being put back
together, one at a time, as a plan seen from above (walls and streets from the game's own data,
each thing to put back where it stands); picking a spot zooms on it and says what it takes.}

string[] Function KindNames() global
    string[] k = new string[4]
    k[0] = "Flags"
    k[1] = "Boards"
    k[2] = "Lamps"
    k[3] = "Paintings"
    return k
EndFunction

string[] Function MaterialNames() global
    string[] m = new string[5]
    m[0] = "Wood"
    m[1] = "Steel"
    m[2] = "Glass"
    m[3] = "Copper"
    m[4] = "Cloth"
    return m
EndFunction

; "Wood 12, Steel 3" from five amounts starting at afValues[aiStart] (zeros left out unless all are)
string Function MaterialsText(float[] afValues, int aiStart) global
    string[] names = MaterialNames()
    string s = ""
    int m = 0
    while m < 5
        int v = Math.Floor(afValues[aiStart + m]) as int
        if v > 0
            if s != ""
                s += ", "
            endif
            s += names[m] + " " + v
        endif
        m += 1
    endwhile
    if s == ""
        s = "none"
    endif
    return s
EndFunction

Function Render(DPLC:Controller ctl) global
    string[] places = DPLC:Plugin.RestorePlacesHeld()
    ctl.PPlaceIds = places
    string[] b = new string[0]
    b.Add("Q|L1|Previous place")
    b.Add("E|R1|Next place")
    b.Add("R|X|Whole plan")
    b.Add("Tab|B|Close")
    if places.Length == 0
        string noneText = "PLACES\nNo place of ours is being put back together.\n\nTake a place and hold it: a crew starts on it, and C.H.A.S.E. sends the materials our settlements gather. Wood, steel, glass, copper or cloth on a convoy of yours to a place of ours counts too."
        DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Places", noneText, "", new string[0], -1, "", new string[0], -1, "", new string[0], -1, b)
        return
    endif
    if ctl.PPlaceIndex < 0 || ctl.PPlaceIndex >= places.Length
        ctl.PPlaceIndex = 0
        ctl.PPlaceItem = -1
    endif
    string site = places[ctl.PPlaceIndex]
    float[] st = DPLC:Plugin.RestoreStatus(site)
    string[] plan = DPLC:Plugin.RestorePlan(site)
    string info = PlaceInfo(ctl, site, st)
    Var[] args = new Var[7]
    args[0] = "C.H.A.S.E. Places  (" + (ctl.PPlaceIndex + 1) + "/" + places.Length + ")"
    args[1] = info
    if plan.Length >= 3
        args[2] = plan[0]
        args[3] = plan[1]
        args[4] = plan[2]
    else
        args[2] = ""
        args[3] = ""
        args[4] = ""
    endif
    args[5] = ctl.PPlaceItem as float
    args[6] = DPLC:CommandWindow.Rows(ctl, b)
    UI.Invoke(ctl.WINDOW_MENU, "root1.ShowPlan", args)
EndFunction

string Function PlaceInfo(DPLC:Controller ctl, string asSite, float[] st) global
    string info = DPLC:Plugin.RestoreName(asSite) + "\n"
    if st.Length < 23
        return info + "Nothing known about this place.\n"
    endif
    string[] kinds = KindNames()
    int k = 0
    while k < 4
        int total = st[5 + k * 2] as int
        if total > 0
            info += kinds[k] + ": " + (st[4 + k * 2] as int) + "/" + total + "\n"
        endif
        k += 1
    endwhile
    int next = st[1] as int
    if next < 0
        info += "Crew: all put back\n"
    elseif st[2] > 0.5
        info += "Crew: waiting for materials\n"
        info += "Needs next: " + DPLC:Plugin.RestoreCostText(next) + "\n"
    else
        info += "Crew: on the " + kinds[next] + " (" + ((st[3] * 100.0) as int) + "%)\n"
    endif
    info += "On hand: " + MaterialsText(st, 12) + "\n"
    if st[17] >= 1.0
        info += "On the way: " + (st[17] as int) + " by convoy\n"
    endif
    info += "Reserve: " + MaterialsText(st, 18) + "\n"
    ; a spot picked on the plan
    int pick = ctl.PPlaceItem
    float[] items = DPLC:Plugin.RestoreItems(asSite, 0)
    if pick >= 0 && pick * 6 + 5 < items.Length
        int kind = items[pick * 6 + 3] as int
        string stateText = "still to do"
        if items[pick * 6 + 4] > 0.5
            stateText = "put back"
        elseif items[pick * 6 + 5] > 0.5
            stateText = "the crew is on it now"
        endif
        info += "\nPicked: " + kinds[kind] + " (" + stateText + ")\n"
        info += "Takes: " + DPLC:Plugin.RestoreCostText(kind) + "\n"
    else
        info += "\nPick a spot on the plan to see what it takes."
    endif
    return info
EndFunction

Function Row(DPLC:Controller ctl, int aiList, int aiIndex) global
EndFunction

Function PlanPick(DPLC:Controller ctl, int aiIndex) global
    ctl.PPlaceItem = aiIndex
EndFunction

; True when the window closed.
bool Function Button(DPLC:Controller ctl, int aiIndex) global
    int count = ctl.PPlaceIds.Length
    if aiIndex == 0 && count > 0
        ctl.PPlaceIndex = (ctl.PPlaceIndex + count - 1) % count
        ctl.PPlaceItem = -1
    elseif aiIndex == 1 && count > 0
        ctl.PPlaceIndex = (ctl.PPlaceIndex + 1) % count
        ctl.PPlaceItem = -1
    elseif aiIndex == 2
        ctl.PPlaceItem = -1
        UI.Invoke(ctl.WINDOW_MENU, "root1.MapCentre")  ; the plan fitted whole again
    else
        DPLC:CommandWindow.CloseWindow(ctl)
        return true
    endif
    return false
EndFunction
