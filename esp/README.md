# DPLC.esp

Backup of the plugin made in the Creation Kit.

While the CK work is in progress, the CK edits `Fallout 4\Data\DPLC.esp`
directly (a loose file, not managed by Vortex). After each CK session, copy it
here and commit. Masters: `Fallout4.esm` only; no vanilla records are edited.

| Part | Records |
|---|---|
| A | `QUST DPLC_Controller` (alias `SOSTarget`, objective 10, `DPLC:Controller`) |
| B6 | `AVIF DPLC_DestinationSlots`; `MESG DPLC_ConvoyDestinationMenu` (owner quest DPLC_Controller, buttons `<Alias=DestSlot1..9>` with `GetValue DPLC_DestinationSlots > n`, then Back); quest location aliases DestSlot1..9 (IDs 1..9) and DestChosen (10); main menu text shows `<Alias=DestChosen>` |
| E | quest location alias `WarSector` (ID 11); `MESG DPLC_ZoneAttackMenu` (owner quest DPLC_Controller, text with `<Alias=WarSector>`, `%.0f`, `%.1f`; buttons Defend, Withdraw); Controller property `DPLC_ZoneAttackMenu` |
| B | `MESG DPLC_ConvoyCrateMenu` (4 buttons), `CONT DPLC_ConvoyCrate` "Convoy Crate" (copy of FootLocker01, no respawn, empty, `DPLC:ConvoyCrate`), `COBJ DPLC_co_ConvoyCrate` (Furniture > Containers, steel 2, wood 4) |
| F | `CONT DPLC_EscortLocker` "Escort gear" (copy of FootLocker01, empty, no script, no respawn); `MESG DPLC_ConvoyEscortMenu` (5 lines, 8 buttons); `DPLC_ConvoyCrateMenu` now 3 lines and 6 buttons; crate properties `DPLC_ConvoyEscortMenu`, `DPLC_EscortLocker` (2026-10-31) |
| C | quest ref alias `OrderTarget` (15), location alias `OrderLocation` (16), objective 40 "C.H.A.S.E. target: <Alias=OrderLocation>" -> alias 15; `MESG DPLC_OrderConfirmMenu` (Send, Cancel); `TERM DPLC_HolotapeMain/Orders/Battles/Reports` (items call `DPLC:HoloMenu.Run(page, item)` from fragments); `NOTE DPLC_ChaseHolotape` (Terminal -> DPLC_HolotapeMain); Controller properties `DPLC_OrderConfirmMenu`, `DPLC_ChaseHolotape` (2026-10-31). The CK-compiled fragment scripts are backed up in `esp/Scripts/Fragments/Terminals/` (loose in the game's `Data\Scripts\Fragments\Terminals`, like the esp) |
| H | `TERM DPLC_HolotapeCheckpoints` (page 4: Next site, Build checkpoint, Automatic checkpoints: on/off; fragments `DPLC:HoloMenu.Run(4, 1..3)`, compiled as `TERM_DPLC_HolotapeCheckpoint_01004C71.pex`); `DPLC_HolotapeMain` item 5 `Checkpoints` -> it (2026-11-01) |
| I | `DPLC_HolotapeOrders` items 13 `Take an enemy post`, 14 `Feint at an enemy sector` (`DPLC:HoloMenu.Run(1, 13/14)`); `DPLC_HolotapeCheckpoints` items 4 `Next post of ours`, 5 `Blow up that post` (`DPLC:HoloMenu.Run(4, 4/5)`) (2026-11-01, fragments recompiled by the CK) |
| G | quest ref collection alias `OccupiedWorkshops` (ID 12), objective 20 "Liberate occupied settlements" -> alias 12; ref alias `DefendTarget` (13), location alias `DefendLocation` (14, Stores Text), objective 30 "Defend <Alias=DefendLocation>" -> alias 13 (2026-10-31) |
| R | `DPLC_HolotapeMain` keeps three items: `Command window` (`DPLC:HoloMenu.Run(0, 1)`), `War map` (`Run(0, 2)`), `Post where I stand` (`Run(0, 4)`); the sub-menu terminals `DPLC_HolotapeOrderPage/Orders/BattlePage/Battles/Reports/Checkpoints/Command` deleted (their pages are tabs of the command window); only `TERM_DPLC_HolotapeMain_010044D6.pex` is left among the fragments (2026-11-21) |
| S | `DPLC_Controller` ref collection alias `InsideSquad` (23, optional) with package `DPLC_FollowPlayerInside` (FollowPlayer template: loitering, loiter hellos, warp on fast travel off; Treat As Player Follower, run) for our men inside a place (2026-11-21) |
| T | `DPLC_Controller` ref collection alias `PostGuards` (24, optional) with package `DPLC_PostSandbox` (Sandbox template, near editor location 700, sitting/eating/idle markers/furniture/conversation/wandering on, sleeping off, combat not ignored) for men at posts, held sectors and camps (2026-11-22) |
| U | ref collection alias `PostWatch` (25, optional) with package `DPLC_PostWatch` (Sit template, sit target = linked reference) for the man on watch; package `DPLC_PostSleep` (Sleep template, near linked reference 1200, 22:00 for 8 h, locking off) first in `PostGuards`, before `DPLC_PostSandbox`, now near linked reference 1200 (2026-11-22) |
| W | `DPLC_CleanUSFlags` (MSWP 0x0100BE77): one entry `SetDressing\clothflag01alpha.bgsm` -> `DPLC\Flags\ClothFlag01Clean.BGSM`; the scripts set the full remap list at load (clean U.S. flags at held places; balance.json `cleanFlagSwap`) (2026-11-28) |
| X | `CONT DPLC_ConvoyCrate` model `DPLC\ChaseCrate.nif` (the C.H.A.S.E. supply crate, lid animated); `DPLC_EscortLocker` keeps FootLocker01 (2026-12-05) |
