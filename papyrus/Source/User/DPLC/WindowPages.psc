Scriptname DPLC:WindowPages Hidden
{The command window's tabs that were holotape menus (2026-11-21): Garrisons, Posts,
 Command and Reports. Drawn with DPLC:CommandWindow.WindowShow like the Orders page;
 rows picked come to PagesRow, buttons to PagesButton.}

; ---------------------------------------------------------------- garrisons

Function RenderGarrisons(DPLC:Controller ctl) global
    string[] places = DPLC:Plugin.GarrisonPlaces()
    int sectors = DPLC:Plugin.GarrisonSectorCount()
    string[] rows = PlaceNames(ctl, places, sectors)
    string info = "GARRISONS\n"
    int pick = -1
    if places.Length == 0
        info += "No sector or settlement of ours can hold soldiers.\n"
    else
        if ctl.PGarrisonIndex < 0 || ctl.PGarrisonIndex >= places.Length
            ctl.PGarrisonIndex = 0
        endif
        pick = ctl.PGarrisonIndex
        info += rows[pick] + "\n"
        info += "Stationed: " + (GarrisonHere(ctl, places, sectors) as int) + " Minutemen\n"
        if pick < sectors
            info += "Kind: sector\n"
        else
            info += "Kind: settlement\n"
        endif
    endif
    info += "Reserve: " + (DPLC:Plugin.Manpower() as int) + " Minutemen\n"
    info += "Automatic: " + OnOff(DPLC:Plugin.AutoGarrisonOn()) + "\n"
    info += "\nMen stationed hold the place when it is attacked; the rest wait in the reserve for orders."
    if DPLC:Plugin.AutoGarrisonOn()
        info += " Automatic garrisons move them by themselves: the front gets men, the rear keeps few."
    endif
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Q|L2|-10")
    b.Add("W|X|-1")
    b.Add("E|Y|+1")
    b.Add("R|R2|+10")
    b.Add("F|L3|All the reserve")
    b.Add("X|R3|All back to the reserve")
    b.Add("G|Select|Automatic garrisons")
    b.Add("Tab|B|Close")
    string[] empty = new string[0]
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Garrisons", info, "Place", rows, pick, "", empty, -1, "", empty, -1, b)
EndFunction

string[] Function PlaceNames(DPLC:Controller ctl, string[] asPlaces, int aiSectors) global
    string[] zones = new string[0]
    string[] nodes = new string[0]
    int i = 0
    while i < asPlaces.Length
        if i < aiSectors
            zones.Add(asPlaces[i])
        else
            nodes.Add(asPlaces[i])
        endif
        i += 1
    endwhile
    string[] names = DPLC:Plugin.TargetNames(0, zones)
    string[] more = DPLC:Plugin.TargetNames(1, nodes)
    i = 0
    while i < more.Length
        names.Add(more[i])
        i += 1
    endwhile
    return names
EndFunction

float Function GarrisonHere(DPLC:Controller ctl, string[] asPlaces, int aiSectors) global
    int i = ctl.PGarrisonIndex
    if i < 0 || i >= asPlaces.Length
        return 0.0
    elseif i < aiSectors
        return DPLC:Plugin.ZoneGarrison(DPLC:Plugin.FindZone(asPlaces[i]))
    endif
    return DPLC:Plugin.SettlementGarrison(asPlaces[i])
EndFunction

string Function MoveGarrison(DPLC:Controller ctl, int aiHow) global  ; 0 -10, 1 -1, 2 +1, 3 +10, 4 all the reserve, 5 all back
    string[] places = DPLC:Plugin.GarrisonPlaces()
    int sectors = DPLC:Plugin.GarrisonSectorCount()
    if ctl.PGarrisonIndex < 0 || ctl.PGarrisonIndex >= places.Length
        return "No place picked."
    endif
    float stationed = GarrisonHere(ctl, places, sectors)
    float move = 0.0
    if aiHow == 0
        move = -10.0
    elseif aiHow == 1
        move = -1.0
    elseif aiHow == 2
        move = 1.0
    elseif aiHow == 3
        move = 10.0
    elseif aiHow == 4
        move = Math.Floor(DPLC:Plugin.Manpower())
    else
        move = -stationed
    endif
    if move < 0.0 && -move > stationed
        move = -stationed
    endif
    if move == 0.0
        return ""
    endif
    string id = places[ctl.PGarrisonIndex]
    float done = 0.0
    if ctl.PGarrisonIndex < sectors
        done = DPLC:Plugin.AssignGarrison(DPLC:Plugin.FindZone(id), move)
    else
        done = DPLC:Plugin.AssignSettlementGarrison(id, move)
    endif
    if done == 0.0 && move > 0.0
        return "No Minutemen left in the reserve."
    endif
    return ""
