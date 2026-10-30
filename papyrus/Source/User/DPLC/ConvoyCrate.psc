Scriptname DPLC:ConvoyCrate extends ObjectReference
{Convoy crate, buildable in any settlement workshop. Activating it opens a menu:
 send everything inside as one convoy, pick the destination from a list of the other
 settlements, open the crate, or cancel. The crate finds its own settlement (the
 nearest settlement node in roads.json) and the list is built at run time, so neither
 needs a Creation Kit change when settlements are added or lost. Requires F4SE
 (GetInventoryItems).}

Message Property DPLC_ConvoyCrateMenu Auto Const Mandatory
{Buttons in this order: 0 Dispatch convoy, 1 Change destination, 2 Open crate, 3 Cancel.
 Owner quest DPLC_Controller; the text can show <Alias=DestChosen>.}
Message Property DPLC_ConvoyDestinationMenu Auto Const Mandatory
{Owner quest DPLC_Controller. Buttons 0-8 read <Alias=DestSlot1>..<Alias=DestSlot9>,
 each shown only while the player's DPLC_DestinationSlots > its index; button 9 is Back.}
ActorValue Property DPLC_DestinationSlots Auto Const Mandatory
{How many destination buttons the menu shows, set on the player before it opens.
 An actor value because this Creation Kit cannot pick a Global in a button condition.}
Quest Property DPLC_Controller Auto Const Mandatory
{Owns the alias slots the menus print (DPLC:Controller.FillDestinationSlots).}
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

    DPLC:Controller ctl = DPLC_Controller as DPLC:Controller
    string origin = Origin()
    if !IsDestination(origin, DestinationNode)  ; never set, or no longer available
        DestinationNode = DPLC:Plugin.DestinationAt(origin, 0)
    endif
    ctl.SetChosenDestination(DestinationNode)
    ShowDestination()

    int choice = DPLC_ConvoyCrateMenu.Show()
    while choice == BUTTON_CHANGE
        ; In game <Alias=...> in the crate's messages shows "[...]" or blank buttons
        ; even with the alias filled, so "Change destination" steps through the list
        ; and names the pick in a HUD notification (visible above the message box).
        DestinationNode = NextDestination(origin, DestinationNode)
        ctl.SetChosenDestination(DestinationNode)
        ShowDestination()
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

bool Function IsDestination(string asOrigin, string asNode)
    if asNode == ""
        return false
    endif
    int count = DPLC:Plugin.DestinationCount(asOrigin)
    int i = 0
    while i < count
        if DPLC:Plugin.DestinationAt(asOrigin, i) == asNode
            return true
        endif
        i += 1
    endwhile
    return false
EndFunction

Function ShowDestination()
    if DestinationNode != ""
        Debug.Notification("Destination: " + DPLC:Plugin.NodeName(DestinationNode))
    endif
EndFunction

; The destination after asNode in the list for asOrigin, wrapping to the first.
string Function NextDestination(string asOrigin, string asNode)
    int count = DPLC:Plugin.DestinationCount(asOrigin)
    int i = 0
    while i < count
        if DPLC:Plugin.DestinationAt(asOrigin, i) == asNode
            return DPLC:Plugin.DestinationAt(asOrigin, (i + 1) % count)
        endif
        i += 1
    endwhile
    return DPLC:Plugin.DestinationAt(asOrigin, 0)
EndFunction

; Destination list: slot n is DestinationAt(origin, n); the button after the shown
; slots (and any index past DEST_SLOTS) is Back. Unused for now: the menu's
; <Alias=DestSlotN> buttons show blank in game (see NextDestination).
Function PickDestination(DPLC:Controller akCtl, string asOrigin)
    Game.GetPlayer().SetValue(DPLC_DestinationSlots, akCtl.FillDestinationSlots(asOrigin) as float)
    Utility.Wait(0.1)
    int choice = DPLC_ConvoyDestinationMenu.Show()
    if choice < 0 || choice >= akCtl.DEST_SLOTS
        return  ; Back
    endif
    string picked = DPLC:Plugin.DestinationAt(asOrigin, choice)
    if picked != ""
        DestinationNode = picked
        Debug.Notification("Destination: " + DPLC:Plugin.NodeName(picked))
    endif
EndFunction

; Returns the convoy id, or a negative error code from DPLC:Plugin.Dispatch.
int Function DispatchContents()
    string origin = Origin()
    if origin == ""
        Debug.MessageBox(ErrorText(-1))
        return -1
    endif
    if !IsDestination(origin, DestinationNode)
        DestinationNode = DPLC:Plugin.DestinationAt(origin, 0)  ; first available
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
