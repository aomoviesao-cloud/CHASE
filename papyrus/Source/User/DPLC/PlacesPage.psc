Scriptname DPLC:PlacesPage Hidden
{The Places page of the command window (2026-12-04): the places we hold that are being put back
together, one at a time, as a plan seen from above (walls and streets from the game's own data,
each thing to put back where it stands); picking a spot zooms on it and says what it takes.}

string[] Function KindNames() global
    string[] k = new string[6]
    k[0] = "Flags"
    k[1] = "Boards"
    k[2] = "Lamps"
    k[3] = "Paintings"
    k[4] = "Debris"
    k[5] = "Fittings"
    return k
EndFunction

; A thing's state on the page (RestoreThing / RestoreOrderThing).
string Function StateText(int aiState) global
    if aiState == 1
        return "the crew is on it now"
    elseif aiState == 2
        return "put back"
    elseif aiState == 3
        return "left for now"
    elseif aiState == 4
        return "ordered first"
    endif
    return "still to do"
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
        ctl.PPlaceInside = false
    endif
    string site = places[ctl.PPlaceIndex]
    float[] st = DPLC:Plugin.RestoreStatus(site)
    if ctl.PPlaceInside && DPLC:Plugin.Interior3DCaption() != "" && !DPLC:Plugin.Interior3DIsOutside()
        RenderInside(ctl, site, st, places.Length)
        return
    endif
    ctl.PPlaceInside = false
    string[] plan = DPLC:Plugin.RestorePlan(site)  ; also tells the DLL which place the page shows
    ; the place's outside in 3D (opened once; kept while the page is drawn again)
    string why = ""
    if !(DPLC:Plugin.Interior3DIsOutside() && DPLC:Plugin.Interior3DSite() == site)
        why = DPLC:Plugin.Interior3DOpenOutside()
    endif
    if why == ""
        RenderOutside(ctl, site, st, places.Length)
        return
    endif
    ; no 3D: the plan seen from above
    if ctl.PPlaceItem >= 0
        b[0] = "Q|L1|Fix this first"
        b[1] = "E|R1|" + LeaveText(false, ctl.PPlaceItem)
        b[2] = "R|X|Back to the plan"
    endif
    string info = PlaceInfo(ctl, site, st)
    Var[] args = new Var[8]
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
    if plan.Length >= 6
        args[7] = plan[5]  ; the doors: a click goes in
    else
        args[7] = ""
    endif
    UI.Invoke(ctl.WINDOW_MENU, "root1.ShowPlan", args)
EndFunction

; "Leave it" or "Do it after all" for a thing (abInside: of the open room)
string Function LeaveText(bool abInside, int aiIndex) global
    int[] t = DPLC:Plugin.RestoreThing(abInside, aiIndex)
    if t.Length >= 2 && t[1] == 3
        return "Do it after all"
    endif
    return "Leave it"
EndFunction

; The page round a place's outside in 3D: its counts and crew, the thing picked, the doors to go in.
Function RenderOutside(DPLC:Controller ctl, string asSite, float[] st, int aiPlaces) global
    string[] b = new string[0]
    b.Add("Q|L1|Previous place")
    b.Add("E|R1|Next place")
    if ctl.PPlaceItem >= 0
        b.Add("R|X|Fix this first")
        b.Add("F|Y|" + LeaveText(true, ctl.PPlaceItem))
    endif
    b.Add("Tab|B|Close")
    string info = PlaceInfoText(ctl, asSite, st)
    info += ControlsText() + "A door mark takes you inside.\n"
    info += ThingText(true, ctl.PPlaceItem, "Pick a mark to tell the crew about it.")
    Var[] args = new Var[4]
    args[0] = "C.H.A.S.E. Places  (" + (ctl.PPlaceIndex + 1) + "/" + aiPlaces + ")"
    args[1] = info
    args[2] = ctl.PPlaceItem as float
    args[3] = DPLC:CommandWindow.Rows(ctl, b)
    UI.Invoke(ctl.WINDOW_MENU, "root1.ShowInside", args)
EndFunction

; How the 3D view is steered, shown on its page.
string Function ControlsText() global
    return "\nDrag: move over the place\nShift or Ctrl + drag: turn and tilt\nWheel: zoom in and out\n"
EndFunction

; The page round a room open in 3D: the room, its things, the one picked and what to tell the crew.
Function RenderInside(DPLC:Controller ctl, string asSite, float[] st, int aiPlaces) global
    string[] b = new string[0]
    if ctl.PPlaceItem >= 0
        b.Add("Q|L1|Fix this first")
        b.Add("E|R1|" + LeaveText(true, ctl.PPlaceItem))
    endif
    b.Add("R|X|Floors")
    b.Add("Tab|B|Back outside")
    string info = DPLC:Plugin.RestoreName(asSite) + "\n" + DPLC:Plugin.Interior3DCaption() + "\n\n"
    info += CrewText(st)
    info += ControlsText()
    info += ThingText(true, ctl.PPlaceItem, "Pick a mark to tell the crew about it.")
    Var[] args = new Var[4]
    args[0] = "C.H.A.S.E. Places  (" + (ctl.PPlaceIndex + 1) + "/" + aiPlaces + ")"
    args[1] = info
    args[2] = ctl.PPlaceItem as float
    args[3] = DPLC:CommandWindow.Rows(ctl, b)
    UI.Invoke(ctl.WINDOW_MENU, "root1.ShowInside", args)
EndFunction

