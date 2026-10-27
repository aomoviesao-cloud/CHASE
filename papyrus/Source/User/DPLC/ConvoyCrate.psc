Scriptname DPLC:ConvoyCrate extends ObjectReference
{Convoy crate, buildable in any settlement workshop. Activating it opens a menu:
 send everything inside as one convoy, pick the destination settlement from a list,
 open the crate, or cancel. The crate finds its own settlement (the nearest settlement node
 in roads.json), so it needs no setup per settlement. Requires F4SE
 (GetInventoryItems).}

Message Property DPLC_ConvoyCrateMenu Auto Const Mandatory
{Buttons in this order: 0 Dispatch convoy, 1 Change destination, 2 Open crate, 3 Cancel.}
Message Property DPLC_ConvoyDestinationMenu Auto Const Mandatory
{One button per settlement in roads.json order, then Back. Button n picks the n-th
 settlement (DPLC:Plugin.SettlementIdAt); any button past the list goes back.}
int Property Carrier = 0 Auto
{0 = Brahmin, 1 = Robot (Automatron).}
int Property CarrierCount = 1 Auto
float Property BaseEscortPower = 10.0 Auto
{Phase 1 placeholder. Later versions compute escort power from the real gear on
 the assigned guards.}
float Property SettlementRange = 15000.0 Auto Const
{How far the crate may stand from its settlement's workshop (world units).}

string DestinationNode = ""  ; chosen from the menu, kept per crate

int BUTTON_DISPATCH = 0 Const
int BUTTON_CHANGE = 1 Const
int BUTTON_OPEN = 2 Const

; Activation goes to the menu; "Open crate" opens the container itself.
Event OnInit()
    BlockActivation(true)
EndEvent

Event OnLoad()
    BlockActivation(true)
EndEvent

Event OnActivate(ObjectReference akActionRef)
    Actor player = Game.GetPlayer()
    if akActionRef != player
        return
    endif
    if !DPLC:Plugin.Initialize()
        Debug.MessageBox(ErrorText(-100))
        return
    endif

    ShowDestination()
    int choice = DPLC_ConvoyCrateMenu.Show()
    while choice == BUTTON_CHANGE
        PickDestination()
        Utility.Wait(0.1)  ; let the previous box close before the next one opens
        choice = DPLC_ConvoyCrateMenu.Show()
    endwhile

    if choice == BUTTON_DISPATCH
        DispatchContents()
    elseif choice == BUTTON_OPEN
        Activate(player, true)  ; default processing only: open the container
    endif
EndEvent

string Function Origin()
    return DPLC:Plugin.NearestSettlementId(GetPositionX(), GetPositionY(), SettlementRange)
EndFunction

Function ShowDestination()
    if DestinationNode == ""
        Debug.Notification("Destination: not set")
    else
        Debug.Notification("Destination: " + DPLC:Plugin.NodeName(DestinationNode))
    endif
EndFunction

Function PickDestination()
    Utility.Wait(0.1)
    string picked = DPLC:Plugin.SettlementIdAt(DPLC_ConvoyDestinationMenu.Show())
    if picked == ""
        return  ; Back
    endif
    if picked == Origin()
        Debug.Notification(ErrorText(-2))
        return
    endif
    DestinationNode = picked
    ShowDestination()
EndFunction

Function NextDestination()
    string next = DPLC:Plugin.NextSettlementId(DestinationNode, Origin())
    if next != ""
        DestinationNode = next
    endif
    ShowDestination()
EndFunction

; Returns the convoy id, or a negative error code from DPLC:Plugin.Dispatch.
int Function DispatchContents()
    string origin = Origin()
    if origin == ""
        Debug.MessageBox(ErrorText(-1))
        return -1
    endif
    if DestinationNode == "" || DestinationNode == origin
        NextDestination()  ; pick the first other settlement
    endif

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

    int id = DPLC:Plugin.Dispatch("Supply run", origin, DestinationNode, Carrier, CarrierCount, BaseEscortPower, items, counts)
    if id > 0
        RemoveAllItems()  ; the cargo is now on the road (owned by the simulation)
        Debug.Notification("Convoy #" + id + " departs for " + DPLC:Plugin.NodeName(DestinationNode) + ".")
    else
        Debug.MessageBox(ErrorText(id))
    endif
    return id
EndFunction

string Function ErrorText(int aiError)
    if aiError == -1
        return "If it is not on my map, it is mud.\n\n(This crate is not near a settlement on the road network.)"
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