EndFunction

; ---------------------------------------------------------------- posts

Function RenderPosts(DPLC:Controller ctl) global
    ctl.PSiteIds = DPLC:Plugin.CheckpointSites()  ; the list changes as posts go up
    if ctl.PSiteIndex < 0 || ctl.PSiteIndex >= ctl.PSiteIds.Length
        ctl.PSiteIndex = 0
    endif
    string[] sites = new string[0]
    sites.Add("Where I stand")
    string[] named = DPLC:Plugin.TargetNames(1, ctl.PSiteIds)
    int i = 0
    while i < named.Length
        sites.Add(named[i])
        i += 1
    endwhile
    string[] sizes = new string[0]
    sizes.Add("Advised")
    int count = DPLC:Plugin.TierCount()
    i = 0
    while i < count
        sizes.Add(DPLC:Plugin.TierName(i))
        i += 1
    endwhile
    if ctl.PChosenTier >= count
        ctl.PChosenTier = -1
    endif
    ctl.POwnPostIds = DPLC:Plugin.OwnCheckpoints(ctl.PTickX, ctl.PTickY)
    if ctl.POwnPostIndex < 0 || ctl.POwnPostIndex >= ctl.POwnPostIds.Length
        ctl.POwnPostIndex = 0
    endif
    string[] posts = DPLC:Plugin.TargetNames(1, ctl.POwnPostIds)
    if ctl.PPostsPick == 0 && ctl.PSiteIds.Length == 0
        ctl.PPostsPick = 2
    elseif ctl.PPostsPick == 1 && ctl.POwnPostIds.Length == 0
        ctl.PPostsPick = 2
    endif
    int sitePick = 0
    if ctl.PPostsPick == 0
        sitePick = ctl.PSiteIndex + 1
    elseif ctl.PPostsPick == 1
        sitePick = -1
    endif
    int postPick = -1
    if ctl.PPostsPick == 1
        postPick = ctl.POwnPostIndex
    endif
    string info = PostsInfo(ctl)
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    if EmptyPostPicked(ctl) != ""
        b.Add("Enter|X|Send men")
    else
        b.Add("Enter|X|Build")
    endif
    b.Add("D|Y|Blow up our post")
    b.Add("A|Select|Automatic posts")
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Posts", info, "Build at", sites, sitePick, "Size", sizes, ctl.PChosenTier + 1, "Our posts", posts, postPick, b)
EndFunction

