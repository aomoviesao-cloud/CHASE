Scriptname DPLC:Terminal extends ObjectReference
{Attach to the C.H.A.S.E. terminal (or call from holotape menu fragments).
 Terminal body text (Gen. Chase's manual) is authored in the Creation Kit; live data
 is shown with message boxes because terminal text cannot hold dynamic strings.
 See docs/CHASE_TERMINAL.md.}

Function ShowThreat() global
    Debug.MessageBox(DPLC:Native.ThreatReport())
EndFunction

Function ShowConvoys() global
    Debug.MessageBox(DPLC:Native.ConvoyReport())
EndFunction

Function ShowStats() global
    Debug.MessageBox(DPLC:Native.StatsReport())
EndFunction

Function ShowChokepoints() global
    Debug.MessageBox(DPLC:Native.ChokepointReport())
EndFunction

; "Establish checkpoint here": uses the road node nearest to the player.
Function EstablishCheckpointHere(float afRadius = 3000.0) global
    Actor player = Game.GetPlayer()
    string node = DPLC:Native.NearestNodeId(player.GetPositionX(), player.GetPositionY(), afRadius)
    if node == ""
        Debug.MessageBox("C.H.A.S.E.: No bridge or crossroads within reach. A checkpoint in a field guards the grass.")
        return
    endif
    int id = DPLC:Native.AddCheckpoint(node, 1.0)
    if id > 0
        string verdict = "Chokepoint secured. We own this mile."
        if Utility.RandomInt(0, 1) == 1
            verdict = "A proper post. Watch the Threat Index drop."
        endif
        Debug.MessageBox("Checkpoint established at " + DPLC:Native.NodeName(node) + ".\n\n" + verdict)
    else
        Debug.MessageBox("C.H.A.S.E.: " + DPLC:Native.NodeName(node) + " is already held.")
    endif
EndFunction

Function ReloadData() global
    if DPLC:Native.ReloadData()
        Debug.MessageBox("C.H.A.S.E.: Road data reloaded.")
    else
        Debug.MessageBox("C.H.A.S.E.: Reload failed. See F4SE/DPLC.log.")
    endif
EndFunction