; What the crew is doing.
string Function CrewText(float[] st) global
    if st.Length < 23
        return ""
    endif
    string[] kinds = KindNames()
    int next = st[1] as int
    if next < 0
        return "Crew: all put back (or left)\n"
    elseif st[2] > 0.5
        return "Crew: waiting for materials\nNeeds next: " + DPLC:Plugin.RestoreCostText(next) + "\n"
    endif
    return "Crew: on the " + kinds[next] + " (" + ((st[3] * 100.0) as int) + "%)\n"
EndFunction

; The thing picked: what it is, how it stands, what it takes.
string Function ThingText(bool abInside, int aiIndex, string asNone) global
    int[] t = DPLC:Plugin.RestoreThing(abInside, aiIndex)
    if aiIndex < 0 || t.Length < 2
        return "\n" + asNone
    endif
    string[] kinds = KindNames()
    string s = "\nPicked: " + kinds[t[0]] + " (" + StateText(t[1]) + ")\n"
    string cost = DPLC:Plugin.RestoreCostText(t[0])
    if cost == ""
        cost = "work only"
    endif
    return s + "Takes: " + cost + "\n"
EndFunction

; A door was clicked on the plan: its room opened in 3D by the DLL (the window has set the
; plan's box on its root first).
Function DoorOpened(DPLC:Controller ctl, int aiDoor) global
    string why = DPLC:Plugin.Interior3DOpenDoor(aiDoor)
    ctl.PPlaceItem = -1
    ctl.PPlaceInside = why == ""
    if why != ""
        Debug.Notification(why)
    endif
EndFunction

string Function PlaceInfo(DPLC:Controller ctl, string asSite, float[] st) global
    return PlaceInfoText(ctl, asSite, st) + ThingText(false, ctl.PPlaceItem, "Pick a spot on the plan to see what it takes, or a door to go in.")
EndFunction

; The place's counts, crew and materials.
string Function PlaceInfoText(DPLC:Controller ctl, string asSite, float[] st) global
    string info = DPLC:Plugin.RestoreName(asSite) + "\n"
    if st.Length < 23
        return info + "Nothing known about this place.\n"
    endif
    string[] kinds = KindNames()
    int k = 0
    while k < 6
        ; flags, boards, lamps, paintings at 4..11; debris, furniture after the reserve (23..26)
        int at = 4 + k * 2
        if k >= 4
            at = 23 + (k - 4) * 2
        endif
        if at + 1 < st.Length
            int total = st[at + 1] as int
            if total > 0
                info += kinds[k] + ": " + (st[at] as int) + "/" + total + "\n"
            endif
        endif
        k += 1
    endwhile
    info += CrewText(st)
    info += "On hand: " + MaterialsText(st, 12) + "\n"
    if st[17] >= 1.0
        info += "On the way: " + (st[17] as int) + " by convoy\n"
    endif
    info += "Reserve: " + MaterialsText(st, 18) + "\n"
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
    bool outside = DPLC:Plugin.Interior3DIsOutside()
    bool inside = ctl.PPlaceInside && DPLC:Plugin.Interior3DCaption() != "" && !outside
    if outside && !ctl.PPlaceInside
        ; [Previous place, Next place, (Fix first, Leave / Do after all when a thing is picked), Close]
        int ob = aiIndex
        if ctl.PPlaceItem < 0 && ob >= 2
            ob += 2
        endif
        if ob == 0 && count > 0
            ctl.PPlaceIndex = (ctl.PPlaceIndex + count - 1) % count
            ctl.PPlaceItem = -1
        elseif ob == 1 && count > 0
            ctl.PPlaceIndex = (ctl.PPlaceIndex + 1) % count
            ctl.PPlaceItem = -1
        elseif ob == 2
            DPLC:Plugin.RestoreOrderThing(true, ctl.PPlaceItem, 0)
        elseif ob == 3
            int[] ot = DPLC:Plugin.RestoreThing(true, ctl.PPlaceItem)
            int oorder = 1
            if ot.Length >= 2 && ot[1] == 3
                oorder = 2
            endif
            DPLC:Plugin.RestoreOrderThing(true, ctl.PPlaceItem, oorder)
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
        return false
    endif
    if inside
        ; [Fix first, Leave / Do after all] when a thing is picked, then Floors, Back outside
        int b = aiIndex
        if ctl.PPlaceItem < 0
            b += 2
        endif
        if b == 0
            DPLC:Plugin.RestoreOrderThing(true, ctl.PPlaceItem, 0)
        elseif b == 1
            int[] t = DPLC:Plugin.RestoreThing(true, ctl.PPlaceItem)
            int order = 1
            if t.Length >= 2 && t[1] == 3
                order = 2
            endif
            DPLC:Plugin.RestoreOrderThing(true, ctl.PPlaceItem, order)
        elseif b == 2
            DPLC:Plugin.Interior3DFloors()
        else
            ctl.PPlaceInside = false  ; the plan again (ShowPlan closes the room)
            ctl.PPlaceItem = -1
        endif
        return false
    endif
    if ctl.PPlaceItem >= 0 && aiIndex <= 2
        ; a thing picked on the plan: Fix first, Leave / Do after all, Back to the plan
        if aiIndex == 0
            DPLC:Plugin.RestoreOrderThing(false, ctl.PPlaceItem, 0)
        elseif aiIndex == 1
            int[] pt = DPLC:Plugin.RestoreThing(false, ctl.PPlaceItem)
            int porder = 1
            if pt.Length >= 2 && pt[1] == 3
                porder = 2
            endif
            DPLC:Plugin.RestoreOrderThing(false, ctl.PPlaceItem, porder)
        else
            ctl.PPlaceItem = -1
            UI.Invoke(ctl.WINDOW_MENU, "root1.MapCentre")
        endif
        return false
    endif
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
