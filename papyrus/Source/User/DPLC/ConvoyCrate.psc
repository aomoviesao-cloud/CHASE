Scriptname DPLC:ConvoyCrate extends ObjectReference
{Convoy crate, buildable in any settlement workshop. Activating it opens a menu:
 send everything inside as one convoy, step to the next of the other settlements as
 the destination, open the crate, or cancel. The crate finds its own settlement (the
 nearest settlement node in roads.json) and the list is built at run time, so neither
 needs a Creation Kit change when settlements are added or lost. Requires F4SE
 (GetInventoryItems).}

Message Property DPLC_ConvoyCrateMenu Auto Const Mandatory
{Buttons in this order: 0 Dispatch convoy, 1 Change destination, 2 Open crate, 3 Cancel.
 Owner quest DPLC_Controller; the text can show <Alias=DestChosen>.}
Message Property DPLC_ConvoyDestinationMenu Auto Const Mandatory
{Unused: its <Alias=DestSlotN> buttons come out blank in game (no text replacement on
 message buttons). Kept so DPLC.esp's property values still match the script.}
ActorValue Property DPLC_DestinationSlots Auto Const Mandatory
{Unused, see DPLC_ConvoyDestinationMenu.}
Quest Property DPLC_Controller Auto Const Mandatory
{Owns the alias slots the menus print (DPLC:Controller.FillDestinationSlots).}
Message Property DPLC_ConvoyEscortMenu Auto Const
{Optional until CK round 2. With it the main menu has 6 buttons: 0 Dispatch convoy,
 1 Change destination, 2 Escort, 3 Escort gear, 4 Open crate, 5 Cancel, and its text
 shows %.0f escort power and %.0f morale. Escort menu text, 9 numbers in order:
 Minutemen, available; synths, available; settlers; next settler's level and gear;
 escort power; morale. Buttons: 0 Add Minuteman, 1 Remove Minuteman, 2 Add synth,
 3 Remove synth, 4 Next settler, 5 Take this settler, 6 Clear settlers, 7 Back.
 Without it the old 4-button menu works and no escort goes along.}
Container Property DPLC_EscortLocker Auto Const
{Optional: base of the escort kit container (a footlocker with no script).}
int Property Carrier = 0 Auto
{0 = Brahmin (the only carrier since Phase 2).}
int Property CarrierCount = 1 Auto
float Property SettlementRange = 15000.0 Auto Const
{How far the crate may stand from its settlement's workshop (world units).}

string DestinationNode = ""  ; chosen from the menu, kept per crate
float EscortMinutemen = 0.0  ; from the manpower pool
float EscortSynths = 0.0     ; from the Institute pool
Actor[] EscortSettlers       ; picked in the escort menu, leave with the next convoy
int CandidateIndex = 0
ObjectReference EscortKit    ; the "Escort gear" container, placed under the crate

int BUTTON_DISPATCH = 0 Const
int BUTTON_CHANGE = 1 Const
int BUTTON_OPEN = 2 Const      ; 4-button menu (no escort menu yet)
int BUTTON_ESCORT = 2 Const    ; 6-button menu
int BUTTON_GEAR = 3 Const
int BUTTON_OPEN6 = 4 Const

; Rank rule: the player commands only the troops of a faction he
; leads. Minutemen once General (Taking Independence stage 1000, as the game checks), synths after Nuclear Family
; (Director). Brotherhood and Railroad ranks command nobody. Settlers: everyone.
int MIN02_TAKING_INDEPENDENCE = 0x0003A457 Const  ; stage 1000: the player is General
int INST308_NUCLEAR_FAMILY = 0x000BAD00 Const
int WORKSHOP_PARENT = 0x0002058E Const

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
        DestinationNode = NextDestination(origin, "")
    endif
    ctl.SetChosenDestination(DestinationNode)

    bool escorts = DPLC_ConvoyEscortMenu != None
    int choice = DPLC_ConvoyCrateMenu.Show(CurrentEscortPower(), CurrentMorale())
    while choice == BUTTON_CHANGE || (escorts && choice == BUTTON_ESCORT)
        if choice == BUTTON_CHANGE
            ; Fallout 4 replaces <Alias=...> in message text but not on buttons (they
            ; come out blank), so this steps to the next settlement and the main menu
            ; text, "Destination: <Alias=DestChosen>", names it.
            DestinationNode = NextDestination(origin, DestinationNode)
            ctl.SetChosenDestination(DestinationNode)
        else
            EscortMenu(ctl, origin)
        endif
        Utility.Wait(0.1)  ; let the previous box close before the next one opens
        choice = DPLC_ConvoyCrateMenu.Show(CurrentEscortPower(), CurrentMorale())
    endwhile

    if choice == BUTTON_DISPATCH
        DispatchContents()
    elseif escorts && choice == BUTTON_GEAR
        OpenEscortKit()
    elseif choice == BUTTON_OPEN6 && escorts || choice == BUTTON_OPEN && !escorts
        Activate(player, true)  ; default processing only: open the container
    endif
EndEvent

; ---------------------------------------------------------------- escorts

bool Function QuestDone(int aiFormID)
    Quest q = Game.GetFormFromFile(aiFormID, "Fallout4.esm") as Quest
    return q && q.IsCompleted()
EndFunction

float Function MinutemenAvailable()
    Quest min02 = Game.GetFormFromFile(MIN02_TAKING_INDEPENDENCE, "Fallout4.esm") as Quest
    if !min02 || !min02.GetStageDone(1000)
        return 0.0
    endif
    return Math.Floor(DPLC:Plugin.Manpower()) as float
EndFunction

float Function SynthsAvailable()
    if !QuestDone(INST308_NUCLEAR_FAMILY)
        return 0.0
    endif
    return Math.Floor(DPLC:Plugin.Synths()) as float
EndFunction

Function EscortMenu(DPLC:Controller akCtl, string asOrigin)
    Actor[] candidates = SettlerCandidates(akCtl, asOrigin)
    int choice = 0
    while choice != 7  ; Back
        float minutemen = MinutemenAvailable()
        float synths = SynthsAvailable()
        if EscortMinutemen > minutemen
            EscortMinutemen = minutemen
        endif
        if EscortSynths > synths
            EscortSynths = synths
        endif
        Actor next = None
        if candidates.Length > 0
            next = candidates[CandidateIndex % candidates.Length]
        endif
        float nextLevel = 0.0
        float nextGear = 0.0
        if next
            nextLevel = next.GetLevel() as float
            nextGear = SettlerGear(next)
        endif
        choice = DPLC_ConvoyEscortMenu.Show(EscortMinutemen, minutemen, EscortSynths, synths, SettlerCount() as float, nextLevel, nextGear, CurrentEscortPower(), CurrentMorale())
        if choice == 0 && EscortMinutemen + 1.0 <= minutemen
            EscortMinutemen += 1.0
        elseif choice == 1 && EscortMinutemen >= 1.0
            EscortMinutemen -= 1.0
        elseif choice == 2 && EscortSynths + 1.0 <= synths
            EscortSynths += 1.0
        elseif choice == 3 && EscortSynths >= 1.0
            EscortSynths -= 1.0
        elseif choice == 4 && candidates.Length > 0
            CandidateIndex = (CandidateIndex + 1) % candidates.Length
        elseif choice == 5 && next && (!EscortSettlers || EscortSettlers.Find(next) < 0)
            if !EscortSettlers
                EscortSettlers = new Actor[0]
            endif
            EscortSettlers.Add(next)
            CandidateIndex = (CandidateIndex + 1) % candidates.Length
        elseif choice == 6
            EscortSettlers = new Actor[0]
        endif
        Utility.Wait(0.1)
    endwhile
EndFunction

; Unnamed, living, enabled settlers of this crate's settlement (never companions or
; other named characters).
Actor[] Function SettlerCandidates(DPLC:Controller akCtl, string asOrigin)
    Actor[] out = new Actor[0]
    WorkshopParentScript wp = Game.GetFormFromFile(WORKSHOP_PARENT, "Fallout4.esm") as WorkshopParentScript
    WorkshopScript ws = akCtl.NodeRef(asOrigin) as WorkshopScript
    if !wp || !ws
        return out
    endif
    ObjectReference[] actors = wp.GetWorkshopActors(ws)
    int i = 0
    while i < actors.Length && out.Length < 100
        Actor a = actors[i] as Actor
        if a && !a.IsDead() && !a.IsDisabled() && a.GetActorBase() && !a.GetActorBase().IsUnique()
            out.Add(a)
        endif
        i += 1
    endwhile
    return out
EndFunction

int Function SettlerCount()
    if !EscortSettlers
        return 0
    endif
    return EscortSettlers.Length
EndFunction

; Gear power of what a settler has equipped (weapon damage + armor rating).
float Function SettlerGear(Actor akSettler)
    Form[] items = akSettler.GetInventoryItems()
    if !items || items.Length == 0
        return 0.0
    endif
    Form[] worn = new Form[0]
    int[] counts = new int[0]
    int i = 0
    while i < items.Length
        if akSettler.IsEquipped(items[i])
            worn.Add(items[i])
            counts.Add(1)
        endif
        i += 1
    endwhile
    if worn.Length == 0
        return 0.0
    endif
    return DPLC:Plugin.GearPower(worn, counts)
EndFunction

float Function KitGear()
    if !EscortKit
        return 0.0
    endif
    Form[] items = EscortKit.GetInventoryItems()
    if !items || items.Length == 0
        return 0.0
    endif
    int[] counts = new int[items.Length]
    int i = 0
    while i < items.Length
        counts[i] = EscortKit.GetItemCount(items[i])
        i += 1
    endwhile
    return DPLC:Plugin.GearPower(items, counts)
EndFunction

float Function SettlersGear()
    float total = 0.0
    int i = 0
    while i < SettlerCount()
        if EscortSettlers[i]
            total += SettlerGear(EscortSettlers[i])
        endif
        i += 1
    endwhile
    return total
EndFunction

; Before morale (the simulation applies it on dispatch).
float Function CurrentEscortPower()
    return DPLC:Plugin.EscortPower(EscortMinutemen, EscortSynths, SettlerCount() as float, SettlersGear(), Game.GetPlayer().GetLevel(), DPLC:Plugin.RecruitBonus(), KitGear())
EndFunction

float Function CurrentMorale()
    return DPLC:Plugin.EscortMorale(EscortMinutemen, EscortSynths, SettlerCount() as float, SettlersGear(), DPLC:Plugin.RecruitBonus(), KitGear())
EndFunction

; The optional escort kit: a container under the crate, opened from the menu. Its
; contents travel with the convoy as cargo and add to the escort's power.
Function OpenEscortKit()
    if !EscortKit
        if !DPLC_EscortLocker
            DPLC:Plugin.NoteDiagnostic("Convoy crate: DPLC_EscortLocker property is missing.")
            Debug.MessageBox("The escort locker is unavailable.")
            return
        endif
        EscortKit = PlaceAtMe(DPLC_EscortLocker, 1, true)
        EscortKit.MoveTo(self, 0.0, 0.0, -200.0)
    endif
    EscortKit.Activate(Game.GetPlayer(), true)
EndFunction

Event OnWorkshopObjectDestroyed(ObjectReference akActionRef)
    if EscortKit  ; scrapping the crate gives the kit back
        EscortKit.RemoveAllItems(Game.GetPlayer())
        EscortKit.Delete()
        EscortKit = None
    endif
EndEvent

string Function Origin()
    return DPLC:Plugin.NearestSettlementId(GetPositionX(), GetPositionY(), SettlementRange)
EndFunction

; Occupied settlements are skipped here too: a crate outside the known settlements
; (origin "") gets the full list from the plugin.
bool Function IsDestination(string asOrigin, string asNode)
    if asNode == "" || DPLC:Plugin.SettlementOccupied(asNode)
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

; The free destination after asNode in the list for asOrigin, wrapping to the first
; ("" = start from the first). "" if every one is occupied.
string Function NextDestination(string asOrigin, string asNode)
    int count = DPLC:Plugin.DestinationCount(asOrigin)
    int start = -1
    int i = 0
    while i < count && start < 0
        if DPLC:Plugin.DestinationAt(asOrigin, i) == asNode
            start = i
        endif
        i += 1
    endwhile
    int step = 1
    while step <= count
        string next = DPLC:Plugin.DestinationAt(asOrigin, (start + step) % count)
        if !DPLC:Plugin.SettlementOccupied(next)
            return next
        endif
        step += 1
    endwhile
    return ""
EndFunction

; Returns the convoy id, or a negative error code from DPLC:Plugin.Dispatch.
int Function DispatchContents()
    string origin = Origin()
    if origin == ""
        Debug.MessageBox(ErrorText(-1))
        return -1
    endif
    if !IsDestination(origin, DestinationNode)
        DestinationNode = NextDestination(origin, "")  ; first available
    endif
    if DestinationNode == ""
        Debug.Notification("No reachable Minutemen settlement for a supply run.")
        return -3
    endif

    Form[] items = new Form[0]
    int[] counts = new int[0]
    Form[] crateItems = GetInventoryItems()
    int i = 0
    while crateItems && i < crateItems.Length
        int c = GetItemCount(crateItems[i])
        if crateItems[i] && c > 0
            items.Add(crateItems[i])
            counts.Add(c)
        endif
        i += 1
    endwhile
    ; The escort kit rides along as cargo (delivered, or taken in a raid), so EscortKit-only cargo can also dispatch.
    if EscortKit
        Form[] kit = EscortKit.GetInventoryItems()
        i = 0
        while kit && i < kit.Length
            int kc = EscortKit.GetItemCount(kit[i])
            if kit[i] && kc > 0
                items.Add(kit[i])
                counts.Add(kc)
            endif
            i += 1
        endwhile
    endif
    if items.Length == 0
        Debug.Notification("The crate is empty. Mules do not carry ambition.")
        return -6
    endif

    if EscortMinutemen > MinutemenAvailable()
        EscortMinutemen = MinutemenAvailable()
    endif
    if EscortSynths > SynthsAvailable()
        EscortSynths = SynthsAvailable()
    endif
    float power = CurrentEscortPower()
    float morale = CurrentMorale()
    int id = DPLC:Plugin.Dispatch("Supply run", origin, DestinationNode, Carrier, CarrierCount, power, items, counts, EscortMinutemen, EscortSynths, morale)
    if id > 0
        DPLC:Controller ctl = DPLC_Controller as DPLC:Controller
        Container locker = DPLC_EscortLocker
        if !locker
            locker = Game.GetFormFromFile(0x00002E05, "DPLC.esp") as Container
        endif
        if ctl && locker
            ObjectReference transit = PlaceAtMe(locker, 1, true, true, false)
            if transit
                RemoveAllItems(transit, true)
                if EscortKit
                    EscortKit.RemoveAllItems(transit, true)
                endif
                ctl.TrackTransit(id, transit)
            else
                RemoveAllItems()
                if EscortKit
                    EscortKit.RemoveAllItems()
                endif
            endif
        else
            RemoveAllItems()  ; fallback when quest/locker missing
            if EscortKit
                EscortKit.RemoveAllItems()
            endif
        endif
        if SettlerCount() > 0
            (DPLC_Controller as DPLC:Controller).SendSettlers(id, origin, EscortSettlers)
        endif
        EscortSettlers = new Actor[0]
        Debug.Notification("Convoy #" + id + " has departed for " + DPLC:Plugin.NodeName(DestinationNode) + ". Route is active.")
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
    elseif aiError == -7
        return "(The enemy holds this settlement or the destination. Liberate it first.)"  ; placeholder for the writer
    endif
    return "Uplink dead. Blame the Pentagon.\n\n(See F4SE/DPLC.log.)"
EndFunction
