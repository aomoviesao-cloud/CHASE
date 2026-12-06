Scriptname DPLC:Watch Hidden

; The watch at posts and camps, ours and theirs (2026-11-22). At each watch post of a
; place (its guard post or tower, or an invisible place to stand watch where it has none)
; one of its men stands watch: he is in the PostWatch collection (CK part U: package
; DPLC_PostWatch uses the furniture he is linked to) and out of PostGuards. The others
; live round their home (PostGuards: sandbox by day, sleep at night). Every
; WATCH_SHIFT_HOURS another man takes over; a dead watcher is replaced at the next
; minute check. Without CK part U nobody is set apart: all live round the home.

RefCollectionAlias Function Crowd(DPLC:Controller ctl) global
    return ctl.GetAlias(ctl.POST_WATCH_ALIAS) as RefCollectionAlias
EndFunction

; Heading (game angle: 0 north, clockwise) of a step dx, dy.
float Function HeadingOf(float afDx, float afDy) global
    if afDy == 0.0
        if afDx >= 0.0
            return 90.0
        endif
        return 270.0
    endif
    float a = Math.atan(afDx / afDy)
    if afDy < 0.0
        a += 180.0
    endif
    if a < 0.0
        a += 360.0
    endif
    return a
EndFunction

; An invisible place to stand watch at afX, afY, facing afHeading; None if not placed.
; When afZ > -999998.0, place at exact elevation (e.g. rooftop overwatch) without snapping down.
ObjectReference Function PlaceWatchPost(DPLC:Controller ctl, ObjectReference akNear, float afX, float afY, float afHeading, float afZ = -1000000.0) global
    Form base = Game.GetFormFromFile(ctl.WATCH_POST_FORM, "Fallout4.esm")
    if !base || !akNear
        return None
    endif
    ObjectReference post = akNear.PlaceAtMe(base)
    if post
        if afZ > -999998.0
            DPLC:Plugin.PlaceRefTransform(post, afX, afY, afZ, 0.0, 0.0, afHeading)
        else
            post.SetPosition(afX, afY, akNear.GetPositionZ())
            DPLC:Ground.Settle(post, false)
            post.SetAngle(0.0, 0.0, afHeading)
        endif
    endif
    return post
EndFunction

; The men of one place: they live round akHome; akPosts are its watch posts. At most one
; man fewer than the men stands watch (one man alone stands watch).
Function Settle(DPLC:Controller ctl, ObjectReference akHome, Actor[] akMen, ObjectReference[] akPosts) global
    if !akHome || !akMen || akMen.Length == 0
        return
    endif
    if !ctl.PWatchMen
        ctl.PWatchPosts = new ObjectReference[0]
        ctl.PWatchHomes = new ObjectReference[0]
        ctl.PWatchOn = new Actor[0]
        ctl.PWatchMen = new Actor[0]
        ctl.PWatchMenHome = new ObjectReference[0]
    endif
    ; read once: each ctl.X is a call
    ObjectReference[] posts = ctl.PWatchPosts
    ObjectReference[] homes = ctl.PWatchHomes
    Actor[] on = ctl.PWatchOn
    Actor[] men = ctl.PWatchMen
    ObjectReference[] menHome = ctl.PWatchMenHome
    RefCollectionAlias watch = Crowd(ctl)
    int watchers = 0
    if watch && akPosts
        watchers = akPosts.Length
        if watchers > akMen.Length - 1
            watchers = akMen.Length - 1
        endif
        if watchers < 1 && akPosts.Length > 0
            watchers = 1
        endif
    endif
    Actor[] rest = new Actor[0]  ; the men off watch: into PostGuards together, below
    int i = 0
    while i < akMen.Length
        Actor man = akMen[i]
        if man && men.Length < 120
            men.Add(man)
            menHome.Add(akHome)
            if i < watchers && akPosts[i]
                posts.Add(akPosts[i])
                homes.Add(akHome)
                on.Add(man)
                TakeWatch(ctl, watch, man, akPosts[i])
            else
                rest.Add(man)
            endif
        endif
        i += 1
    endwhile
    DPLC:MoraleAndCrowd.SandboxGroup(ctl, rest, akHome)
    float now = Utility.GetCurrentGameTime()
    if ctl.PWatchNext < now
        ctl.PWatchNext = now + ctl.WATCH_SHIFT_HOURS / 24.0
    endif