string Function PostsInfo(DPLC:Controller ctl) global
    string text = ""
    if ctl.PPostsPick == 1
        string post = ctl.POwnPostIds[ctl.POwnPostIndex]
        float[] claim = DPLC:Plugin.PostClaim(post)
        if claim.Length >= 5 && claim[0] > 0.5
            ; taken by the player alone (2026-11-24): empty until our men come
            text = "EMPTY POST\n" + DPLC:Plugin.NodeName(post) + "\n"
            text += "Taken from the " + DPLC:Plugin.PostLostTo(post) + ". Nobody holds it yet.\n"
            if claim[2] > 0.0
                text += (claim[2] as int) + " men on the way: there in about " + Math.Ceiling(claim[3]) + " h.\n"
            else
                text += "Send men: it needs " + (claim[4] as int) + " (reserve " + (DPLC:Plugin.Manpower() as int) + ").\n"
            endif
            text += "They come back for it in about " + Math.Ceiling(claim[1]) + " h if ours are not there.\n"
        else
            text = "OUR POST\n" + DPLC:Plugin.NodeName(post) + "\n"
            text += "Soldiers: " + DPLC:Plugin.CheckpointTroopsAt(post) + "\n"
            text += "\nBlow it up: nothing is left for the enemy; the men come home.\n"
        endif
    elseif ctl.PPostsPick == 2
        text = "A POST WHERE YOU STAND\n"
        if !ctl.PTickOutdoors
            text += "Go outdoors onto a Commonwealth road.\n"
        else
            string[] preview = DPLC:Plugin.PreviewRoadsideSite(ctl.PTickX, ctl.PTickY)
            if preview && preview.Length >= 4 && preview[0] == "1"
                text += "This spot on the road will do.\n"
                text += "Size: " + SizeText(ctl) + "\n"
                text += "\nMaterials come by convoy from the nearest settlements; the size advised follows the danger here.\n"
            else
                string reason = "Move onto a Commonwealth road away from other posts."
                if preview && preview.Length >= 4 && preview[3] != ""
                    reason = preview[3]
                endif
                text += reason + "\n"
            endif
        endif
    else
        string site = ctl.PSiteIds[ctl.PSiteIndex]
        int advised = DPLC:Plugin.SiteTier(site)
        int tier = DPLC:HolotapeUI.BuildTier(ctl, site)
        text = "POST SITE\n" + DPLC:Plugin.NodeName(site) + "\n"
        text += "Danger: " + DPLC:Plugin.SiteDanger(site) + "\n"
        text += "Advised: " + DPLC:Plugin.TierName(advised) + "\n"
        text += "Size: " + DPLC:Plugin.TierName(tier) + "\n"
        text += "Soldiers: " + DPLC:Plugin.TierTroops(tier) + " of " + (DPLC:Plugin.Manpower() as int) + "\n"
        if tier < advised
            text += "Too small for this danger: likely overrun.\n"
        elseif tier > advised
            text += "Bigger than needed: more men and materials.\n"
        endif
        text += "Needs: " + DPLC:Checkpoints3D.MaterialsText(ctl, tier) + "\n"
        string payer = DPLC:Checkpoints3D.CheckpointPayer(ctl, site, tier)
        if payer == ""
            text += "The 5 nearest settlements lack some of it.\n"
        else
            text += "From " + DPLC:Plugin.NodeName(payer) + " and nearby, by convoy, then " + (DPLC:Plugin.CheckpointBuildHours() as int) + " h to build.\n"
        endif
    endif
    text += "Automatic: " + OnOff(DPLC:Plugin.AutoCheckpoints()) + " (" + DPLC:Plugin.AutoCheckpointCount() + " built)"
    return text
EndFunction

string Function SizeText(DPLC:Controller ctl) global
    if ctl.PChosenTier < 0
        return "advised"
    endif
    return DPLC:Plugin.TierName(ctl.PChosenTier)
EndFunction

; The picked one of our posts when it stands empty (taken by the player alone), else "".
string Function EmptyPostPicked(DPLC:Controller ctl) global
    if ctl.PPostsPick != 1 || !ctl.POwnPostIds || ctl.POwnPostIndex >= ctl.POwnPostIds.Length
        return ""
    endif
    string post = ctl.POwnPostIds[ctl.POwnPostIndex]
    float[] claim = DPLC:Plugin.PostClaim(post)
    if claim.Length >= 1 && claim[0] > 0.5
        return post
    endif
    return ""
EndFunction

string Function SendMen(DPLC:Controller ctl, string asPost) global
    float hours = DPLC:Plugin.SendMenToPost(asPost)
    if hours == -2.0
        return "Nobody in the reserve to send to " + DPLC:Plugin.NodeName(asPost) + "."
    elseif hours < 0.0
        return "Men are already on the way to " + DPLC:Plugin.NodeName(asPost) + "."
    endif
    return "Men set off for " + DPLC:Plugin.NodeName(asPost) + ": there in about " + Math.Ceiling(hours) + " h."
EndFunction

string Function BuildPost(DPLC:Controller ctl) global
    string empty = EmptyPostPicked(ctl)
    if empty != ""
        return SendMen(ctl, empty)
    endif
    if ctl.PPostsPick == 1
        return "Pick a site to build at, or Where I stand."
    elseif ctl.PPostsPick == 2
        if !ctl.PTickOutdoors
            return "Go outdoors onto a Commonwealth road."
        endif
        string[] preview = DPLC:Plugin.PreviewRoadsideSite(ctl.PTickX, ctl.PTickY)
        if !preview || preview.Length < 4 || preview[0] != "1"
            if preview && preview.Length >= 4 && preview[3] != ""
                return preview[3]
            endif
            return "Move onto a Commonwealth road away from other posts."
        endif
        bool createdNew = preview[1] != "1"
        string node = DPLC:Plugin.RoadsideSite(ctl.PTickX, ctl.PTickY)
        if node == "" || DPLC:Plugin.SiteTier(node) < 0
            if createdNew && node != ""
                DPLC:Plugin.RollbackRoadside(node)
            endif
            return "A post cannot stand here."
        endif
        if !BuildAt(ctl, node) && createdNew
            DPLC:Plugin.RollbackRoadside(node)  ; nothing went: the spot is not kept
        endif
        return ctl.PWindowNote
    endif
    if ctl.PSiteIds.Length == 0
        return "Every chokepoint is held."
    endif
    BuildAt(ctl, ctl.PSiteIds[ctl.PSiteIndex])
    return ctl.PWindowNote
