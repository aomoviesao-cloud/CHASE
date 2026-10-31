Scriptname DPLC:HoloMenu Hidden
{Called by the C.H.A.S.E. holotape's menu item fragments (docs/CK_SETUP.md part C):
   DPLC:HoloMenu.Run(<menu page>, <item number>)
 Uses only vanilla scripts, so the Creation Kit can compile the fragments; the work is
 done by DPLC:Controller.HoloRun, reached by name.}

Function Run(int aiPage, int aiItem) global
    Quest controller = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as Quest  ; DPLC_Controller
    if !controller
        return
    endif
    ScriptObject ctl = controller.CastAs("DPLC:Controller")
    if !ctl
        return
    endif
    Var[] args = new Var[2]
    args[0] = aiPage
    args[1] = aiItem
    ctl.CallFunctionNoWait("HoloRun", args)
EndFunction