EndFunction

Function TakeWatch(DPLC:Controller ctl, RefCollectionAlias akWatch, Actor akMan, ObjectReference akPost) global
    DPLC:MoraleAndCrowd.SandboxOut(ctl, akMan)
    akMan.SetLinkedRef(akPost)
    akWatch.AddRef(akMan)
    akMan.EvaluatePackage()
EndFunction

; Off the registry and out of the watch (he is deleted, or leaves the place).
Function Forget(DPLC:Controller ctl, Actor akWho) global
    Actor[] men = ctl.PWatchMen
    if !men || !akWho
        return
    endif
    int i = men.Find(akWho)
    if i >= 0
        men.Remove(i)
        ctl.PWatchMenHome.Remove(i)
    endif
    Actor[] on = ctl.PWatchOn
    int j = on.Find(akWho)
    if j >= 0
        on[j] = None
        RefCollectionAlias watch = Crowd(ctl)
        if watch
            watch.RemoveRef(akWho)
        endif
    endif
EndFunction

; Posts whose place has no men left (the set or camp was taken down) go off the registry.
Function Prune(DPLC:Controller ctl) global
    ObjectReference[] posts = ctl.PWatchPosts
    if !posts
        return
    endif
    ObjectReference[] homes = ctl.PWatchHomes
    Actor[] on = ctl.PWatchOn
    ObjectReference[] menHome = ctl.PWatchMenHome
    RefCollectionAlias watch = Crowd(ctl)
    int i = posts.Length
    while i > 0
        i -= 1
        if menHome.Find(homes[i]) < 0
            if on[i] && watch
                watch.RemoveRef(on[i])
            endif
            posts.Remove(i)
            homes.Remove(i)
            on.Remove(i)
        endif
    endwhile
EndFunction

; Once a minute: a dead or missing watcher is replaced; at the change of the watch each
; post gets the next man of its place (not one in a fight).
Function Shift(DPLC:Controller ctl) global
    ObjectReference[] posts = ctl.PWatchPosts
    if !posts || posts.Length == 0
        return
    endif
    float now = Utility.GetCurrentGameTime()
    bool change = now >= ctl.PWatchNext
    ObjectReference[] homes = ctl.PWatchHomes
    Actor[] on = ctl.PWatchOn
    RefCollectionAlias watch = Crowd(ctl)
    if !watch
        return
    endif
    int i = 0
    while i < posts.Length
        Actor w = on[i]
        bool gone = !w || w.IsDead()
        if gone || (change && !w.IsInCombat())
            Actor next = NextMan(ctl, homes[i], w)
            if next
                if w && !gone
                    watch.RemoveRef(w)
                    DPLC:MoraleAndCrowd.Sandbox(ctl, w, true, homes[i])
                elseif w
                    watch.RemoveRef(w)  ; the dead out of the collection
                endif
                on[i] = next
                TakeWatch(ctl, watch, next, posts[i])
            endif
        endif
        i += 1
    endwhile
    if change
        ctl.PWatchNext = now + ctl.WATCH_SHIFT_HOURS / 24.0
    endif
EndFunction

; The next man of the place after akNow, alive, not on watch, not fighting.
Actor Function NextMan(DPLC:Controller ctl, ObjectReference akHome, Actor akNow) global
    Actor[] men = ctl.PWatchMen
    ObjectReference[] menHome = ctl.PWatchMenHome
    Actor[] on = ctl.PWatchOn
    int count = men.Length
    if count == 0
        return None
    endif
    int start = -1
    if akNow
        start = men.Find(akNow)
    endif
    int n = 1
    while n <= count
        int idx = (start + n) % count
        if idx < 0
            idx += count
        endif
        Actor m = men[idx]
        if m && m != akNow && menHome[idx] == akHome && on.Find(m) < 0 && !m.IsDead() && !m.IsInCombat()
            return m
        endif
        n += 1
    endwhile
    return None
EndFunction