EndFunction

; Sends the construction convoy; its answer goes to ctl.PWindowNote. True if it left.
bool Function BuildAt(DPLC:Controller ctl, string asSite) global
    int tier = DPLC:HolotapeUI.BuildTier(ctl, asSite)
    int troops = DPLC:Plugin.TierTroops(tier)
    if DPLC:Plugin.Manpower() < troops as float
        ctl.PWindowNote = "This post needs " + troops + " soldiers: not enough in the reserve."
        return false
    endif
    string payer = DPLC:Checkpoints3D.CheckpointPayer(ctl, asSite, tier)
    if payer == ""
        ctl.PWindowNote = "The 5 settlements nearest to " + DPLC:Plugin.NodeName(asSite) + " lack some of the materials."
        return false
    endif
    int id = DPLC:Checkpoints3D.SendBuildConvoy(ctl, asSite, payer, false, tier)
    if id <= 0
        ctl.PWindowNote = "The convoy cannot go (the site is taken, or no road)."
        return false
    endif
    ctl.PChosenTier = -1  ; the next site starts from the advice again
    DPLC:HolotapeUI.HoloClearMarker(ctl)
    ctl.PWindowNote = "Convoy #" + id + " left " + DPLC:Plugin.NodeName(payer) + " for " + DPLC:Plugin.NodeName(asSite) + " with " + troops + " soldiers; then " + (DPLC:Plugin.CheckpointBuildHours() as int) + " h to build."
    return true
EndFunction

string Function BlowUpPost(DPLC:Controller ctl) global
    if ctl.PPostsPick != 1 || !ctl.POwnPostIds || ctl.POwnPostIndex >= ctl.POwnPostIds.Length
        return "Pick one of our posts first."
    endif
    string post = ctl.POwnPostIds[ctl.POwnPostIndex]
    if !DPLC:Plugin.ScuttleCheckpoint(post)
        return DPLC:Plugin.NodeName(post) + " is not ours any more."
    endif
    DPLC:HolotapeUI.HoloClearMarker(ctl)
    if post == ctl.PSetNode
        DPLC:Checkpoints3D.ClearCheckpointSet(ctl)  ; it is gone in 3D too
    endif
    ctl.PPostsPick = 2
    return "The post at " + DPLC:Plugin.NodeName(post) + " is blown up. The men come home."
EndFunction

Function MarkNode(DPLC:Controller ctl, string asNode) global
    DPLC:HolotapeUI.ShowMarker(ctl, DPLC:HolotapeUI.PlaceOrderMarker(ctl, DPLC:Plugin.NodePosition(asNode)), DPLC:WorldData.NodeLocation(ctl, asNode))
EndFunction

; ---------------------------------------------------------------- command

Function RenderCommand(DPLC:Controller ctl) global
    string[] stances = new string[4]
    stances[0] = "Off"
    stances[1] = "Attack"
    stances[2] = "Hold"
    stances[3] = "Fall back"
    string[] commanders = new string[3]
    commanders[0] = "None"
    commanders[1] = "Preston Garvey"
    commanders[2] = "Ronnie Shaw"
    int stance = DPLC:Plugin.FrontStanceNow()
    string info = "COMMAND\n"
    float[] n = DPLC:Plugin.ArmyNumbers()
    if n.Length >= 6
        info += "Army: " + (n[0] as int) + " Minutemen\n"
        info += "Reserve: " + (n[1] as int) + " of " + (n[2] as int) + "\n"
        info += "Weapon kits: " + (n[3] as int) + " (" + ((n[5] * 100.0) as int) + "% armed)\n"
        info += "Supplies: " + (n[4] as int) + "\n"
    endif
    info += "Front: " + stances[stance] + "\n"
    string fc = DPLC:Plugin.FrontCommanderName()
    if fc == ""
        fc = "nobody (appoint one in the Soldiers tab: until then the front waits)"
    endif
    info += "Front commander: " + fc + "\n"
    info += "Field commander: " + commanders[ctl.PCommanderNow] + "\n"
    info += "Auto garrisons: " + OnOff(DPLC:Plugin.AutoGarrisonOn()) + "\n"
    info += "Quartermaster: " + OnOff(DPLC:Plugin.QuartermasterOn()) + "\n"
    if stance == 0
        info += "\nFront commander off: you give every order."
    elseif stance == 1
        info += "\nAttack: armies go out on their own."
    elseif stance == 2
        info += "\nHold: keep what we have."
    else
        info += "\nFall back: save garrisons that cannot hold."
    endif
    if DPLC:Plugin.QuartermasterOn()
        info += " The quartermaster sends food, water and aid to " + DPLC:Plugin.NodeName(DPLC:Plugin.ArsenalNode()) + " from the settlements with the safest roads (never weapons, armor or ammo)."
    endif
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("G|Y|Automatic garrisons")
    b.Add("U|Select|Quartermaster")
    b.Add("Tab|B|Close")
    string[] empty = new string[0]
    ; agents have their own tab (2026-11-22)
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Command", info, "Front commander", stances, stance, "Field commander", commanders, ctl.PCommanderNow, "", empty, -1, b)
EndFunction

