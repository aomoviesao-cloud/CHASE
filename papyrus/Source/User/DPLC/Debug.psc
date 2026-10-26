Scriptname DPLC:Debug Hidden
{Console test helpers. Work with only DPLC.dll + these compiled scripts installed,
 before any Creation Kit setup. Call from the console with cgf, e.g.
     cgf "DPLC:Debug.Status"
     cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"
     (wait a few hours with T)
     cgf "DPLC:Debug.Tick"
 See docs/TESTING.md.}

; Pumps the simulation to the current game time and shows every pending event.
; Without the Controller quest nothing else pumps it, so call this after waiting.
Function Tick() global
    DPLC:Plugin.Advance(Utility.GetCurrentGameTime())
    int count = DPLC:Plugin.EventCount()
    int i = 0
    while i < count
        int type = DPLC:Plugin.EventType(i)
        int convoy = DPLC:Plugin.EventCaravan(i)
        string text = ""
        if type == 0
            text = "Convoy #" + convoy + " departed"
        elseif type == 1
            text = DPLC:Plugin.EventMessage(i)
        elseif type == 2
            text = "Convoy #" + convoy + " repelled the ambush"
        elseif type == 3
            text = "Convoy #" + convoy + " RAIDED by " + DPLC:Plugin.EventFaction(i) + ", cargo at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
        elseif type == 4
            text = "Convoy #" + convoy + " delivered to " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
        elseif type == 5
            text = "Convoy #" + convoy + " cancelled"
        else
            text = "Raided loot expired"
        endif
        Debug.Trace("DPLC event: " + text)
        Debug.Notification(text)
        i += 1
    endwhile
    if count > 0
        DPLC:Plugin.ClearEvents(count)
    else
        Debug.Notification("DPLC: no new events")
    endif
EndFunction

; Sends a convoy of vanilla items (no crate needed). Prints the id or error code.
Function SendTestConvoy(string asFrom = "sanctuary", string asTo = "castle") global
    if !DPLC:Plugin.Initialize()
        Debug.MessageBox("DPLC: plugin not loaded. Check F4SE/DPLC.log")
        return
    endif
    DPLC:Plugin.Advance(Utility.GetCurrentGameTime())  ; sync the clock first

    Form[] items = new Form[0]
    int[] counts = new int[0]
    AddTestItem(items, counts, 0x0001F276, 300)  ; 10mm rounds
    AddTestItem(items, counts, 0x00004822, 4)    ; 10mm pistol (WEAP "10mm")
    AddTestItem(items, counts, 0x00023736, 10)   ; Stimpak

    int id = DPLC:Plugin.Dispatch("Test convoy", asFrom, asTo, 0, 1, 10.0, items, counts)
    if id > 0
        Debug.MessageBox("Test convoy #" + id + " sent: " + asFrom + " -> " + asTo + "\n\n" + DPLC:Plugin.ConvoyReport())
    else
        Debug.MessageBox("Dispatch failed with error " + id)
    endif
EndFunction

Function AddTestItem(Form[] akItems, int[] aiCounts, int aiFormID, int aiCount) global
    Form f = Game.GetFormFromFile(aiFormID, "Fallout4.esm")
    if f
        akItems.Add(f)
        aiCounts.Add(aiCount)
    else
        Debug.Trace("DPLC: test item " + aiFormID + " not found, skipped")
    endif
EndFunction

Function Status() global
    if !DPLC:Plugin.Initialize()
        Debug.MessageBox("DPLC: plugin not loaded. Check F4SE/DPLC.log")
        return
    endif
    Debug.MessageBox(DPLC:Plugin.ConvoyReport())
    Debug.MessageBox(DPLC:Plugin.StatsReport())
EndFunction
