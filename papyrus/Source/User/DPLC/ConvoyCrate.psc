Scriptname DPLC:ConvoyCrate extends ObjectReference
{Phase 1 dispatch point. Put a crate in a settlement, fill in its node ids, load it
 with supplies, then use the attached terminal (or activate it while sneaking) to
 send everything inside as one convoy. Requires F4SE (GetInventoryItems).}

string Property OriginNode Auto Const Mandatory
{Node id in roads.json for this settlement, e.g. "sanctuary".}
string Property DestinationNode Auto Mandatory
{Node id the convoy should go to. Can be changed from the terminal.}
int Property Carrier = 0 Auto
{0 = Brahmin, 1 = Robot (Automatron).}
int Property CarrierCount = 1 Auto
float Property BaseEscortPower = 10.0 Auto
{Phase 1 placeholder. Later versions compute escort power from the real gear on
 the assigned guards.}

Event OnActivate(ObjectReference akActionRef)
    if akActionRef == Game.GetPlayer() && Game.GetPlayer().IsSneaking()
        DispatchContents()
    endif
EndEvent

; Returns the convoy id, or a negative error code from DPLC:Native.Dispatch.
int Function DispatchContents()
    Form[] items = GetInventoryItems()
    if !items || items.Length == 0
        Debug.Notification("The crate is empty. Mules do not carry ambition.")
        return -6
    endif

    int[] counts = new int[items.Length]
    int i = 0
    while i < items.Length
        counts[i] = GetItemCount(items[i])
        i += 1
    endwhile

    int id = DPLC:Native.Dispatch("Supply run", OriginNode, DestinationNode, Carrier, CarrierCount, BaseEscortPower, items, counts)
    if id > 0
        RemoveAllItems()  ; the cargo is now on the road (owned by the simulation)
        Debug.Notification("Convoy #" + id + " departs for " + DPLC:Native.NodeName(DestinationNode) + ".")
    else
        Debug.MessageBox(ErrorText(id))
    endif
    return id
EndFunction

string Function ErrorText(int aiError)
    if aiError == -1
        return "If it is not on my map, it is mud.\n\n(Unknown road node. Check the crate's node ids.)"
    elseif aiError == -2
        return "You are marching in a circle, soldier."
    elseif aiError == -3
        return "Convoys require roads, not prayers."
    elseif aiError == -4
        return "A broken axle wins no battles.\n\n(Overloaded. Add a carrier or lighten the load.)"
    elseif aiError == -5
        return "Assign a carrier or walk it yourself."
    elseif aiError == -6
        return "Mules do not carry ambition."
    endif
    return "Uplink dead. Blame the Pentagon.\n\n(See F4SE/DPLC.log.)"
EndFunction