; ---------------------------------------------------------------- reports

string[] Function ReportNames(DPLC:Controller ctl) global
    string[] r = new string[9]
    r[0] = "Morning report"
    r[1] = "Named soldiers"
    r[2] = "Army and arsenal"
    r[3] = "Sectors"
    r[4] = "Battles"
    r[5] = "Threat"
    r[6] = "Convoys"
    r[7] = "Chokepoints"
    r[8] = "Statistics"
    return r
EndFunction

string Function ReportText(DPLC:Controller ctl, int aiKind) global
    if aiKind == 0
        return DPLC:Plugin.DailyReportText()
    elseif aiKind == 1
        return DPLC:Plugin.RosterReportText()
    elseif aiKind == 2
        float[] n = DPLC:Plugin.ArmyNumbers()
        if n.Length < 6
            return ""
        endif
        return "Army: " + (n[0] as int) + " Minutemen\nReserve: " + (n[1] as int) + " of " + (n[2] as int) + "\nWeapon kits: " + (n[3] as int) + " (" + ((n[5] * 100.0) as int) + "% armed)\nSupplies: " + (n[4] as int) + "\n\nBring weapons, ammo and aid to The Castle by convoy."
    elseif aiKind == 3
        return DPLC:Plugin.WarReport()
    elseif aiKind == 4
        return DPLC:Plugin.BattleReport()
    elseif aiKind == 5
        return DPLC:Plugin.ThreatReport()
    elseif aiKind == 6
        return DPLC:Plugin.ConvoyReport()
    elseif aiKind == 7
        return DPLC:Plugin.ChokepointReport()
    endif
    return DPLC:Plugin.StatsReport()
EndFunction

Function RenderReports(DPLC:Controller ctl) global
    string[] names = ReportNames(ctl)
    if ctl.PReportKind < 0 || ctl.PReportKind >= names.Length
        ctl.PReportKind = 0
    endif
    string[] lines = DPLC:Plugin.TextLines(ReportText(ctl, ctl.PReportKind), 80)
    int per = ctl.REPORT_LINES
    int pages = (lines.Length + per - 1) / per
    if pages < 1
        pages = 1
    endif
    if ctl.PReportPage >= pages
        ctl.PReportPage = pages - 1
    elseif ctl.PReportPage < 0
        ctl.PReportPage = 0
    endif
    string info = names[ctl.PReportKind] + "\n"
    if lines.Length == 0
        info += "Nothing to report.\n"
    endif
    int i = ctl.PReportPage * per
    int stop = i + per
    while i < lines.Length && i < stop
        info += lines[i] + "\n"
        i += 1
    endwhile
    if pages > 1
        info += "\nPage " + (ctl.PReportPage + 1) + " of " + pages
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Previous page")
    b.Add("E|R2|Next page")
    b.Add("Tab|B|Close")
    string[] empty = new string[0]
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Reports", info, "Report", names, ctl.PReportKind, "", empty, -1, "", empty, -1, b)
EndFunction

; ---------------------------------------------------------------- rows and buttons

