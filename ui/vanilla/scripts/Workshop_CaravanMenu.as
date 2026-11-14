package
{
   import Shared.AS3.BSButtonHintBar;
   import Shared.AS3.BSButtonHintData;
   import Shared.AS3.BSScrollingList;
   import Shared.GlobalFunc;
   import Shared.IMenu;
   import Shared.PlatformChangeEvent;
   import flash.display.MovieClip;
   import flash.display.Shape;
   import flash.display.Sprite;
   import flash.events.Event;
   import flash.events.KeyboardEvent;
   import flash.events.MouseEvent;
   import flash.geom.ColorTransform;
   import flash.text.TextField;
   import flash.text.TextFormat;
   import flash.utils.getTimer;

   // The C.H.A.S.E. command window, built on the game's own Workshop supply line
   // menu (Interface/Workshop_CaravanMenu.swf from Fallout4 - Interface.ba2): its
   // lists, brackets, fonts and button bar. `xmake dplc-ui` swaps this class in and
   // writes Interface/DPLCMenu.swf. It only shows what Papyrus sends
   // (DPLC:Controller.WindowRender) and reports clicks:
   //   root1.SetColor(0xRRGGBB)
   //   root1.Show(title, info, t1, a1, s1, t2, a2, s2, t3, a3, s3, buttons)
   //     t = list title ("" hides the list), a = rows, s = picked row (-1 none),
   //     buttons = "Key|Pad|Label" (Key: Enter, Tab, or a letter; Pad: the game's
   //     controller button name without its prefix: A B X Y L1 R1 L2 R2 L3 R3 Select
   //     Start, or empty)
   //   root1.Pad(code): a controller button from Papyrus (F4SE key codes 266-281),
   //     used when the game does not hand the menu its own controller events
   //   f4se.SendExternalEvent("DPLC_Menu", list, index)
   //     list 1..3 = a row, 0 = a button, -1 = the window is ready, -2 = close
   // Controller: up/down move in the column in focus, left/right or LB/RB change
   // column, A picks, B closes, the other buttons as their hints show.
   public class Workshop_CaravanMenu extends IMenu
   {
      public var BGSCodeObj:Object;
      public var Header_tf:TextField;
      public var CaravanList_mc:BSScrollingList;
      public var ConfirmMessage_tf:TextField;
      public var ButtonHintBar_mc:BSButtonHintBar;
      public var BracketContainer_mc:MovieClip;

      private static const LIST_X:Array = [72, 362, 652];
      private static const LIST_W:Number = 262;   // the game's list entries are this wide
      private static const LIST_Y:Number = 176;
      private static const ROWS:int = 15;
      private static const ROW_H:Number = 28;
      private static const INFO_X:Number = 948;
      private static const INFO_W:Number = 262;
      private static const FRAME_TOP:Number = 132;
      private static const FRAME_BOTTOM:Number = 618;

      private var lists:Array;
      private var heads:Array;
      private var picks:Array;
      private var info:Sprite;
      private var frames:Shape;
      private var backdrop:Shape;
      private var keys:Array;
      private var pads:Array;
      private var sentReady:Boolean;
      private var focusList:int = 1;     // the column the controller moves in
      private var lastNative:int = -1000;  // getTimer() of the game's own last pad/arrow input
      private var onPad:Boolean = false;   // button hints show controller buttons

      public function Workshop_CaravanMenu()
      {
         super();
         this.BGSCodeObj = new Object();
         this.lists = [];
         this.heads = [];
         this.picks = [-1, -1, -1];
         this.keys = [];
         this.pads = [];
         this.sentReady = false;
         this.backdrop = new Shape();
         this.backdrop.graphics.beginFill(0, 0.72);
         this.backdrop.graphics.drawRect(0, 0, 1280, 720);
         this.backdrop.graphics.endFill();
         this.addChildAt(this.backdrop, 0);
         this.ConfirmMessage_tf.visible = false;
         if (this.BracketContainer_mc != null)
         {
            this.BracketContainer_mc.visible = false;
         }
         this.Header_tf.x = LIST_X[0];
         this.Header_tf.y = 58;
         this.Header_tf.width = 1136;
         this.frames = new Shape();
         this.addChild(this.frames);
         this.SetupList(this.CaravanList_mc, 0);
         this.lists.push(this.CaravanList_mc);
         var i:int = 1;
         while (i < 3)
         {
            var list:CaravanList = new CaravanList();
            this.SetupList(list, i);
            this.addChild(list);
            this.lists.push(list);
            i++;
         }
         i = 0;
         while (i < 3)
         {
            var head:TextField = this.MakeText(LIST_X[i] + 4, FRAME_TOP + 6, LIST_W, 30, false, 18);
            head.alpha = GlobalFunc.DIMMED_ALPHA;
            this.addChild(head);
            this.heads.push(head);
            i++;
         }
         this.info = new Sprite();
         this.info.x = INFO_X;
         this.info.y = LIST_Y;
         this.addChild(this.info);
         this.DrawFrames();
         this.addEventListener(Event.ENTER_FRAME, this.onFirstFrame);
      }

      private function SetupList(param1:BSScrollingList, param2:int) : void
      {
         param1.x = LIST_X[param2];
         param1.y = LIST_Y;
         param1.listEntryClass = "CaravanListEntry";
         param1.numListItems = ROWS;
         if (param1.border != null)
         {
            var was:Number = param1.border.height;
            param1.border.height = ROWS * ROW_H + 6;  // the border sets how many rows fit
            if (param1.ScrollDown != null)
            {
               param1.ScrollDown.y += param1.border.height - was;
            }
         }
         param1.restoreListIndex = false;
         param1.textOption = "Shrink To Fit";
         param1.verticalSpacing = 0;
         param1.disableSelection = false;
         var me:Workshop_CaravanMenu = this;
         param1.addEventListener(BSScrollingList.ITEM_PRESS, function(e:Event):void { me.OnRowPress(param2); });
         param1.addEventListener(MouseEvent.ROLL_OUT, function(e:Event):void { me.RestorePick(param2); });
      }

      // Seen in game 2026-11-13: array items from Papyrus come wrapped as
      // {"__var__": value} (UI.Invoke turns Vars into objects) and showed as
      // "[object Object]".
      private static function Str(param1:*) : String
      {
         if (param1 != null && typeof param1 == "object" && param1.hasOwnProperty("__var__"))
         {
            return String(param1["__var__"]);
         }
         return String(param1);
      }

      // A text field in the game's font. Seen in game 2026-11-13: text fields made
      // here showed boxes for every letter (they never found the game's font), while
      // the list rows' fields, laid out in the game's file, show any text. So each
      // one is a list row's own field, taken out of a fresh row; only its size,
      // colour and alignment change, never its font.
      private function MakeText(param1:Number, param2:Number, param3:Number, param4:Number, param5:Boolean, param6:Number) : TextField
      {
         var entry:CaravanListEntry = new CaravanListEntry();
         var t:TextField = entry.textField;
         if (t == null)
         {
            t = new TextField();
         }
         else
         {
            entry.removeChild(t);
         }
         var fmt:TextFormat = t.defaultTextFormat;
         fmt.size = param6;
         fmt.color = 0xFFFFFF;  // white like the menu's own text; SetColor tints the whole menu
         fmt.align = "left";
         t.defaultTextFormat = fmt;
         t.text = "";
         t.alpha = 1;
         t.selectable = false;
         t.mouseEnabled = false;
         t.multiline = param5;
         t.wordWrap = param5;
         t.x = param1;
         t.y = param2;
         t.width = param3;
         t.height = param4;
         return t;
      }

      override protected function onStageInit(param1:Event) : *
      {
         super.onStageInit(param1);
         this.SetPlatform(PlatformChangeEvent.PLATFORM_PC_KB_MOUSE, false);
         stage.addEventListener(KeyboardEvent.KEY_DOWN, this.onKey);
         var me:Workshop_CaravanMenu = this;
         stage.addEventListener(MouseEvent.MOUSE_MOVE, function(e:Event):void { me.UsePad(false); });
         this.SetFocus(1);
      }

      // "ready" as soon as F4SE has put its object on the root (it may come a few
      // frames late); never more than once.
      private var waitFrames:int = 0;

      // Read by Papyrus (UI.Get) to tell the window is up, and whether F4SE's object
      // was found (clicks go through it).
      public var alive:Boolean = true;
      public var f4seSeen:Boolean = false;
      public var clickSeq:int = 0;
      public var clickList:int = 0;
      public var clickIndex:int = 0;
      private var shownOnce:Boolean = false;

      // Seen in game 2026-11-13: the window drew but "ready" never reached Papyrus.
      // It is now sent every 10 frames until Papyrus fills the window (Show).
      private function onFirstFrame(param1:Event) : void
      {
         this.waitFrames++;
         this.f4seSeen = this.F4SE() != null;
         if (this.shownOnce || this.waitFrames > 300)
         {
            this.removeEventListener(Event.ENTER_FRAME, this.onFirstFrame);
            return;
         }
         if (this.waitFrames % 10 == 1)
         {
            this.Send(-1, 0);
         }
         if (this.waitFrames == 31 && !this.f4seSeen)
         {
            this.NoF4SE();
         }
      }

      // Seen in game 2026-11-13: hasOwnProperty("f4se") said no although F4SE had set
      // it (a native member), so "ready" never went. Read it directly instead.
      private function F4SE() : Object
      {
         try
         {
            var me:Object = this;
            return me["f4se"];
         }
         catch (e:Error)
         {
         }
         return null;
      }

      // Opened outside the game (a Flash player preview): nothing to talk to.
      private function NoF4SE() : void
      {
      }

      private function Send(param1:int, param2:int) : void
      {
         if (param1 != -1)  // the last click, for Papyrus to read (UI.Get) if F4SE's object is missing
         {
            this.clickList = param1;
            this.clickIndex = param2;
            this.clickSeq++;
         }
         var f4se:Object = this.F4SE();  // F4SE puts "f4se" on the root (this)
         if (f4se != null)
         {
            f4se.SendExternalEvent("DPLC_Menu", param1, param2);
         }
      }

      public function SetColor(param1:Number) : void
      {
         var c:uint = uint(param1);
         this.transform.colorTransform = new ColorTransform(((c >> 16) & 255) / 255, ((c >> 8) & 255) / 255, (c & 255) / 255, 1, 0, 0, 0, 0);
      }

      public function Show(param1:String, param2:String, param3:String, param4:Array, param5:Number, param6:String, param7:Array, param8:Number, param9:String, param10:Array, param11:Number, param12:Array) : void
      {
         this.shownOnce = true;
         GlobalFunc.SetText(this.Header_tf, param1 == null ? "" : param1.toUpperCase(), false);
         this.FillInfo(param2 == null ? "" : param2);
         this.Fill(0, param3, param4, int(param5));
         this.Fill(1, param6, param7, int(param8));
         this.Fill(2, param9, param10, int(param11));
         if (!(this.lists[this.focusList] as BSScrollingList).visible)
         {
            this.SetFocus(1);
         }
         else
         {
            this.SetFocus(this.focusList);  // headings: the one in focus lit
         }
         this.DrawFrames();
         this.SetButtons(param12);
      }

      private function Fill(param1:int, param2:String, param3:Array, param4:int) : void
      {
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         var head:TextField = this.heads[param1] as TextField;
         var shown:Boolean = param2 != null && param2 != "";
         list.visible = shown;
         head.visible = shown;
         if (!shown)
         {
            return;
         }
         GlobalFunc.SetText(head, param2.toUpperCase(), false);
         var rows:Array = [];
         var k:int = 0;
         while (param3 != null && k < param3.length)
         {
            rows.push({"text": (k == param4 ? "> " : "") + Str(param3[k]), "disabled": false});
            k++;
         }
         list.entryList = rows;
         list.InvalidateData();
         this.picks[param1] = param4;
         list.selectedIndex = param4;
      }

      // The game's bracket frames: a rule along the top and bottom of each column with
      // short ticks at the ends (as around its own lists), a thin rule under each
      // heading, and the long rule with ticks under the title.
      private function DrawFrames() : void
      {
         var g:* = this.frames.graphics;
         g.clear();
         g.lineStyle(2, 0xFFFFFF, 1);
         this.Bracket(g, LIST_X[0] - 8, 1216, 104, 0);
         var i:int = 0;
         while (i < 4)
         {
            var x:Number = i < 3 ? LIST_X[i] - 8 : INFO_X - 8;
            var w:Number = (i < 3 ? LIST_W : INFO_W) + 12;
            if (i == 3 || (this.lists.length > i && (this.lists[i] as BSScrollingList).visible))
            {
               g.lineStyle(2, 0xFFFFFF, 1);
               this.Bracket(g, x, x + w, FRAME_TOP, 8);
               this.Bracket(g, x, x + w, FRAME_BOTTOM, -8);
               g.lineStyle(1, 0xFFFFFF, 0.35);
               g.moveTo(x + 8, FRAME_TOP + 36);
               g.lineTo(x + w - 8, FRAME_TOP + 36);
            }
            i++;
         }
      }

      private function Bracket(param1:*, param2:Number, param3:Number, param4:Number, param5:Number) : void
      {
         param1.moveTo(param2, param4 + param5);
         param1.lineTo(param2, param4);
         param1.lineTo(param3, param4);
         param1.lineTo(param3, param4 + param5);
      }

      // The info panel like the Pip-Boy's item card: the first line a heading, "Label:
      // value" lines as rows on a faint bar (label left, value right), other lines as
      // text, an empty line a gap.
      private function FillInfo(param1:String) : void
      {
         while (this.info.numChildren > 0)
         {
            this.info.removeChildAt(0);
         }
         var lines:Array = param1.split("\n");
         var y:Number = 0;
         var k:int = 0;
         while (k < lines.length && y < FRAME_BOTTOM - LIST_Y - 20)
         {
            var line:String = String(lines[k]);
            var colon:int = line.indexOf(": ");
            if (line == "")
            {
               y += 10;
            }
            else if (k == 0)
            {
               var head:TextField = this.MakeText(0, y, INFO_W, 60, true, 21);
               head.autoSize = "left";
               GlobalFunc.SetText(head, line.toUpperCase(), false);
               this.info.addChild(head);
               y += head.textHeight + 10;
            }
            else if (colon > 0 && colon < 24 && line.length - colon < 26)  // longer: plain text
            {
               var bar:Shape = new Shape();
               bar.graphics.beginFill(0xFFFFFF, 0.12);
               bar.graphics.drawRect(0, y, INFO_W, ROW_H - 2);
               bar.graphics.endFill();
               this.info.addChild(bar);
               var label:TextField = this.MakeText(6, y + 1, INFO_W * 0.55, ROW_H, false, 18);
               GlobalFunc.SetText(label, line.substr(0, colon), false);
               this.info.addChild(label);
               var value:TextField = this.MakeText(INFO_W * 0.4, y + 1, INFO_W * 0.6 - 6, ROW_H, false, 18);
               var right:TextFormat = value.defaultTextFormat;
               right.align = "right";
               value.defaultTextFormat = right;
               GlobalFunc.SetText(value, line.substr(colon + 2), false);
               this.info.addChild(value);
               y += ROW_H + 2;
            }
            else
            {
               var para:TextField = this.MakeText(0, y, INFO_W, 200, true, 18);
               para.autoSize = "left";
               GlobalFunc.SetText(para, line, false);
               this.info.addChild(para);
               y += para.textHeight + 6;
            }
            k++;
         }
      }

      private function RestorePick(param1:int) : void
      {
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         if (list.selectedIndex != this.picks[param1])
         {
            list.selectedIndex = this.picks[param1];
         }
      }

      private function OnRowPress(param1:int) : void
      {
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         this.SetFocus(param1);  // keys and the controller carry on from the clicked column
         if (list.selectedIndex >= 0)
         {
            this.Send(param1 + 1, list.selectedIndex);
         }
      }

      // The game's button bar: "Key|Pad|Label" from Papyrus; a click, the key or the
      // controller button sends it.
      private function SetButtons(param1:Array) : void
      {
         var data:Vector.<BSButtonHintData> = new Vector.<BSButtonHintData>();
         this.keys = [];
         this.pads = [];
         var k:int = 0;
         while (param1 != null && k < param1.length)
         {
            var parts:Array = Str(param1[k]).split("|");
            var key:String = parts.length > 1 ? parts[0] : "";
            var pad:String = parts.length > 2 ? parts[1] : "";
            var label:String = parts[parts.length - 1];
            data.push(new BSButtonHintData(label, key, pad != "" ? "PSN_" + pad : "", pad != "" ? "Xenon_" + pad : "", 1, this.ButtonCallback(k)));
            this.keys.push(key.toUpperCase());
            this.pads.push(pad.toUpperCase());
            k++;
         }
         this.ButtonHintBar_mc.SetButtonHintData(data);
      }

      private function ButtonCallback(param1:int) : Function
      {
         var me:Workshop_CaravanMenu = this;
         return function():void { me.Send(0, param1); };
      }

      private function onKey(param1:KeyboardEvent) : void
      {
         var name:String = "";
         var code:uint = param1.keyCode;
         if (code == 38 || code == 40)
         {
            this.lastNative = getTimer();  // the list in focus moves by itself
            return;
         }
         if (code == 37 || code == 39)
         {
            this.lastNative = getTimer();
            this.FocusStep(code == 37 ? -1 : 1);
            return;
         }
         this.UsePad(false);
         if (code == 13)
         {
            name = "ENTER";
         }
         else if (code == 9)
         {
            name = "TAB";
         }
         else if (code == 27)
         {
            this.Send(-2, 0);
            return;
         }
         else if (code >= 65 && code <= 90)
         {
            name = String.fromCharCode(code);
         }
         var i:int = this.keys.indexOf(name);
         if (i >= 0)
         {
            this.Send(0, i);
         }
         else if (name == "TAB")
         {
            this.Send(-2, 0);
         }
      }

      // ---- controller

      // The game's own controller events (as its menus get them), if it hands them on.
      public function ProcessUserEvent(param1:String, param2:Boolean) : Boolean
      {
         if (param2)
         {
            return false;  // act on release, as the game's menus do
         }
         var names:Object = {"Accept": "A", "Cancel": "B", "XButton": "X", "YButton": "Y", "LShoulder": "L1", "RShoulder": "R1",
                             "LTrigger": "L2", "RTrigger": "R2", "L3": "L3", "R3": "R3", "Left": "LEFT", "Right": "RIGHT",
                             "StrafeLeft": "LEFT", "StrafeRight": "RIGHT", "Back": "SELECT", "Forward": "START"};
         if (!names.hasOwnProperty(param1))
         {
            return false;
         }
         this.lastNative = getTimer();
         this.PadAction(String(names[param1]));
         return true;
      }

      // From Papyrus (F4SE key codes); skipped when the game just sent the same press.
      public function Pad(param1:Number) : void
      {
         if (getTimer() - this.lastNative < 200)
         {
            return;
         }
         var names:Array = ["UP", "DOWN", "LEFT", "RIGHT", "START", "SELECT", "L3", "R3", "L1", "R1", "A", "B", "X", "Y", "L2", "R2"];
         var i:int = int(param1) - 266;
         if (i >= 0 && i < names.length)
         {
            this.PadAction(names[i]);
         }
      }

      private function PadAction(param1:String) : void
      {
         this.UsePad(true);
         var list:BSScrollingList = this.lists[this.focusList] as BSScrollingList;
         if (param1 == "UP" || param1 == "DOWN")
         {
            if (param1 == "UP")
            {
               list.moveSelectionUp();
            }
            else
            {
               list.moveSelectionDown();
            }
            return;
         }
         if (param1 == "LEFT" || param1 == "L1" || param1 == "RIGHT" || param1 == "R1")
         {
            this.FocusStep(param1 == "LEFT" || param1 == "L1" ? -1 : 1);
            return;
         }
         if (param1 == "A")
         {
            if (list.selectedIndex >= 0)
            {
               this.Send(this.focusList + 1, list.selectedIndex);
            }
            return;
         }
         var i:int = this.pads.indexOf(param1);
         if (i >= 0)
         {
            this.Send(0, i);
         }
         else if (param1 == "B")
         {
            this.Send(-2, 0);
         }
      }

      // The column in focus: its heading lit, the others dimmed; the one it leaves
      // shows its picked row again.
      private function FocusStep(param1:int) : void
      {
         var next:int = this.focusList;
         var tries:int = 0;
         do
         {
            next = (next + param1 + 3) % 3;
            tries++;
         }
         while (!(this.lists[next] as BSScrollingList).visible && tries < 3);
         this.SetFocus(next);
      }

      private function SetFocus(param1:int) : void
      {
         if (param1 != this.focusList)
         {
            this.RestorePick(this.focusList);
         }
         this.focusList = param1;
         var i:int = 0;
         while (i < 3)
         {
            (this.heads[i] as TextField).alpha = i == param1 ? 1 : GlobalFunc.DIMMED_ALPHA;
            i++;
         }
         if (stage != null)
         {
            stage.focus = this.lists[param1];
         }
      }

      // Controller button hints while the controller is used, keys after the mouse
      // or keyboard.
      private function UsePad(param1:Boolean) : void
      {
         if (param1 != this.onPad)
         {
            this.onPad = param1;
            this.SetPlatform(param1 ? PlatformChangeEvent.PLATFORM_PC_GAMEPAD : PlatformChangeEvent.PLATFORM_PC_KB_MOUSE, false);
         }
      }
   }
}