Function PagesRow(DPLC:Controller ctl, int aiList, int aiIndex) global
    int screen = ctl.PWindowScreen
    if screen == ctl.WINDOW_AGENTS || screen == ctl.WINDOW_RELIEF
        DPLC:Agents.Row(ctl, aiList, aiIndex)
    elseif screen == ctl.WINDOW_SOLDIERS
        DPLC:Soldiers.Row(ctl, aiList, aiIndex)
    elseif screen == ctl.WINDOW_PLACES
        DPLC:PlacesPage.Row(ctl, aiList, aiIndex)
    elseif screen == ctl.WINDOW_GARRISONS
        if aiList == 1
            ctl.PGarrisonIndex = aiIndex
        endif
    elseif screen == ctl.WINDOW_POSTS
        if aiList == 1
            if aiIndex == 0
                ctl.PPostsPick = 2
            elseif ctl.PSiteIds && aiIndex - 1 < ctl.PSiteIds.Length
                ctl.PPostsPick = 0
                ctl.PSiteIndex = aiIndex - 1
                MarkNode(ctl, ctl.PSiteIds[ctl.PSiteIndex])
            endif
        elseif aiList == 2
            ctl.PChosenTier = aiIndex - 1  ; row 0: advised
        elseif aiList == 3 && ctl.POwnPostIds && aiIndex < ctl.POwnPostIds.Length
            ctl.PPostsPick = 1
            ctl.POwnPostIndex = aiIndex
            MarkNode(ctl, ctl.POwnPostIds[aiIndex])
        endif
    elseif screen == ctl.WINDOW_COMMAND
        if aiList == 1 && aiIndex >= 0 && aiIndex < 4
            DPLC:Plugin.SetFrontStance(aiIndex)
        elseif aiList == 2 && aiIndex >= 0 && aiIndex < 3
            ctl.PCommanderNow = aiIndex
            DPLC:Plugin.SetFieldCommander(aiIndex)
        endif
    elseif screen == ctl.WINDOW_REPORTS
        if aiList == 1
            ctl.PReportKind = aiIndex
            ctl.PReportPage = 0
        endif
    endif
EndFunction

; True when the window closed.
bool Function PagesButton(DPLC:Controller ctl, int aiIndex) global
    int screen = ctl.PWindowScreen
    string note = ""
    if screen == ctl.WINDOW_AGENTS || screen == ctl.WINDOW_RELIEF
        return DPLC:Agents.Button(ctl, aiIndex)
    elseif screen == ctl.WINDOW_SOLDIERS
        return DPLC:Soldiers.Button(ctl, aiIndex)
    elseif screen == ctl.WINDOW_PLACES
        return DPLC:PlacesPage.Button(ctl, aiIndex)
    elseif screen == ctl.WINDOW_GARRISONS
        if aiIndex <= 5
            note = MoveGarrison(ctl, aiIndex)
        elseif aiIndex == 6
            DPLC:Plugin.SetAutoGarrison(!DPLC:Plugin.AutoGarrisonOn())
            note = "Automatic garrisons: " + OnOff(DPLC:Plugin.AutoGarrisonOn()) + "."
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    elseif screen == ctl.WINDOW_POSTS
        if aiIndex == 0
            note = BuildPost(ctl)
        elseif aiIndex == 1
            note = BlowUpPost(ctl)
        elseif aiIndex == 2
            DPLC:Plugin.SetAutoCheckpoints(!DPLC:Plugin.AutoCheckpoints())
            if DPLC:Plugin.AutoCheckpoints()
                note = "Automatic posts: ON. At most one a day, on the most dangerous chokepoint."
            else
                note = "Automatic posts: OFF. Those built stay; quiet ones are left unmanned."
            endif
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    elseif screen == ctl.WINDOW_COMMAND
        if aiIndex == 0
            DPLC:Plugin.SetAutoGarrison(!DPLC:Plugin.AutoGarrisonOn())
            note = "Automatic garrisons: " + OnOff(DPLC:Plugin.AutoGarrisonOn()) + "."
        elseif aiIndex == 1
            DPLC:Plugin.SetQuartermaster(!DPLC:Plugin.QuartermasterOn())
            note = "Quartermaster: " + OnOff(DPLC:Plugin.QuartermasterOn()) + "."
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    elseif screen == ctl.WINDOW_REPORTS
        if aiIndex == 0
            ctl.PReportPage -= 1
        elseif aiIndex == 1
            ctl.PReportPage += 1
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    endif
    ctl.PWindowNote = note
    if note != ""
        DPLC:CommandWindow.WindowToast(ctl, note)
    endif
    return false
EndFunction

string Function OnOff(bool abOn) global
    if abOn
        return "ON"
    endif
    return "OFF"
EndFunction
