package
{
   import Shared.AS3.BSButtonHint;
   import Shared.AS3.BSButtonHintBar;
   import Shared.AS3.BSButtonHintData;
   import Shared.AS3.BSScrollingList;
   import Shared.AS3.BSScrollingListEntry;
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
   import flash.display.DisplayObject;
   import flash.display.Loader;
   import flash.events.IOErrorEvent;
   import flash.geom.Point;
   import flash.net.URLRequest;
   import flash.system.ApplicationDomain;
   import flash.system.LoaderContext;
   import flash.display.Bitmap;
   import flash.display.BitmapData;
   import flash.display.Graphics;
   import flash.geom.Matrix;
   import flash.geom.Rectangle;
   import flash.ui.Keyboard;
   import scaleform.gfx.TextFieldEx;

   // The C.H.A.S.E. command window, built on the game's own Workshop supply line
   // menu (Interface/Workshop_CaravanMenu.swf from Fallout4 - Interface.ba2): its
   // lists, brackets, fonts and button bar. `xmake dplc-ui` swaps this class in and
   // writes Interface/DPLCMenu.swf. It only shows what Papyrus sends
   // (DPLC:Controller.WindowRender) and reports clicks:
   //   root1.SetColor(0xRRGGBB)
   //   root1.SetOptions(n): what the player switched last time, before the first page:
   //     1 = easy reading on (see "easy reading" below), 2 = the key of factions shut
   //   root1.Show(title, info, t1, a1, s1, t2, a2, s2, t3, a3, s3, buttons)
   //     t = list title ("" hides the list), a = rows, s = picked row (-1 none),
   //     buttons = "Key|Pad|Label" (Key: Enter, Tab, or a letter; Pad: the game's
   //     controller button name without its prefix: A B X Y L1 R1 L2 R2 L3 R3 Select
   //     Start, or empty)
   //   root1.Pad(code): a controller button from Papyrus (F4SE key codes 266-281),
   //     used when the game does not hand the menu its own controller events
   //   root1.ShowPlan(title, info, walls, streets, items, selected, buttons): a place
   //     being restored, seen from above (see "place plan" below)
   //   root1.SetRestoreMarks(rows): restoration on the war map (see "war map")
   //   f4se.SendExternalEvent("DPLC_Menu", list, index)
   //     list 1..3 = a row, 0 = a button, -1 = the window is ready, -2 = close,
   //     -3 = a tab, -4 = the options changed (index as SetOptions' n), 10..15 = the
   //     war map, 20 = an item on the place plan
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
      private static const FRAME_W:Number = 1144;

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
      private var fitBarPending:Boolean = false;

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
         this.headerPlain = this.Header_tf.defaultTextFormat;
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
         this.tabBar = new Sprite();
         this.addChild(this.tabBar);
         this.easyTab = new Sprite();
         this.easyTab.x = 1216 - EASY_W;
         this.easyTab.y = 76;
         this.easyTab.buttonMode = true;
         this.easyTab.mouseChildren = false;
         this.easyTab.addEventListener(MouseEvent.CLICK, this.onEasyTab);
         this.addChild(this.easyTab);
         this.DrawEasyTab();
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
         // Seen in game 2026-11-14: rows needed two clicks. After the window is filled
         // again the row under a still mouse is not the picked one (the list picks on
         // roll-over), so the first click sent the old row. The row under the mouse is
         // picked as the button goes down, before the list's own click.
         param1.addEventListener(MouseEvent.MOUSE_DOWN, function(e:MouseEvent):void { me.rowDownAt[param2] = getTimer(); me.PickUnderMouse(param2, e.stageX, e.stageY); }, true);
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
         if (this.easy)
         {
            fmt.italic = false;
            fmt.letterSpacing = Math.max(1, param6 * 0.08);
            fmt.leading = Math.round(param6 * 0.3);
         }
         t.defaultTextFormat = fmt;
         t.text = "";
         t.alpha = 1;
         if (this.easy)
         {
            this.Paint(t, this.Cream());
         }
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

      // ---- easy reading
      // For players with dyslexia, after the British Dyslexia Association's style guide:
      // nothing in capitals, more room between letters and lines, bigger text, all of it
      // from the left, a soft cream instead of the HUD colour, a more solid backdrop and a
      // dark plate under each name on the map. Switched with the label at the top right or
      // Y (no page of this window has a button on Y); Papyrus keeps it
      // (list -4) and gives it back with SetOptions when the window opens again.
      // A colour transform multiplies down the display list, so cream text cannot stand in
      // a parent tinted with the HUD colour. While this is on, whatever holds both text and
      // lines stays untinted itself: its text gets the cream, its lines and fills the HUD
      // colour, each on its own.
      private static const EASY_W:Number = 190;
      private var easy:Boolean = false;
      private var easyTab:Sprite;
      private var headerPlain:TextFormat;       // the title's own format, as the game laid it out
      private var headerEasy:Boolean = false;   // the title's format was changed
      private var rowsEasy:Array = [false, false, false];
      private var rowSpacing:Number = 0;        // the list rows' own letter spacing
      private var planEasy:Boolean = false;
      private var titleText:String = "";        // what the page shows now, to write it again
      private var headText:Array = ["", "", ""];
      private var infoText:String = "";
      private var toastText:String = "";
      private var buttonRows:Array = null;

      public function SetOptions(param1:Number) : void
      {
         var n:int = int(param1);
         this.keyOpen = (n & 2) == 0;
         this.SetEasy((n & 1) != 0);
         this.DrawKey();
      }

      private function SendOptions() : void
      {
         this.Send(-4, (this.easy ? 1 : 0) | (this.keyOpen ? 0 : 2));
      }

      private function onEasyTab(param1:MouseEvent) : void
      {
         this.ToggleEasy();
      }

      private function ToggleEasy() : void
      {
         this.SetEasy(!this.easy);
         this.SendOptions();
      }

      // The page on screen is written again here, at once; Papyrus draws it once more after.
      private function SetEasy(param1:Boolean) : void
      {
         if (param1 == this.easy)
         {
            return;
         }
         this.easy = param1;
         if (!this.planInside)
         {
            this.InsideBackdrop(false);
         }
         // the text fields kept from page to page are made anew, the rest with their page
         var i:int = 0;
         while (i < 3)
         {
            this.heads[i] = this.Remade(this.heads[i] as TextField, 18);
            GlobalFunc.SetText(this.heads[i] as TextField, this.Caps(String(this.headText[i])), false);
            i++;
         }
         if (this.toast != null)
         {
            this.toast = this.Remade(this.toast, 20);
            this.AlignToast();
            GlobalFunc.SetText(this.toast, this.Caps(this.toastText), false);
         }
         if (this.mapTip != null)
         {
            this.mapTip = this.Remade(this.mapTip, 16);
         }
         if (this.planTip != null)
         {
            this.planTip = this.Remade(this.planTip, 16);
         }
         this.SetTitle(this.titleText);
         this.DrawEasyTab();
         this.ApplyTint();
         this.SetTabs(this.tabNames.concat(), this.tabCur);
         this.FillInfo(this.infoText);
         if (this.mapMode)
         {
            this.BuildSites(null);
            this.DrawMarks();
            this.Redraw();
         }
         else
         {
            this.siteKey = "";  // the names on the map are made again when it is shown
            this.marksKey = "";
         }
         if (this.buttonRows != null)
         {
            this.SetButtons(this.buttonRows);
         }
         this.SetFocus(this.focusList);
      }

      // Titles, tabs, headings and names are in capitals, but as they come for easy reading.
      private function Caps(param1:String) : String
      {
         return this.easy ? param1 : param1.toUpperCase();
      }

      private function Cream() : ColorTransform  // white text to 0xFFF1D6, black stays black
      {
         return new ColorTransform(1, 241 / 255, 214 / 255, 1, 0, 0, 0, 0);
      }

      // A colour on one object, its transparency kept.
      private function Paint(param1:DisplayObject, param2:ColorTransform) : void
      {
         if (param1 != null)
         {
            param2.alphaMultiplier = param1.alpha;
            param1.transform.colorTransform = param2;
         }
      }

      // Wider letters must not run out of a field of one line.
      private function Shrinks(param1:TextField) : TextField
      {
         if (this.easy)
         {
            TextFieldEx.setTextAutoSize(param1, "shrink");
         }
         return param1;
      }

      private function Remade(param1:TextField, param2:Number) : TextField
      {
         var t:TextField = this.Shrinks(this.MakeText(param1.x, param1.y, param1.width, param1.height, param1.multiline, param2));
         t.visible = param1.visible;
         var at:int = param1.parent.getChildIndex(param1);
         param1.parent.addChildAt(t, at);
         param1.parent.removeChild(param1);
         return t;
      }

      private function SetTitle(param1:String) : void
      {
         this.titleText = param1 == null ? "" : param1;
         GlobalFunc.SetText(this.Header_tf, this.Caps(this.titleText), false);
         if (!this.easy && !this.headerEasy)
         {
            return;
         }
         var fmt:TextFormat = this.Header_tf.defaultTextFormat;
         fmt.align = this.easy ? "left" : (this.headerPlain.align == null ? "center" : this.headerPlain.align);
         fmt.letterSpacing = this.easy ? 1.9 : Number(this.headerPlain.letterSpacing);
         this.Header_tf.defaultTextFormat = fmt;
         this.Header_tf.setTextFormat(fmt);
         this.headerEasy = this.easy;
      }

      private function DrawEasyTab() : void
      {
         while (this.easyTab.numChildren > 0)
         {
            this.easyTab.removeChildAt(0);
         }
         var g:Graphics = this.easyTab.graphics;
         g.clear();
         g.beginFill(0xFFFFFF, 0);  // only to catch the mouse
         g.drawRect(0, 0, EASY_W, 24);
         g.endFill();
         var t:TextField = this.MakeText(4, 1, EASY_W - 4, 23, false, 15);
         TextFieldEx.setTextAutoSize(t, "shrink");
         GlobalFunc.SetText(t, "Y) Easy reading: " + (this.easy ? "on" : "off"), false);
         this.easyTab.addChild(t);
      }

      // The list rows are the game's own clips, used again for every scroll. Their text is
      // written by GlobalFunc.SetText, which keeps the letter spacing it finds, and turned
      // white or (picked) black each time; so the spacing is set once on each row and the
      // cream is laid over the field, not into its text colour.
      private function StyleRows(param1:int) : void
      {
         if (!this.easy && !this.rowsEasy[param1])
         {
            return;
         }
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         var i:int = 0;
         while (i < ROWS)
         {
            var row:BSScrollingListEntry = list.GetClipByIndex(i);
            if (row != null && row.textField != null)
            {
               var fmt:TextFormat = row.textField.defaultTextFormat;
               if (!this.rowsEasy[param1] && i == 0)
               {
                  this.rowSpacing = Number(fmt.letterSpacing);
               }
               fmt.letterSpacing = this.easy ? 1 : this.rowSpacing;  // more made the long names shrink too far
               row.textField.defaultTextFormat = fmt;
               var only:TextFormat = new TextFormat();
               only.letterSpacing = fmt.letterSpacing;
               row.textField.setTextFormat(only);
               this.Paint(row.textField, this.easy ? this.Cream() : new ColorTransform());
               this.Paint(row.border, this.easy ? this.Tint(1) : new ColorTransform());
               this.rowsEasy[param1] = true;
            }
            i++;
         }
         this.Paint(list.border, this.easy ? this.Tint(1) : new ColorTransform());
         this.Paint(list.ScrollUp, this.easy ? this.Tint(1) : new ColorTransform());
         this.Paint(list.ScrollDown, this.easy ? this.Tint(1) : new ColorTransform());
         if (!this.easy)
         {
            this.rowsEasy[param1] = false;
         }
      }

      private function TintPlan() : void
      {
         if (this.planView == null || (!this.easy && !this.planEasy))
         {
            return;
         }
         this.planEasy = this.easy;
         var i:int = 0;
         while (i < this.planView.numChildren)
         {
            var child:DisplayObject = this.planView.getChildAt(i);
            this.Paint(child, !this.easy ? new ColorTransform() : child == this.planTip ? this.Cream() : this.Tint(1));
            i++;
         }
      }

      // The game's button hints write their labels in capitals each time they are drawn (a
      // new page, the mouse over one): written again as they came, right after that.
      private function PlainHints() : void
      {
         if (!this.easy || this.ButtonHintBar_mc == null)
         {
            return;
         }
         var i:int = 0;
         while (i < this.ButtonHintBar_mc.numChildren)
         {
            var holder:MovieClip = this.ButtonHintBar_mc.getChildAt(i) as MovieClip;
            var k:int = 0;
            while (holder != null && k < holder.numChildren)
            {
               var hint:BSButtonHint = holder.getChildAt(k) as BSButtonHint;
               if (hint != null && hint.ButtonVisible && hint.textField_tf.text != hint.ButtonText)
               {
                  GlobalFunc.SetText(hint.textField_tf, hint.ButtonText, false);
               }
               k++;
            }
            i++;
         }
      }

      // A key held down comes again and again: a switch takes only its first press.
      private var lastSwitch:uint = 0;
      private var lastSwitchAt:int = -10000;

      private function HeldDown(param1:uint) : Boolean
      {
         var held:Boolean = param1 == this.lastSwitch && getTimer() - this.lastSwitchAt < 600;
         this.lastSwitch = param1;
         this.lastSwitchAt = getTimer();
         return held;
      }

      override protected function onStageInit(param1:Event) : *
      {
         super.onStageInit(param1);
         this.SetPlatform(PlatformChangeEvent.PLATFORM_PC_KB_MOUSE, false);
         stage.addEventListener(KeyboardEvent.KEY_DOWN, this.onKey);
         stage.addEventListener(Event.RENDER, this.onStageRender, false, -1);
         this.addEventListener(Event.ENTER_FRAME, this.onMenuFrame);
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

      // Clicks wait in a queue for Papyrus (seen in game 2026-11-14: it read only the
      // last one, so two at once lost one): clickHead is the oldest as
      // (list + 10) * 1000 + index + 1, 0 when none; Papyrus takes it with PopClick.
      private var clickQueue:Array = [];
      public var clickHead:int = 0;

      public function PopClick() : void
      {
         if (this.clickQueue.length > 0)
         {
            this.clickQueue.shift();
         }
         this.clickHead = this.clickQueue.length > 0 ? int(this.clickQueue[0]) : 0;
      }

      private function Send(param1:int, param2:int) : void
      {
         if (param1 != -1)  // for Papyrus to read (UI.Get) if F4SE's object is missing
         {
            this.clickList = param1;
            this.clickIndex = param2;
            this.clickSeq++;
            if (this.clickQueue.length < 32)
            {
               this.clickQueue.push((param1 + 10) * 1000 + Math.max(0, Math.min(998, param2)) + 1);
               this.clickHead = int(this.clickQueue[0]);
            }
         }
         var f4se:Object = this.F4SE();  // F4SE puts "f4se" on the root (this)
         if (f4se != null)
         {
            f4se.SendExternalEvent("DPLC_Menu", param1, param2);
         }
      }

      // The HUD colour tints every part of the window but the war map's coloured
      // ground (its own colours: who holds it), so it goes on each child, not the root.
      public function SetColor(param1:Number) : void
      {
         this.hud = uint(param1) & 0xFFFFFF;
         this.ApplyTint();
      }

      private var hud:uint = 0xFFFFFF;

      // param2: how much of the HUD colour (1 all of it; the map picture keeps mostly
      // grey, so every side's colour reads on it, a green one too)
      private function Tint(param1:Number, param2:Number = 1) : ColorTransform
      {
         var k:Number = 1 - param2;
         return new ColorTransform((k + param2 * ((this.hud >> 16) & 255) / 255) * param1, (k + param2 * ((this.hud >> 8) & 255) / 255) * param1,
                                   (k + param2 * (this.hud & 255) / 255) * param1, 1, 0, 0, 0, 0);
      }

      private function ApplyTint() : void
      {
         var ct:ColorTransform = this.Tint(1);
         var i:int = 0;
         while (i < this.numChildren)
         {
            var child:DisplayObject = this.getChildAt(i);
            if (child != this.mapView && child != this.mapKey)  // the key keeps the sides' colours
            {
               if (this.easy && child is TextField)
               {
                  this.Paint(child, this.Cream());
               }
               else if (this.easy && (child == this.info || child == this.tabBar || child == this.easyTab || child == this.planView || this.lists.indexOf(child) >= 0))
               {
                  child.transform.colorTransform = new ColorTransform();  // holds text: its parts have their colours
               }
               else
               {
                  child.transform.colorTransform = ct;
               }
            }
            i++;
         }
         i = 0;
         while (i < this.lists.length)
         {
            this.StyleRows(i);
            i++;
         }
         this.TintPlan();
         if (this.mapView != null)
         {
            this.mapDirty = true;  // the map's colours are made from the HUD colour (Redraw)
            // the lines keep their own colours (roads blue/red, arrows by side; seen in
            // game 2026-11-15 tinted all green); what was white there uses the HUD colour
            this.mapIcons.transform.colorTransform = this.easy ? new ColorTransform() : ct;  // easy: each marker its own (DrawMarks)
            this.mapTip.transform.colorTransform = this.easy ? this.Cream() : ct;
            this.mapCross.transform.colorTransform = ct;
            this.keyDrawn = "";
            this.DrawKey();
         }
      }

      // ---- tabs
      //   root1.SetTabs(names, current): a row of tabs under the title; a click or the
      //   number key sends list -3 with the tab's index, the controller's Start the next
      //   one (when no button uses Start).
      private var tabBar:Sprite;
      private var tabNames:Array = [];
      private var tabCur:int = -1;
      private static const TAB_Y:Number = 107;
      private static const TAB_H:Number = 23;

      public function SetTabs(param1:Array, param2:Number) : void
      {
         this.tabNames = [];
         var k:int = 0;
         while (param1 != null && k < param1.length)
         {
            this.tabNames.push(Str(param1[k]));
            k++;
         }
         this.tabCur = int(param2);
         while (this.tabBar.numChildren > 0)
         {
            this.tabBar.removeChildAt(0);
         }
         if (this.tabNames.length == 0)
         {
            return;
         }
         var w:Number = (1216 - LIST_X[0]) / this.tabNames.length;
         var me:Workshop_CaravanMenu = this;
         var i:int = 0;
         while (i < this.tabNames.length)
         {
            var tab:Sprite = new Sprite();
            tab.x = LIST_X[0] - 8 + i * w;
            tab.y = TAB_Y;
            tab.graphics.beginFill(this.easy ? this.hud : 0xFFFFFF, i == this.tabCur ? 0.22 : 0.0);
            tab.graphics.drawRect(2, 0, w - 4, TAB_H);
            tab.graphics.endFill();
            var label:TextField = this.MakeText(2, 0, w - 4, TAB_H, false, this.easy ? 14 : 15);
            var fmt:TextFormat = label.defaultTextFormat;
            if (this.easy)
            {
               label.x = 6;
               label.width = w - 8;
               fmt.letterSpacing = 0.4;  // eleven tabs in one row: wider letters ran out of theirs
            }
            else
            {
               fmt.align = "center";
            }
            label.defaultTextFormat = fmt;
            TextFieldEx.setTextAutoSize(label, "shrink");
            GlobalFunc.SetText(label, (i + 1) + " " + this.Caps(String(this.tabNames[i])), false);
            label.alpha = i == this.tabCur ? 1 : GlobalFunc.DIMMED_ALPHA;
            tab.addChild(label);
            tab.buttonMode = true;
            tab.addEventListener(MouseEvent.CLICK, this.TabClick(i));
            this.tabBar.addChild(tab);
            i++;
         }
      }

      private function TabClick(param1:int) : Function
      {
         var me:Workshop_CaravanMenu = this;
         return function(e:Event):void { me.Send(-3, param1); };
      }

      // The info panel takes the room of the lists hidden to its left (a page with one
      // list shows its text wide, as a report).
      private var infoX:Number = INFO_X;
      private var infoW:Number = INFO_W;

      private function PlaceInfo(param1:Boolean, param2:Boolean) : void
      {
         this.infoX = INFO_X;
         if (!this.mapMode && !this.planMode && !param2)
         {
            this.infoX = param1 ? LIST_X[1] : LIST_X[2];
         }
         this.infoW = INFO_X + INFO_W - this.infoX;
         this.info.x = this.infoX;
      }

      public function Show(param1:String, param2:String, param3:String, param4:Array, param5:Number, param6:String, param7:Array, param8:Number, param9:String, param10:Array, param11:Number, param12:Array) : void
      {
         this.shownOnce = true;
         this.SetMapMode(false);
         this.SetTitle(param1);
         var second:Boolean = param6 != null && param6 != "";
         var third:Boolean = param9 != null && param9 != "";
         this.PlaceInfo(!second && !third, third);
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
         this.headText[param1] = param2;
         GlobalFunc.SetText(head, this.Caps(param2), false);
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
         this.StyleRows(param1);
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
         if (this.mapMode || this.planMode)  // one frame round the map (or plan), one round the card
         {
            this.Bracket(g, MAP_X - 8, MAP_X + MAP_W + 8, FRAME_TOP, 8);
            this.Bracket(g, MAP_X - 8, MAP_X + MAP_W + 8, FRAME_BOTTOM, -8);
         }
         var i:int = (this.mapMode || this.planMode) ? 3 : 0;
         while (i < 4)
         {
            var x:Number = i < 3 ? LIST_X[i] - 8 : this.infoX - 8;
            var w:Number = (i < 3 ? LIST_W : this.infoW) + 12;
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
      // text, an empty line a gap. Compacts on tall map cards and reserves the bottom
      // WindowNote line so tall Order cards never drop status feedback.
      // Easy reading: infoGrow sizes bigger, and "Label: value" as one line from the left
      // (no gap to cross), or as text when it is too long for its bar.
      private var infoGrow:int = 0;

      private function BuildInfoItem(param1:String, param2:Boolean, param3:Boolean) : Object
      {
         var up:int = this.easy ? this.infoGrow : 0;
         var rowH:Number = (param3 ? 22 : ROW_H) + up;
         var barH:Number = (param3 ? 20 : ROW_H - 2) + up;
         var rowStep:Number = (param3 ? 22 : ROW_H + 2) + (this.easy ? up + 1 : 0);
         var kvSize:Number = (param3 ? 15 : 18) + up;
         var headSize:Number = (param3 ? 19 : 21) + up;
         var headGap:Number = param3 ? 6 : 10;
         var paraSize:Number = (param3 ? 16 : 18) + up;
         var paraGap:Number = (param3 ? 4 : 6) + up;
         var blankGap:Number = param3 ? 6 : 10;
         if (param1 == "")
         {
            return {"objs": [], "h": blankGap, "blank": true};
         }
         if (param2)
         {
            var head:TextField = this.MakeText(0, 0, this.infoW, 60, true, headSize);
            head.autoSize = "left";
            GlobalFunc.SetText(head, this.Caps(param1), false);
            return {"objs": [head], "h": head.textHeight + headGap, "blank": false};
         }
         var colon:int = param1.indexOf(": ");
         if (colon > 0 && colon < 24 && param1.length - colon < 26)  // longer: plain text
         {
            var bar:Shape = new Shape();
            bar.graphics.beginFill(0xFFFFFF, 0.12);
            var kvW:Number = Math.min(this.infoW, 420);
            bar.graphics.drawRect(0, 0, kvW, barH);
            bar.graphics.endFill();
            if (this.easy)
            {
               var line:TextField = this.MakeText(6, param3 ? 0 : 1, kvW - 8, rowH, false, kvSize);
               GlobalFunc.SetText(line, param1, false);
               if (line.textWidth + 6 <= kvW - 8)
               {
                  this.Paint(bar, this.Tint(1));
                  return {"objs": [bar, line], "h": rowStep, "blank": false};
               }
            }
            else
            {
               var label:TextField = this.MakeText(6, param3 ? 0 : 1, 128, rowH, false, kvSize);
               TextFieldEx.setTextAutoSize(label, "shrink");
               GlobalFunc.SetText(label, param1.substr(0, colon), false);
               var value:TextField = this.MakeText(138, param3 ? 0 : 1, kvW - 144, rowH, false, kvSize);
               var right:TextFormat = value.defaultTextFormat;
               right.align = "right";
               value.defaultTextFormat = right;
               TextFieldEx.setTextAutoSize(value, "shrink");
               GlobalFunc.SetText(value, param1.substr(colon + 2), false);
               return {"objs": [bar, label, value], "h": rowStep, "blank": false};
            }
         }
         var para:TextField = this.MakeText(0, 0, this.infoW, 200, true, paraSize);
         para.autoSize = "left";
         GlobalFunc.SetText(para, param1, false);
         return {"objs": [para], "h": para.textHeight + paraGap, "blank": false};
      }

      private function PlaceInfoItem(param1:Object, param2:Number) : void
      {
         var objs:Array = param1.objs as Array;
         var i:int = 0;
         while (i < objs.length)
         {
            var d:DisplayObject = objs[i] as DisplayObject;
            d.y += param2;
            this.info.addChild(d);
            i++;
         }
      }

      // Easy reading's lines, built: at the bigger sizes, or (too long for the panel) at the
      // compact ones, and those a size smaller at a time, so that no line is left out that
      // would fit without it.
      private function EasyItems(param1:Array, param2:Boolean, param3:Number) : Array
      {
         var items:Array = [];
         var small:Boolean = param2;
         var more:Boolean = true;
         this.infoGrow = 2;
         while (more)
         {
            items = [];
            var y:Number = 0;
            var used:Number = 0;  // down to the last line that is not empty
            var k:int = 0;
            while (k < param1.length)
            {
               var item:Object = this.BuildInfoItem(String(param1[k]), k == 0, small);
               items.push(item);
               y += Number(item.h);
               if (!item.blank)
               {
                  used = y;
               }
               k++;
            }
            more = used > param3 && (!small || this.infoGrow > 0);
            if (more && small)
            {
               this.infoGrow--;
            }
            small = small || more;
         }
         return items;
      }

      private function FillInfo(param1:String) : void
      {
         this.infoText = param1;
         while (this.info.numChildren > 0)
         {
            this.info.removeChildAt(0);
         }
         var lines:Array = param1.split("\n");
         var compact:Boolean = (this.mapMode || this.planMode) && lines.length > 10;
         var maxH:Number = FRAME_BOTTOM - LIST_Y - 6;
         var tailIdx:int = -1;
         if (lines.length >= 3 && String(lines[lines.length - 1]) != "" && String(lines[lines.length - 2]) == "")
         {
            tailIdx = lines.length - 1;
         }
         var built:Array = this.easy ? this.EasyItems(lines, compact, maxH - 4) : null;
         var tailItem:Object = tailIdx < 0 ? null : built != null ? built[tailIdx] : this.BuildInfoItem(String(lines[tailIdx]), false, compact);
         var bodyEnd:int = tailIdx >= 0 ? tailIdx : lines.length;
         var bodyLimit:Number = tailItem != null ? maxH - Number(tailItem.h) - 4 : maxH;
         var y:Number = 0;
         var lastBlank:Boolean = false;
         var k:int = 0;
         while (k < bodyEnd)
         {
            var item:Object = built != null ? built[k] : this.BuildInfoItem(String(lines[k]), k == 0, compact);
            if (k > 0 && y + Number(item.h) > bodyLimit)
            {
               break;
            }
            this.PlaceInfoItem(item, y);
            y += Number(item.h);
            lastBlank = Boolean(item.blank);
            k++;
         }
         if (tailItem != null)
         {
            if (k < bodyEnd && y > 0 && !lastBlank)
            {
               y += 4;
            }
            this.PlaceInfoItem(tailItem, y);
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

      private function PickUnderMouse(param1:int, param2:Number, param3:Number) : void
      {
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         var i:int = 0;
         while (i < ROWS)
         {
            var row:BSScrollingListEntry = list.GetClipByIndex(i);
            if (row != null && row.visible && row.hitTestPoint(param2, param3, false))
            {
               var idx:int = int(row.itemIndex);
               if (list.entryList != null && idx < list.entryList.length && list.selectedIndex != idx)
               {
                  list.selectedIndex = idx;
               }
               return;
            }
            i++;
         }
      }

      // Seen in game 2026-11-14: Enter (Send order) also "pressed" the row under the
      // mouse in the list in focus, so the order went with that row's plan, or not at
      // all. A row counts only when clicked (the controller's A and the arrow keys
      // pick rows their own way).
      private var rowDownAt:Array = [-10000, -10000, -10000];

      private function OnRowPress(param1:int) : void
      {
         var downAt:int = int(this.rowDownAt[param1]);
         this.rowDownAt[param1] = -10000;
         if (getTimer() - downAt > 1000)
         {
            this.RestorePick(param1);
            return;
         }
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         this.SetFocus(param1);  // keys and the controller carry on from the clicked column
         if (list.selectedIndex >= 0)
         {
            this.Pick(param1, list.selectedIndex);
         }
      }

      // A row picked: marked at once (Papyrus draws the page again a moment later).
      private function Pick(param1:int, param2:int) : void
      {
         var list:BSScrollingList = this.lists[param1] as BSScrollingList;
         var rows:Array = list.entryList;
         if (rows != null && param2 < rows.length && param2 != this.picks[param1])
         {
            var k:int = 0;
            while (k < rows.length)
            {
               var t:String = String(rows[k].text);
               if (t.indexOf("> ") == 0)
               {
                  t = t.substr(2);
               }
               rows[k].text = (k == param2 ? "> " : "") + t;
               k++;
            }
            list.InvalidateData();
            this.picks[param1] = param2;
            list.selectedIndex = param2;
         }
         this.Send(param1 + 1, param2);
      }

      // A short line over the window (an order sent, ...), for a few seconds.
      private var toast:TextField;
      private var toastUntil:int = 0;

      public function Toast(param1:String) : void
      {
         if (this.toast == null)
         {
            this.toast = this.Shrinks(this.MakeText(LIST_X[0], 18, 1136, 30, false, 20));
            this.AlignToast();
            this.addChild(this.toast);
            if (!this.easy)
            {
               this.toast.transform.colorTransform = this.Tint(1);
            }
            var me:Workshop_CaravanMenu = this;
            this.addEventListener(Event.ENTER_FRAME, function(e:Event):void {
               if (me.toast.visible && getTimer() > me.toastUntil)
               {
                  me.toast.visible = false;
               }
            });
         }
         this.toastText = param1 == null ? "" : param1;
         GlobalFunc.SetText(this.toast, this.Caps(this.toastText), false);
         this.toast.visible = true;
         this.toastUntil = getTimer() + 3500;
      }

      private function AlignToast() : void
      {
         if (!this.easy)  // easy reading: from the left, like everything
         {
            var fmt:TextFormat = this.toast.defaultTextFormat;
            fmt.align = "center";
            this.toast.defaultTextFormat = fmt;
         }
      }

      // The game's button bar: "Key|Pad|Label" from Papyrus; a click, the key or the
      // controller button sends it.
      private function SetButtons(param1:Array) : void
      {
         this.buttonRows = param1;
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
         this.fitBarPending = true;
         this.FitButtonBar();
      }

      private function onStageRender(param1:Event) : void
      {
         if (this.fitBarPending && this.ButtonHintBar_mc != null && !this.ButtonHintBar_mc.bIsDirty)
         {
            this.fitBarPending = false;
            this.FitButtonBar();
         }
         this.PlainHints();
      }

      private function onMenuFrame(param1:Event) : void
      {
         if (this.fitBarPending && this.ButtonHintBar_mc != null && !this.ButtonHintBar_mc.bIsDirty)
         {
            this.fitBarPending = false;
            this.FitButtonBar();
         }
         this.PlainHints();
      }

      private function FitButtonBar() : void
      {
         if (this.ButtonHintBar_mc == null)
         {
            return;
         }
         this.ButtonHintBar_mc.scaleX = 1;
         this.ButtonHintBar_mc.scaleY = 1;
         var w:Number = this.ButtonHintBar_mc.width;
         if (w > FRAME_W && w > 0)
         {
            var s:Number = FRAME_W / w;
            this.ButtonHintBar_mc.scaleX = s;
            this.ButtonHintBar_mc.scaleY = s;
         }
      }

      private function ButtonCallback(param1:int) : Function
      {
         var me:Workshop_CaravanMenu = this;
         return function():void { me.Send(0, param1); };
      }

      // Seen in game 2026-11-14: E (the game's Accept key) also comes as Enter, so
      // "Troops +5" sent the order too. An Enter is held back a moment and dropped
      // when another key comes with it, before or after.
      private static const ENTER_PAIR:int = 150;  // ms
      private var enterAt:int = -1;
      private var otherKeyAt:int = -1000;
      private var enterWatch:Boolean = false;

      private function HoldEnter() : void
      {
         this.enterAt = getTimer();
         if (this.enterWatch)
         {
            return;
         }
         this.enterWatch = true;
         var me:Workshop_CaravanMenu = this;
         this.addEventListener(Event.ENTER_FRAME, function(e:Event):void {
            if (me.enterAt >= 0 && getTimer() - me.enterAt >= ENTER_PAIR)
            {
               me.enterAt = -1;
               me.KeyAction("ENTER");
            }
         });
      }

      private function KeyAction(param1:String) : void
      {
         var i:int = this.keys.indexOf(param1);
         if (i >= 0)
         {
            this.Send(0, i);
         }
         else if (param1 == "TAB")
         {
            this.Send(-2, 0);
         }
      }

      private function onKey(param1:KeyboardEvent) : void
      {
         var name:String = "";
         var code:uint = param1.keyCode;
         if (code == 13)
         {
            if (getTimer() - this.otherKeyAt >= ENTER_PAIR)
            {
               this.UsePad(false);
               this.HoldEnter();
            }
            return;
         }
         this.otherKeyAt = getTimer();
         this.enterAt = -1;  // an Enter just before belongs to this key
         if ((this.mapMode || this.planMode) && code >= 37 && code <= 40)
         {
            this.lastNative = getTimer();
            this.MapPad(code == 37 ? "LEFT" : code == 38 ? "UP" : code == 39 ? "RIGHT" : "DOWN");
            return;
         }
         if (code == Keyboard.UP || code == Keyboard.DOWN)
         {
            this.lastNative = getTimer();
            this.UsePad(false);
            var list:BSScrollingList = this.lists[this.focusList] as BSScrollingList;
            if (list != null && list.visible)
            {
               if (code == Keyboard.UP)
               {
                  list.moveSelectionUp();
               }
               else
               {
                  list.moveSelectionDown();
               }
               if (list.selectedIndex >= 0 && list.selectedIndex != this.picks[this.focusList])
               {
                  this.Pick(this.focusList, list.selectedIndex);
               }
            }
            return;
         }
         if (code == 37 || code == 39)
         {
            this.lastNative = getTimer();
            this.FocusStep(code == 37 ? -1 : 1);
            return;
         }
         this.UsePad(false);
         if (this.mapMode && code == 75)  // K: the key of factions
         {
            if (!this.HeldDown(code))
            {
               this.ToggleKey();
            }
            return;
         }
         if (code == 89)  // Y: easy reading, on every page
         {
            if (!this.HeldDown(code))
            {
               this.ToggleEasy();
            }
            return;
         }
         if (code == 9)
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
         else if ((code >= 49 && code <= 57) || (code >= 97 && code <= 105))  // a number: that tab
         {
            var tabKey:int = code >= 97 ? int(code) - 97 : int(code) - 49;
            if (tabKey < this.tabNames.length)
            {
               this.Send(-3, tabKey);
            }
            return;
         }
         this.KeyAction(name);
      }

      // ---- war map
      //   root1.ShowMap(title, info, sectors, settlements, battles, road, posts,
      //                 buttons, playerX, playerY, selected, provinces)
      //     the arrays are DPLC:Plugin.MapData's lines; selected = "layer:index" or "";
      //     provinces = DPLC:Plugin.MapProvinces (grid, faction names, one row a line)
      //   root1.MapZoom(steps), root1.MapCentre()
      //   clicks: f4se.SendExternalEvent("DPLC_Menu", 10 + layer, index)
      //     layers: 0 sectors, 1 settlements, 2 battles, 3 on the road, 4 posts
      // The picture is the Pip-Boy's own map (Textures/Interface/Pip-Boy/WorldMap_d.dds,
      // 2048 square), put into this SWF as the bitmap class DPLCWarMapImage by
      // tools/map/swf_embed.py: the game's "img://WorldMap" only exists while the
      // Pip-Boy is open. The Commonwealth covers cells -33..28 west to east and 25..-36
      // north to south (WRLD 0x3C MNAM), 62 cells of 4096 units each way, inside the
      // gutters the Pip-Boy uses (WorldMapHolder). Its markers come from the Pip-Boy's
      // map page, loaded as the Pip-Boy loads it.
      // Seen in game 2026-11-14: masks do not clip in this menu, and drawCircle runs a
      // line from the pen to the circle. So everything is drawn in view space, cut to
      // the view here (the picture as a bitmap fill), with no masks and no drawCircle.
      private static const MAP_X:Number = 72;
      private static const MAP_Y:Number = 140;
      private static const MAP_W:Number = 842;
      private static const MAP_H:Number = 470;
      private static const TEX:Number = 2048;
      private static const WORLD_W:Number = 253952;
      private static const NW_X:Number = -135168;
      private static const NW_Y:Number = 106496;
      // Seen in game 2026-11-14: Boston Airport stood in the sea. Fitted to the texture
      // with the 310 map markers (fewest in its water: 18 before, 4 after; the fit
      // moved the map 14 pixels and stretched it a little).
      private static const GUT_L:Number = 0.026855;
      private static const GUT_R:Number = 0.024541;
      private static const GUT_T:Number = 0.020020;
      private static const GUT_B:Number = 0.033267;
      private static const MAP_BRIGHT:Number = 1.6;    // the grey picture
      private static const MAP_HUE:Number = 0.3;       // how much HUD colour it takes
      private static const FILL_ALPHA:Number = 0.5;    // the coloured ground over the picture
      private static const PALE_ALPHA:Number = 0.2;    // ground only under a side's influence
      private static const ROAD_OURS:uint = 0x4A9BFF;  // supply roads: ours, quiet
      private static const ROAD_DANGER:uint = 0xE8443A;  // dangerous, dashed
      private static const SMOOTH:int = 3;           // corner cutting passes on province borders
      private static const MAX_SCALE:Number = 2.5;
      // flat map colours (without the picture), each mixed with some of the HUD colour
      private static const LAND:uint = 0x45453F;
      private static const SEA:uint = 0x101826;
      private static const SHORE:uint = 0x9A9A90;
      // who holds the ground, in colours that read on the dark map
      private static const COLOURS:Object = {"unknown": 0x48505A, "minutemen": 0x2F78FF, "gunners": 0x3E9B3A, "raiders": 0xC0392B,
         "supermutants": 0xD4A72C, "ghouls": 0x9A6FD0, "mirelurks": 0x1FB5AD, "deathclaws": 0xB86A2C,
         "forged": 0xFF6A1A, "cultists": 0x7FF0FF, "synths": 0xF0F0F5, "institute": 0xF0F0F5, "triggermen": 0xB89458,
         // the Commonwealth's own people (2026-11-15): friends and neutrals hold their places too
         "brotherhood": 0x7C8AA0, "railroad": 0xB23A86, "diamondcity": 0x4FD08A, "goodneighbor": 0xC0708F,
         "settlers": 0xBFA77A, "vault81": 0xF2E35C, "cpd": 0x5B8DB8, "nightingales": 0xE6E0D0, "nltc": 0x6FBF8F, "covenant": 0x9AC4D8, "atomcats": 0xA0522D, "craterofatom": 0x8FBF6A, "virgil": 0x7FA3C8,
         "bunkerhill": 0x8FA05A, "ironsides": 0xF0A07A, "robots": 0xA77BDB, "machines": 0x5FA3B8,
         "critters": 0x8A795D, "wild": 0x6E7F62,  // creatures: ghouls, mirelurks, deathclaws (no side, just dangerous ground)
         // what is left of a quest faction destroyed: its colour, dimmed
         "institute_remnant": 0xA8A8AE, "brotherhood_remnant": 0x58606E, "railroad_remnant": 0x7C2A5E};
      private static const SPARE_COLOURS:Array = [0xE05AA8, 0x8FD14F, 0x5A7FBF, 0xD08A5A, 0xA0A0A0];
      // a place nobody holds (cleared, in the game or in the war): side -1
      private static const NOBODY_COLOUR:uint = 0x787878;
      private static const NAMES:Object = {"unknown": "Unknown ground", "minutemen": "Minutemen (us)", "supermutants": "Super mutants",
         "cultists": "Children of Atom", "forged": "The Forged", "mirelurks": "Mirelurks", "deathclaws": "Deathclaws",
         "institute": "Institute", "triggermen": "Triggermen", "brotherhood": "Brotherhood of Steel", "railroad": "Railroad", "diamondcity": "Diamond City",
         "goodneighbor": "Goodneighbor", "settlers": "Settlers", "vault81": "Vault 81", "cpd": "C.P.D.", "nightingales": "Nightingales", "nltc": "New Liberty Trading Co.", "covenant": "Covenant",
         "atomcats": "Atom Cats", "craterofatom": "Children of Atom", "virgil": "Virgil", "bunkerhill": "Bunker Hill", "ironsides": "Ironsides' crew", "robots": "Robots",
         "machines": "Hostile robots", "critters": "Critters", "wild": "Wild (creatures)",
         "institute_remnant": "Institute remnant", "brotherhood_remnant": "Brotherhood remnant", "railroad_remnant": "Railroad remnant"};

      // ---- water: generated by tools/map/worldmap.py, do not edit
      private static const WATER:String = "1755.6 0 1750.8 4.9 1749.2 5.1 1746.1 9.2 1743.9 18.8 1741.8 20.9 1740.1 21.2 1737.9 26.8 1736.1 28.2 1735.9 35.8 1733.2 37.1 1726.8 44.9 1725.2 45.1 1722.8 47.9 1717.2 49.1 1714.6 52 1690.2 52.1 1685 57.4 1685.1 58.8 1687.9 61.2 1687.9 62.8 1685.4 64 1682.2 61.1 1677.1 65.2 1677 68.6 1675 71.4 1675.1 72.8 1678 75.4 1677.1 78.8 1679.8 79.1 1682 81.6 1681.1 82.2 1680.9 84.8 1679 86.4 1679 88.6 1680 89.4 1679 90.4 1680 91.4 1679.9 96.8 1675.2 99.1 1674 102.6 1675.9 105.2 1677.1 110.8 1679.9 113.2 1681.2 115.9 1682.8 116.1 1686 119.4 1685 121.4 1686 126.6 1680 138.4 1681.4 142 1687.9 138.8 1688 129.4 1691.9 123.8 1692.1 121.2 1693.2 120.1 1695.8 119.9 1705.2 112.1 1707.8 111.9 1709.2 110.1 1710.8 109.9 1714.9 105.8 1716 103.6 1716 98.4 1714 96.6 1714 89.4 1714.9 88.8 1715.1 86.2 1717.9 82.8 1719.1 77.2 1721.2 75.1 1731.6 75 1732.2 74.1 1734.8 73.9 1739.9 69.8 1740.1 65.2 1742.6 64 1744.2 65.9 1748.8 66.1 1758.2 74.9 1764.6 75 1769.2 78.9 1770.8 79.1 1772 80.4 1772 86.6 1773.2 87.9 1777.4 86 1780 87.4 1779.9 90.8 1776 93.4 1777.9 96.8 1776.6 98 1773.6 96 1768.2 97.1 1767.9 102.8 1762.8 107.9 1760.1 109.2 1760.1 110.8 1762.8 112.1 1764 114.6 1759.1 117.2 1759 120.6 1757.1 123.2 1754.9 129.8 1753.2 129.1 1752.9 130.8 1750.8 132.9 1745.2 134.1 1742.8 136.9 1739.2 137.1 1734.1 142.2 1734.1 143.8 1736 145.4 1734.8 147.9 1733.2 147.9 1731.8 146.1 1730.1 146.2 1730 152.6 1727.1 154.2 1728 158.6 1726.8 160.9 1725 161.4 1728 163.4 1727.9 170.8 1724.8 172.9 1721.2 173.1 1720 174.4 1722 176.4 1721.8 177.9 1720.1 178.2 1720.1 179.8 1722.8 180.1 1729.2 185.9 1734.4 188 1739.8 188.1 1742.4 191 1745.4 188 1748 189.4 1747.9 190.8 1745 193.4 1743.9 210.8 1741.2 212.1 1738.8 215.9 1734.2 217.1 1732.8 218.9 1728 221.4 1728 234.6 1725.9 238.8 1724.1 240.2 1724 242.6 1727.9 245.2 1728.1 252.8 1729.2 253.9 1731.8 254.1 1734.6 257 1737.4 254 1741.6 254 1744.8 255.9 1746.9 254.8 1746.1 253.2 1747.8 252.9 1749.4 251 1761.8 251.9 1764.9 248.8 1765.1 247.2 1766.9 246.8 1766 245.4 1768 242.6 1768.1 237.2 1773.2 231.1 1774.9 231.8 1774.9 230.2 1773.2 229.9 1773 228.4 1774.9 226.8 1775.1 224.2 1777.4 223 1778.9 223.8 1778.1 219.2 1783.2 214.1 1786.6 214 1787.9 212.8 1788 210.4 1789 209.6 1788 205.4 1789.2 204.1 1794.6 204 1795.9 202.8 1795.9 200.2 1794 198.6 1794 191.4 1795 190.6 1795.1 186.2 1797.9 182.8 1800.1 177.2 1802.8 175.9 1804.1 173.2 1806.8 171.9 1809.2 168.1 1811.6 168 1812.4 167 1829.6 166 1834.8 167.9 1836 166.6 1836.1 160.2 1838.4 158 1840.6 158 1843.2 159.9 1846.6 160 1847.9 161.2 1847.9 163.8 1846.1 165.2 1846 168.6 1845 169.4 1845 174.6 1847.9 177.2 1849.2 179.9 1852.6 180 1853.9 181.2 1854.2 187.9 1861.4 192 1882.8 192.1 1884.9 194.2 1884 197.6 1885.9 199.2 1886 201.6 1883.6 204 1867.4 204 1865.1 206.2 1865.2 209.9 1875.6 211 1877 213.4 1876.9 216.8 1871.2 219.1 1869.1 221.2 1869 224.6 1868 225.4 1868.1 229.8 1871.2 232.9 1872.9 233.2 1873.9 239.8 1871.6 241 1870.6 240 1866.2 240.1 1864.1 242.2 1863.9 246.8 1860 249.4 1860.1 250.8 1862.8 252.1 1865.2 255.9 1867.9 257.2 1867.9 262.8 1863.4 265 1857.8 260.1 1853.2 259.9 1850.4 257 1845.1 262.2 1842.8 267.9 1839.2 268.1 1834.1 273.2 1832 277.4 1832 297.6 1833 298.4 1832 299.6 1834.4 302 1838.8 300.1 1839.9 302.8 1837.1 305.2 1834.9 311.8 1829.1 315.2 1828.9 317.8 1825.1 321.2 1824.9 322.8 1819.8 327.9 1815.4 328 1813.1 330.2 1813.1 331.8 1815.9 333.2 1815.9 334.8 1814.6 336 1807.4 336 1806.1 337.2 1806 345.6 1805 346.4 1806 347.6 1804 350.4 1805 353.6 1800 357.4 1800.1 360.8 1802 362.4 1802.1 366.8 1804.9 370.2 1805.1 373.8 1808 377.4 1808 386.6 1804.1 389.2 1804 393.6 1810.2 398.9 1815.9 401.2 1815.9 406.8 1812.1 409.2 1812 411.6 1810.8 412.9 1809.2 412.9 1808 411.6 1807.9 407.2 1803.1 402.8 1804 401.4 1802.2 400.1 1800.9 402.8 1798 405.4 1798.1 407.8 1800 409.4 1799.9 411.8 1798.6 413 1793.1 413.2 1794 414.6 1792.1 417.2 1792 422.6 1790.8 423.9 1779.2 424.1 1776.1 426.2 1776 430.6 1774.8 431.9 1773.2 431.9 1771.8 429.1 1770.2 429.1 1763.8 436.9 1761.6 438 1752.4 438 1750.8 439.9 1743.2 441.1 1741.8 442.9 1737.2 444.1 1734.8 447.9 1732.1 446.8 1732 442.4 1729.8 440.1 1725.4 440 1722.8 443.9 1719.4 444 1718.1 445.2 1718 452.6 1715.4 454 1712.1 451.8 1709.9 445.2 1707.2 444.1 1701.1 450.2 1700.9 451.8 1698.8 453.9 1697.4 453 1696.8 454.9 1695.1 455.2 1691.9 462.8 1685.2 466.1 1682.1 469.2 1684 473.4 1683.9 478.8 1680.1 481.2 1678.9 484.8 1673.1 490.2 1673.1 491.8 1674.8 492.1 1676 494.6 1672 497.4 1672 513.6 1673 514.4 1672 515.6 1672.9 516.2 1673 520.6 1674 521.4 1674 529.6 1672.1 531.2 1672 534.6 1675.9 537.2 1676.1 541.8 1680 545.4 1680.1 550.8 1682.8 552.1 1685.2 555.9 1686.4 555 1690.6 555 1691.4 554 1696.6 554 1701.4 556 1707.6 556 1710 558.4 1709 559.4 1709.2 561.9 1711.6 562 1713.2 560.1 1715.6 560 1716.2 560.9 1718.8 561.1 1721.9 564.2 1721.9 567.8 1719.1 571.2 1716.1 577.2 1715.9 579.8 1713 582.4 1713.1 584.8 1717.4 588 1730.8 587.9 1732.1 585.2 1738.2 579.1 1744.8 577.9 1747.1 572.2 1749.2 570.1 1757.6 570 1759.6 571 1760.1 568.2 1762.4 566 1765.8 567.9 1767 566.6 1766.1 565.2 1769.2 560.1 1770.8 560.1 1772.1 562.8 1774.6 564 1775.2 562.1 1776.6 563 1781.2 560.1 1784.8 559.9 1786.2 558.1 1788 557.6 1787 554.4 1788 553.6 1788.1 549.2 1789.4 548 1794.6 548 1795.4 547 1806.6 547 1807.4 548 1810.8 548.1 1817.9 555.2 1817.1 559.8 1818.8 560.1 1821.2 563.9 1825.4 566 1829.8 566.1 1831.4 568 1834.8 567.9 1836.1 565.2 1838.6 564 1841.2 565.9 1843.8 566.1 1845.2 567.9 1847.8 568.1 1849.4 570 1854.6 568 1860.4 572 1861.8 571.9 1863.4 570 1864.8 570.1 1866.4 572 1869.2 570.1 1871.6 570 1874.4 573 1882.8 572.1 1884.9 574.2 1886.1 578.8 1890.2 582.9 1893.8 583.1 1897 587.4 1897 597.6 1895.1 599.2 1894.9 602.8 1893.6 604 1887.4 604 1886 605.6 1887.4 607 1893.8 607.1 1895.9 609.2 1898 614.4 1898 617.6 1896.1 619.2 1895.9 622.8 1893.1 624.2 1893 626.6 1894.2 627.9 1899.6 628 1901 629.4 1901 634.6 1899.8 635.9 1895.2 636.1 1891.6 639 1889.8 637.1 1888.1 637.2 1889 638.4 1888 639.4 1888.1 643.8 1889.8 644.9 1892.2 640.1 1894.8 639.9 1897.4 638 1903.8 638.9 1904.1 637.2 1906.4 635 1914.8 636.1 1920 641.4 1920 647.6 1918.1 649.2 1918.1 650.8 1922.8 651.1 1925.2 655.9 1929.6 656 1930.8 655.1 1932 657.4 1931.9 662.8 1930.6 664 1925.4 664 1922.8 660.1 1921.2 660.1 1920.1 661.2 1919.9 663.8 1917.2 665.1 1914.8 667.9 1913.2 668.1 1910.8 671.9 1906.6 674 1900.4 673 1898.8 675.9 1895.2 676.1 1892 680.4 1891.9 686.8 1887.8 691.9 1884.4 692 1878.6 689 1869.2 687.9 1866 683.6 1866 674.4 1868.1 669.2 1870.9 666.8 1871 664.4 1861.2 663.9 1860 662.6 1860 659.4 1863.9 657.8 1863.2 656.1 1868.6 656 1870.6 654 1872.9 655.2 1872 658.6 1873.2 659.9 1880.8 659.9 1882.1 657.2 1885 654.6 1881.9 649.2 1880.8 648.1 1878.4 648 1874.8 651.9 1869.2 651.9 1867.9 649.2 1865.2 647.9 1863.1 644.8 1863.9 637.2 1861.2 636.9 1860.9 635.2 1857.8 632.1 1856.4 632 1855 633.4 1856 634.6 1854.9 636.8 1850.1 639.2 1847.9 647.8 1846.1 649.2 1845.9 650.8 1844.6 652 1841.2 651.9 1839.1 649.8 1840 647.4 1838.1 645.8 1838 643.4 1839.9 640.8 1841.1 635.2 1843.9 631.8 1843.9 626.2 1841.8 624.1 1837.2 623.9 1834.6 620 1831.4 620 1830.6 621 1829.2 620.1 1827.9 622.8 1825.4 624 1824.1 622.8 1824 619.4 1822.8 618.1 1817.4 618 1816.6 617 1812.4 618 1809.4 616 1806.8 619.9 1801.4 620 1800.6 621 1794.4 620 1792.9 622.8 1790.8 623.9 1785.2 624.1 1784 625.4 1784 630.6 1782.8 631.9 1781.2 631.9 1779.8 630.1 1777.2 630.1 1773.8 633.9 1771.4 633 1769.2 634.1 1766.8 639.9 1765.2 639.9 1762.6 637 1760.1 639.2 1760.1 642.8 1764 645.4 1765.1 655.8 1768 657.4 1768 663.6 1765.8 666.9 1763.2 666.9 1760.6 664 1750.4 664 1749.1 665.2 1746.8 673.9 1743.4 672 1741 673.4 1742.8 674.9 1738.6 677 1735.4 677 1734.1 675.8 1734 673.4 1737 670.6 1736.9 664.2 1735.6 663 1734.6 664 1729.2 664.1 1728 665.4 1728 684.6 1729.4 686 1733.8 686.1 1735.9 688.2 1736 691.6 1734.8 693.9 1733.4 693 1732.8 694.9 1728.2 695.9 1724.1 691.8 1723.8 689.1 1721.4 689 1720.4 690 1718 687.6 1719.1 681.2 1724 678.6 1723.9 665.2 1719.6 663 1709.4 664 1705.6 666 1701.2 663.9 1700.1 662.8 1700 659.4 1698 654.4 1700.2 652.1 1701.8 651.9 1703 649.4 1697.4 649 1696 647.6 1696 644.4 1697.2 643.1 1702.8 641.9 1707 638.6 1706.9 635.2 1703 628.6 1703 623.4 1706.1 617.2 1708.9 614.8 1708.9 613.2 1707 611.6 1708 602.4 1711.9 599.8 1711.9 597.2 1710.2 597.1 1708.6 599 1705.2 598.9 1702.8 594.1 1697.2 591.9 1693.8 588.1 1685.2 587.9 1683 583.6 1682.9 579.2 1681.1 577.8 1680.9 576.2 1674.8 570.1 1673.2 569.9 1671.6 568 1668.2 567.9 1665.1 564.8 1663 555.4 1662 554.6 1662 549.4 1664 547.6 1664 541.4 1662.8 540.1 1661.4 541 1660.1 539.8 1659 521.4 1656 518.6 1656 510.4 1655 509.6 1655.9 494.2 1649.6 490 1648.1 491.2 1648 494.6 1646.8 495.9 1639.4 497 1638.6 498 1634.2 497.9 1629.6 494 1621.4 494 1608.1 501.2 1608 520.6 1609 521.4 1608.1 522.8 1610.6 524 1612.4 522 1616.8 522.1 1619.9 524.2 1621.2 526.9 1623.8 527.1 1624.9 529.8 1622.1 533.2 1620.9 539.8 1618.8 541.9 1615.1 543.2 1612.9 550.8 1603.1 560.2 1603.9 562.8 1601.4 564 1600 562.6 1600.8 561.1 1598.6 562 1597.2 561.1 1596.9 562.8 1594.8 564.9 1593.2 565.1 1586.8 572.9 1585.1 573.2 1587 574.6 1584.1 577.2 1583.9 578.8 1581.2 580.1 1576.1 585.2 1574.9 588.8 1573 590.4 1573.2 591.9 1575.9 593.2 1575.9 594.8 1574.6 596 1568.2 596.1 1567.9 598.8 1565.2 600.1 1561.1 604.2 1558 610.4 1557.1 621.8 1559.2 623.9 1562.8 624.1 1565.4 628 1566.8 627.9 1568.4 626 1573.8 627.1 1576.9 630.2 1577 633.6 1575.9 635.8 1572.6 638 1567.4 638 1565.2 636.1 1564 637.4 1564.9 638.8 1562.2 640.1 1558.8 643.9 1557.2 644.1 1554.8 647.9 1553.1 648.2 1554 652.6 1551.1 655.2 1551 656.6 1553.8 658.1 1557.4 663 1558.8 662.9 1561.4 660 1566.8 660.1 1569.4 664 1570.8 663.9 1573.4 660 1586.6 660 1587.9 661.2 1588 667.6 1590 670.4 1588.9 673.8 1583.1 679.2 1580.9 683.8 1578.8 685.9 1575.2 687.1 1570 693.4 1570 700.6 1569.1 701.2 1569 703.6 1571.9 705.2 1573.2 707.9 1574.8 707.9 1576.1 705.2 1579.9 702.8 1585.2 692.1 1589.8 690.9 1593.4 688 1599.8 687.9 1601.2 684.1 1603.9 685.2 1603 686.6 1604.2 687.9 1610.6 688 1612.9 690.2 1612.9 693.8 1609 697.6 1610 698.4 1610.1 703.8 1613.9 708.2 1614.1 710.8 1616 712.4 1616 723.6 1613 729.4 1613 734.6 1615.9 737.2 1617.1 741.8 1619.9 745.2 1621 753.6 1623.9 757.2 1624 762.6 1625.2 763.9 1626.4 763 1633.6 763 1634.4 764 1638.6 764 1640.4 767 1641.8 766.9 1643.6 765 1644.2 765.9 1646.8 766.1 1649.4 769 1654.4 767 1665.6 768 1673.4 764 1678.6 764 1680.9 766.2 1680.9 769.8 1677.8 773.9 1671.2 774.1 1666.8 779.9 1664.2 780.1 1662.6 782 1658.2 780.1 1657 781.4 1656.9 784.8 1654.8 786.9 1650.6 785 1645.4 785 1644.1 786.2 1647.9 789.2 1648 790.6 1644.1 793.2 1642.8 795.9 1640.1 797.2 1637.1 803.2 1637 823.6 1637.9 824.2 1638.1 826.8 1640.9 829.2 1641 832.6 1643.1 836.8 1644.9 838.2 1645 843.6 1647.1 848.8 1648.8 849.1 1649.1 850.8 1650.8 851.1 1651.1 852.8 1660.9 862.2 1661.1 865.8 1663.9 868.2 1665.2 870.9 1668 872.4 1667.9 892.8 1665.1 895.2 1663.9 898.8 1656.1 906.2 1655.9 907.8 1652 910.4 1652.1 912.8 1654 913.4 1653 914.4 1654 915.6 1653 916.4 1653 921.6 1652 923.6 1653.9 925.2 1653.1 926.8 1654.8 927.1 1655.9 929.2 1656.1 933.8 1658.4 936 1663.8 934.9 1664.1 933.2 1665.9 932.8 1667.1 929.2 1670.4 926 1675.6 926 1677.4 928 1684.8 927.1 1689.2 930.9 1690.8 931.1 1695.9 937.2 1697 939.4 1697.1 944.8 1701.2 951.9 1711.6 952 1712.9 953.2 1713 960.6 1711.8 961.9 1709.2 961.9 1706.6 959 1704.2 959.1 1703 960.4 1704 961.4 1704.1 970.8 1707.9 973.2 1708 976.6 1709 977.4 1709 981.6 1708 982.4 1708 998.6 1706.8 1000.9 1704.1 1001.2 1702.8 1003.9 1699.4 1004 1698.6 1005 1687.4 1005 1683.2 1002.9 1682.9 1001.2 1681.2 1000.9 1680.1 998.8 1678.9 990.2 1675.1 985.8 1672.9 979.2 1670.8 977.1 1668.4 977 1667.6 976 1665.2 976.9 1664 975.6 1663.8 972.1 1657.4 972 1656.1 970.8 1656.1 969.2 1659 966.4 1655.1 962.8 1654 957.4 1657.2 954.1 1658.9 953.8 1657.8 952.1 1653.2 951.9 1646.8 945.1 1644.1 943.8 1643.8 941.1 1638.4 942 1637.4 941 1634.6 944 1632.1 942.8 1632.1 941.2 1635 938.6 1635.1 926.2 1640.2 922.1 1644.9 921.8 1643 918.4 1644 917.6 1644.1 913.2 1647 910.6 1646 909.6 1646 907.4 1647 906.6 1646 898.4 1647 896.4 1644 894.6 1642.9 878.2 1641.6 877 1624.4 877 1623.6 876 1613.2 876.9 1607.1 870.8 1606.8 869.1 1605.4 870 1603.8 868.1 1601.2 867.9 1599.9 865.2 1597.2 863.9 1594.8 860.1 1593.2 859.9 1589.8 856.1 1587.1 854.8 1586.9 853.2 1584.1 850.8 1582.9 847.2 1574.1 838.8 1576 834.6 1576 826.4 1572.1 823.8 1569.9 817.2 1568 814.6 1568.1 812.2 1569.9 810.8 1572.1 805.2 1574.9 803.8 1574.9 802.2 1569.2 799.9 1564.6 796 1561.2 797.1 1561.9 798.8 1560.2 799.1 1555.8 803.9 1554.2 804.1 1549.8 808.9 1545.4 809 1544.6 810 1538.4 809 1537.4 810 1532.2 807.9 1528.8 805.1 1521.2 803.9 1509.8 793.1 1505.2 792.9 1503.9 790.2 1501.2 788.1 1500.1 789.2 1500 791.6 1504 798.6 1502.6 800 1497 800.4 1497.2 801.9 1498.8 802.1 1500.9 804.2 1501 808.6 1498.8 811.9 1494 812.4 1494 821.6 1492 823.4 1492 827.6 1494 829.4 1493.9 834.8 1492.6 836 1488.2 835.9 1486.1 833.8 1485.9 831.2 1484.2 831.1 1482 833.4 1482.1 838.8 1484.4 840 1488.6 840 1489.4 839 1493.6 840 1495.2 838.1 1498.8 837.9 1501.2 835.1 1504.6 835 1505.8 835.9 1509.2 832.1 1520.6 832 1524.2 829.1 1526.8 828.9 1529.2 826.1 1532.8 826.1 1535.9 829.2 1536.1 831.8 1537.4 833 1539.8 832.1 1541 834.6 1539.6 836 1537.4 835 1536.1 836.2 1535.9 839.8 1533.8 841.9 1529.4 842 1528.1 843.2 1529.1 848.8 1533 854.4 1533 859.6 1530.9 864.8 1527.8 867.9 1523.1 868.2 1524.2 870.9 1525.6 870 1527.9 871.2 1528 875.6 1525.1 878.2 1523.9 882.8 1520.1 885.2 1520.1 887.8 1523.4 891 1530.6 891 1531.9 889.8 1531 878.4 1532 877.6 1532.1 872.2 1535 870.6 1534 866.4 1535.9 863.8 1536.1 861.2 1537.4 860 1545.8 859.1 1549 863.4 1549 867.6 1547.1 869.2 1547 870.6 1548.8 871.1 1549.9 873.2 1549.1 876.8 1555.2 883.9 1558.8 884.1 1561.2 887.9 1564.8 887.9 1566.4 886 1570.6 886 1571.4 887 1578.8 888.1 1581.4 890 1590.8 891.1 1592.9 893.2 1593.2 894.9 1594.6 894 1596.8 895.1 1597.1 896.8 1598.8 897.1 1600.2 899.9 1602.6 900 1603.9 901.2 1604 906.6 1605.4 908 1607 907.6 1607.1 902.2 1609.2 900.1 1610.8 900.1 1613.9 905.2 1614 907.6 1610.8 909.9 1609.4 909 1608.1 910.2 1608 914.6 1613.9 919.2 1614 922.6 1613 923.4 1613.9 924.8 1609.4 926 1605.2 923.9 1603.9 921.2 1601.2 919.9 1598.8 916.1 1592.1 912.8 1592.9 906.2 1589.6 904 1586.2 904.1 1584.1 906.2 1584 910.6 1586.8 912.1 1588 914.6 1585.1 916.2 1586 920.6 1585 922.6 1589.8 923.1 1591.9 925.2 1593.1 930.8 1595.9 933.2 1596 934.6 1593.4 936 1591.8 933.1 1590.2 933.1 1588 936.4 1588.9 937.8 1584.1 941.2 1583.9 943.8 1581.1 946.2 1579.8 948.9 1573.1 952.2 1573 955.6 1571.6 957 1566.2 956.9 1565.1 955.2 1568 953.6 1566.6 952 1564.6 953 1563.6 952 1560.2 952.1 1559.9 954.8 1558.6 956 1557.2 955.9 1555.6 954 1550.2 953.9 1548 951.6 1548 947.4 1547 946.6 1547.6 945 1543.4 946 1534.6 942 1524.4 942 1523.8 941.1 1521.4 941 1522 949.6 1516.1 954.2 1516 956.6 1517 957.6 1515.9 959.8 1508.4 960 1507 958.6 1507.8 957.1 1503.2 957.9 1496.1 951.8 1496.1 949.2 1498.9 946.8 1499 945.4 1495.1 942.8 1494.8 941.1 1492.4 942 1489.6 940 1478.4 941 1476.8 939.1 1475.1 938.8 1474.8 937.1 1473.2 937.9 1472.9 936.2 1471 934.6 1471.1 932.2 1473 930.6 1471 926.6 1472 925.6 1471.9 923.2 1470.2 922.1 1468.1 924.2 1468 926.6 1466.8 927.9 1464.1 926.8 1464 921.4 1461.9 917.2 1460.1 915.8 1459.9 910.2 1457.2 908.9 1451.1 902.8 1450.9 901.2 1440.8 889.1 1436.1 886.8 1434.9 882.2 1431.1 878.8 1430.9 877.2 1429.1 875.8 1428.9 873.2 1425.1 868.8 1425.1 867.2 1426.8 866.9 1427.9 864.8 1428 859.4 1429.1 857.2 1430.6 858 1436.9 854.8 1435.1 851.8 1434.9 849.2 1433.2 848.1 1430.8 851.9 1428.2 851.9 1418.8 842.1 1417.2 841.9 1415.8 840.1 1413.2 839.9 1411.9 837.2 1408.1 834.8 1408 830.4 1407 829.6 1408 828.4 1406.9 826.2 1396.1 815.8 1394.8 813.1 1392.1 811.8 1392 809.4 1391 808.6 1392.1 799.2 1394.8 798.9 1395.1 796.2 1399.9 793.8 1400 787.4 1401 786.6 1400.1 785.2 1401.4 784 1406.8 784.1 1408 785.4 1407 789.6 1408.4 791 1409.8 790.9 1412 787.6 1411 785.6 1412 779.4 1408.1 775.8 1407 769.4 1406 768.6 1407.1 765.2 1410 761.4 1405.8 757.1 1404.2 757.9 1403.1 755.8 1403 748.4 1399.1 742.8 1399 735.4 1398 734.6 1400 730.4 1397.1 728.8 1396 725.4 1399.2 719.1 1405.6 720 1406.9 718.8 1408.1 709.2 1414 702.6 1414 697.4 1412.9 695.2 1409.8 692.1 1408.2 691.9 1403.8 687.1 1402.2 686.9 1402.9 685.2 1400.6 684 1399.2 684.1 1397.6 686 1381.4 686 1378.6 684 1370.4 684 1367.8 685.9 1365.2 686.1 1362.8 688.9 1359.4 689 1353.2 692.1 1352.9 694.8 1351.6 696 1349.2 695.9 1346.8 693.1 1345.2 692.9 1341.8 688.1 1338.4 687 1337.1 688.2 1336.9 689.8 1334.1 693.2 1333.9 695.8 1332.1 697.2 1331.9 699.8 1330.1 701.2 1328 705.4 1328.1 708.8 1330.9 710.2 1331 712.6 1329.1 713.2 1330 717.6 1328.1 720.2 1326.9 724.8 1325 726.4 1327.9 729.2 1327.9 730.8 1326.6 732 1320.4 732 1318.4 730 1316 732.4 1317 733.4 1316 734.4 1317 735.4 1316 736.4 1317 737.4 1316.2 738.9 1322.8 737.9 1324.2 736.1 1326.6 736 1327.4 735 1330.6 735 1331.4 736 1334.8 736.1 1339.9 741.2 1341 749.6 1337.1 753.2 1336.9 754.8 1330.8 760.9 1325.1 763.2 1318.8 775.9 1316.6 777 1300.4 778 1297.2 775.1 1293 779.4 1296 785.4 1294.8 787.9 1292.4 788 1291.6 789 1288.4 789 1287.6 788 1277.2 787.9 1275 785.6 1276 784.6 1275.9 781.2 1273.4 780 1272 781.4 1271.9 784.8 1268.1 787.2 1268 790.6 1266.8 791.9 1258.2 793.1 1253.8 796.9 1249.4 797 1248.1 798.8 1251.9 800.2 1255.1 810.8 1258.8 812.1 1261.2 814.9 1262.8 814.9 1265.2 812.1 1266.6 812 1269.2 814.9 1271.6 815 1272.6 814 1275.4 816 1278.8 814.9 1279.4 813 1280.4 814 1282.8 813.9 1287.9 808.8 1288 805.4 1289.2 804.1 1293.4 806 1296.8 804.9 1298.9 802.8 1299 799.4 1300.4 797 1303.4 800 1308.6 800 1310.2 798.1 1311.8 798.1 1312 802.6 1313.4 804 1320.6 804 1321.4 803 1322.6 804 1325.4 802 1330.4 804 1338.6 804 1341.4 800 1343.8 800.1 1345.4 802 1347.8 801.9 1349.4 800 1351.8 800.1 1353 801.4 1353 811.6 1352 813.6 1355.9 817.2 1356 819.6 1357 820.4 1356.9 822.8 1355.1 825.8 1358.4 828 1366.8 828.1 1368 829.4 1368 834.6 1369 835.4 1368.9 839.8 1366.8 841.9 1360.2 843.1 1360 845.6 1361.8 846.1 1365.2 849.9 1367.6 849 1369.9 851.2 1369 852.4 1369 858.6 1371.9 861.2 1372 862.6 1370.6 864 1365.4 864 1364.1 865.2 1365.9 867.2 1365.9 869.8 1363.8 871.9 1361.2 872.1 1361.1 873.8 1379.9 893.2 1379.9 895.8 1378.6 897 1377.2 896.1 1376 898.6 1377.4 900 1382.6 899 1383.9 900.2 1384 911.6 1385.2 912.9 1386.4 912 1407.6 912 1408.4 911 1413.6 912 1416.2 908.1 1418.8 908.1 1420.1 910.8 1424 913.4 1423.9 915.8 1421 918.4 1421.2 919.9 1422.6 919 1423.9 920.2 1424 926.6 1421.8 928.9 1419.2 929.1 1414.6 932 1404.4 933 1403.8 933.9 1401.2 934.1 1399.8 935.9 1392.4 936 1389.6 938 1387.2 937.1 1384.1 939.2 1384 942.6 1382.6 944 1381.2 943.9 1377.8 940.1 1376.1 941.2 1374 945.4 1375 946.6 1374 947.4 1373.9 952.8 1370.8 956.9 1366.1 956.2 1366.1 961.8 1372.8 965.1 1375.2 967.9 1378.8 968.1 1381.2 971.9 1386.8 972.1 1388 974.6 1385.1 977.2 1386 978.6 1383.6 982 1382.6 981 1381.6 982 1379.2 981.9 1373.6 978 1369.1 980.2 1369.2 981.9 1370.8 982.1 1373.2 984.9 1375.8 985.1 1378.9 988.2 1378.9 992.8 1375.8 995.9 1372.2 995.9 1370.8 994.1 1362.4 990 1359.9 994.8 1356.1 998.2 1356 1000.6 1357 1001.4 1356.1 1010.8 1357.8 1011.9 1360.6 1009 1362.4 1011 1366.6 1010 1368.8 1011.1 1370 1012.4 1368.9 1018.8 1367.6 1020 1357.4 1020 1353.4 1018 1349.4 1020 1347.8 1018.1 1346.4 1018 1344.1 1020.2 1344 1022.6 1345.2 1023.9 1351.6 1024 1352.9 1025.2 1351.8 1027.9 1349.2 1028.1 1348 1029.6 1349.4 1031 1354.6 1031 1355.9 1032.2 1357 1034.4 1356 1035.4 1355.9 1042.8 1354.6 1044 1349.2 1043.9 1348.1 1042.8 1347.9 1040.2 1345.6 1038 1341.2 1039.9 1340.1 1038.8 1339.9 1036.2 1334.6 1032 1333.2 1032.1 1331.9 1034.8 1329.2 1036.1 1327.9 1038.8 1323.1 1042.2 1321.8 1044.9 1318.4 1045 1314.8 1042.1 1312.1 1042.2 1312 1045.6 1314 1048.4 1313.9 1051.8 1311.9 1055.8 1310.1 1057.2 1306.9 1064.8 1305.1 1066.2 1303.9 1070.8 1301.1 1073.2 1299.9 1078.8 1292.1 1088.2 1293 1089.6 1292 1090.4 1291.9 1094.8 1289.2 1095.9 1287.9 1093.2 1285.2 1091.9 1282.8 1088.1 1279.1 1088.2 1281.9 1091.2 1282 1093.6 1279.9 1098.8 1271 1109.4 1271 1117.6 1269 1119.4 1270 1120.4 1270 1126.6 1268 1128.4 1269 1134.6 1270.4 1136 1281.6 1136 1282.6 1135 1285.8 1136.9 1288 1133.6 1288.1 1129.2 1289.4 1128 1294.8 1127.9 1296.1 1125.2 1299.9 1122.8 1300.1 1121.2 1306.9 1113.8 1308.1 1109.2 1310.9 1106.8 1312.1 1096.2 1318.9 1092.8 1318.9 1091.2 1315 1087.6 1315 1085.4 1316.2 1084.1 1321.4 1082 1327.8 1082.9 1329.2 1080.1 1334.8 1079.9 1338.8 1077.9 1340.2 1076.1 1346.8 1073.9 1348.4 1072 1350.8 1072.1 1353.4 1075 1357.2 1072.1 1358.8 1072.1 1360 1074.6 1358.1 1076.2 1358 1077.6 1361.9 1081.2 1362.2 1086.9 1365.8 1088.9 1367.9 1087.8 1368.1 1086.2 1372.2 1082.1 1375.6 1082 1379.9 1085.2 1381.1 1088.8 1384.2 1091.9 1385.8 1092.1 1387.9 1094.2 1388.9 1098.8 1384.8 1103.9 1383.2 1104.1 1381.1 1106.2 1381.2 1107.9 1386.8 1107.9 1387.9 1106.8 1388.1 1104.2 1391.4 1102 1395.8 1104.1 1400.2 1108.9 1406.8 1112.1 1409.2 1115.9 1411.9 1116.2 1413 1118.4 1412 1119.4 1412 1122.6 1413.2 1123.9 1417.4 1122 1418.8 1122.9 1421.2 1120.1 1422.8 1120.1 1424 1122.6 1422.1 1124.2 1422.1 1125.8 1426.8 1128.1 1428.1 1130.8 1431.9 1133.2 1433 1136.6 1430.6 1140 1417 1141.4 1417.4 1143 1428.6 1143 1430.9 1144.2 1428 1147.4 1428 1151.6 1429.9 1153.2 1429.8 1154.9 1427.6 1156 1385.4 1156 1382.8 1152.1 1381.2 1152.1 1378.8 1155.9 1375.2 1157.1 1372.1 1160.2 1372 1163.6 1370.8 1164.9 1366.2 1165.1 1364.8 1166.9 1361.2 1168.1 1358.8 1171.9 1354.2 1173.1 1352 1175.4 1353 1176.4 1352.9 1178.8 1351.6 1180 1346.2 1180.1 1344.1 1182.2 1344.1 1184.8 1345.2 1185.9 1347.6 1186 1348.2 1185.1 1353.8 1183.9 1358.2 1179.1 1361.6 1179 1362.8 1179.9 1365.4 1175 1410.6 1175 1413.4 1172 1414.8 1172.1 1416.4 1174 1421.6 1174 1423.6 1175 1424 1169.4 1425.4 1168 1426.8 1168.1 1428.4 1171 1432.6 1171 1433.4 1170 1439.6 1171 1441.2 1168.1 1446.6 1168 1448 1170.6 1445.1 1173.2 1445.1 1174.8 1454.2 1182.9 1461.6 1183 1468.2 1179.1 1472.8 1179.1 1475.9 1181.2 1476.1 1184.8 1483.2 1191.9 1487.6 1192 1489.2 1193.9 1492.8 1194.1 1500.9 1199.2 1502 1204.6 1500.1 1207.2 1498.9 1212.8 1495 1217.4 1496.2 1218.9 1497.9 1219.2 1497.9 1220.8 1496 1222.6 1499.9 1225.2 1500 1227.6 1495.8 1231.9 1491.6 1234 1490.6 1232 1489.6 1233 1488.6 1232 1483.2 1232.1 1480.8 1234.9 1477.2 1236.1 1474.8 1239.9 1472.1 1241.2 1470.9 1244.8 1467.1 1248.2 1463.9 1254.8 1460 1258.4 1460 1266.6 1457 1269.6 1460.9 1272.2 1460.9 1274.8 1459.1 1276.2 1458.9 1278.8 1457.1 1279.2 1455.9 1282.8 1453.2 1284.1 1450.6 1288 1448 1286.6 1448.1 1285.2 1451 1282.4 1449.1 1280.8 1446.8 1276.1 1437.4 1276 1428.6 1272 1424.2 1271.9 1422.8 1270.1 1416.2 1267.9 1414.1 1265.8 1416 1262.6 1414.8 1260.1 1412.1 1261.2 1411.8 1263.9 1409.2 1263.9 1404.8 1260.1 1401.2 1259.9 1398.8 1256.1 1395.2 1254.9 1391.6 1252 1381.2 1251.1 1380.9 1254.8 1378.8 1256.9 1373.4 1256 1372.1 1257.2 1372.9 1262.8 1367.8 1267.9 1357.4 1269 1354.6 1272 1352.2 1271.9 1350.9 1269.2 1348.2 1267.9 1345.8 1265.1 1339.4 1266 1335.6 1264 1332.2 1263.9 1327.1 1259.8 1327.1 1256.2 1328.9 1254.8 1329.1 1252.2 1330.8 1251.9 1332 1249.6 1329.6 1245 1323.4 1246 1321.4 1244 1320.1 1245.2 1320.1 1246.8 1324 1249.4 1324 1254.6 1322.8 1255.9 1312.4 1257 1303.6 1262 1301.2 1261.9 1299.2 1260.1 1298 1261.4 1299 1262.6 1298 1263.4 1297.9 1268.8 1294.8 1272.9 1293.1 1273.2 1294 1274.6 1292.1 1275.2 1292 1277.6 1294.4 1280 1307.6 1280 1310.9 1278.2 1312 1280.4 1312 1303.6 1304.6 1309 1286.2 1308.1 1284 1310.4 1284 1324.6 1285 1325.4 1285 1337.6 1286.4 1339 1289.4 1336 1297.8 1335.9 1300.9 1332.8 1302.1 1328.2 1303.9 1326.8 1304.1 1325.2 1307.2 1323.1 1310.8 1322.1 1312.9 1323.2 1314 1325.4 1313 1326.4 1312.9 1329.8 1311.1 1331.2 1308 1339.4 1308 1354.6 1305 1358.4 1305.1 1359.8 1306.8 1360.1 1308 1362.6 1304.1 1365.2 1304 1367.6 1302.1 1369.2 1301 1376.6 1300 1377.4 1300 1381.6 1302 1384.4 1301 1387.6 1303.9 1389.2 1304 1394.6 1300 1401.4 1300 1405.6 1301 1406.6 1299.9 1408.8 1295.2 1408.1 1293.1 1409.2 1292.8 1410.9 1291.1 1411.2 1288.8 1415.9 1285.1 1416.2 1285 1418.6 1286.2 1419.9 1290.6 1420 1292 1421.4 1292 1430.6 1289.1 1433.2 1289.9 1434.8 1288.6 1436 1283.2 1436.1 1280.6 1438 1276.2 1438.1 1276 1442.6 1277 1443.6 1276.1 1444.2 1275.9 1446.8 1267.2 1451.1 1265.9 1456.8 1264 1458.6 1267.9 1461.2 1268 1465.6 1270.4 1470 1275.9 1466.8 1276 1461.4 1277.4 1460 1278.8 1460.1 1281.4 1463 1282.4 1462 1285.6 1462 1288.2 1463.9 1291.8 1464.1 1294.4 1468 1297.4 1464 1303.8 1464.1 1307.4 1468 1309.6 1468 1310.9 1466.8 1312 1462.4 1309.9 1457.2 1307 1454.6 1307 1446.4 1303.1 1442.8 1303 1439.4 1300.1 1433.2 1301.4 1432 1307.8 1431.9 1308.1 1429.2 1309.9 1426.8 1312.1 1420.2 1315.9 1418.8 1315.9 1417.2 1312 1414.6 1312 1405.4 1315.9 1401.8 1316.1 1397.2 1318.8 1395.9 1321.2 1392.1 1324.8 1391.9 1329.4 1388 1334.6 1388 1335.9 1389.2 1336.2 1394.9 1337.8 1394.9 1339.9 1392.8 1338 1374.4 1342.9 1370.8 1343 1368.4 1339.4 1368 1338.1 1366.8 1338.1 1363.2 1339.9 1361.8 1340 1359.4 1341.2 1358.1 1346.6 1358 1349.9 1355.8 1349.9 1354.2 1348 1352.6 1349.2 1351.1 1353.8 1350.9 1357.4 1348 1359.6 1348 1360.4 1349 1370.6 1348 1374 1351.4 1374 1356.6 1373 1358.6 1375 1360.6 1373.1 1361.2 1372.8 1362.9 1367.6 1365 1361.4 1365 1359.4 1364 1356.1 1365.2 1356.1 1366.8 1357.8 1367.1 1361.4 1372 1370.8 1371.9 1372.1 1369.2 1375.4 1367 1382.8 1367.1 1384.9 1369.2 1384.1 1370.8 1386.6 1372 1387.2 1369.1 1392.8 1366.9 1393.1 1365.2 1394.8 1364.9 1396.2 1363.1 1400.6 1363 1405.2 1360.1 1407.8 1359.9 1413.4 1355 1418.8 1356.1 1417 1358.4 1418 1362.6 1416.1 1364.2 1416.1 1367.8 1419.9 1372.2 1420.1 1374.8 1424.9 1378.2 1426 1380.4 1426.1 1385.8 1428.9 1388.2 1429.1 1389.8 1431.9 1392.2 1434 1396.4 1433 1408.6 1436 1414.6 1434.8 1415.9 1429.2 1417.1 1426.8 1419.9 1421.4 1420 1417.4 1418 1414.6 1420 1408.4 1420 1407.6 1421 1402.4 1421 1401.6 1422 1396.4 1422 1394.8 1420.1 1393.4 1420 1392.1 1421.2 1393 1423.6 1391.6 1425 1385.4 1425 1384.6 1426 1370.4 1426 1369.8 1425.1 1367.4 1425 1366.1 1426.2 1367.2 1428.9 1375.8 1431.1 1377.9 1433.2 1378 1436.6 1373.1 1443.2 1370.9 1448.8 1369.1 1450.2 1369.9 1453.8 1367.8 1455.9 1366.2 1456.1 1362.8 1459.9 1361.2 1460.1 1360.1 1462.8 1362.8 1464.1 1364.1 1466.8 1366.8 1468.1 1369.2 1470.9 1374.6 1471 1375.4 1472 1377.4 1471 1382.6 1471 1386.4 1476 1390.8 1475.9 1393.2 1472.1 1398.8 1470.9 1401.2 1468.1 1402.6 1468 1404 1469.4 1403.9 1470.8 1402 1472.4 1403.1 1476.8 1405.6 1477 1406.6 1476 1408 1477.4 1406.8 1479.9 1405.2 1479.1 1403.1 1480.2 1401.8 1482.9 1397.2 1484.1 1394.6 1488 1392.1 1486.8 1392 1482.4 1389.8 1480.1 1387.2 1480.1 1384.1 1482.2 1384 1485.6 1385.9 1487.2 1386 1490.6 1384 1495.6 1390.2 1502.9 1393.8 1503.9 1397.2 1499.1 1401.8 1498.9 1403 1497.6 1403.1 1494.2 1413.4 1484 1417.4 1486 1435.6 1486 1436.6 1485 1438.2 1486.9 1439.6 1487 1441.2 1484.1 1446.4 1482 1447.4 1483 1450.6 1482 1452.4 1484 1454.4 1482 1458.8 1482.9 1461.2 1480.1 1463.9 1478.8 1465.2 1476.1 1469.6 1476 1472.4 1474 1474.8 1474.1 1477.4 1476 1482.6 1476 1484.8 1477.1 1484.1 1478.8 1485.4 1480 1486.8 1479.1 1488.9 1481.2 1488.1 1482.8 1490.6 1484 1493.2 1480.1 1495.9 1478.8 1497.2 1476.1 1505.6 1476 1509.2 1472.1 1512.8 1470.9 1515.9 1467.8 1515 1465.4 1516 1464.6 1516 1461.4 1518.9 1458.2 1516.1 1455.8 1514.8 1453.1 1509.2 1452.9 1508.1 1451.8 1507.9 1449.2 1505.2 1447.9 1504 1445.4 1505.4 1444 1510.6 1444 1513.4 1446 1514.8 1445.1 1516.4 1450 1518.8 1449.9 1520.2 1448.1 1522.8 1447.9 1524 1446.6 1523.8 1445.1 1516.4 1445 1514.1 1442.8 1514.1 1438.2 1520 1433.4 1518.6 1432 1515.2 1432.9 1511 1429.6 1512.1 1423.2 1518.9 1418.8 1519 1414.4 1520 1413.6 1513.2 1411.9 1511 1408.6 1511.1 1403.2 1516.2 1400.1 1522.6 1400 1523.4 1399 1530.8 1397.9 1533.4 1396 1542.8 1396.1 1546.2 1399.9 1547.8 1400.1 1553.9 1405.2 1553 1411.6 1556 1413.4 1556.1 1421.8 1562 1424.4 1558.8 1428.9 1557.1 1429.2 1557.8 1430.9 1555.2 1431.1 1553.1 1433.2 1553.2 1434.9 1555.4 1434 1556.4 1435 1558.6 1435 1559.4 1434 1566.8 1434.9 1567 1429.4 1569.4 1427 1573.8 1427.1 1575.2 1428.9 1579.8 1430.1 1581.9 1432.2 1581 1438.6 1584.9 1440.2 1584.9 1444.8 1582.8 1447.9 1575.4 1448 1573.1 1450.2 1572.1 1457.8 1573.8 1458.9 1577.4 1454 1580.8 1454.1 1582.4 1456 1585.6 1455 1586.6 1457 1587.1 1453.2 1591.6 1452 1593.9 1454.2 1593.9 1458.8 1591.8 1460.9 1589.2 1461.1 1585.8 1464.9 1579.4 1465 1578.4 1464 1575.8 1467.9 1573.4 1468 1572.6 1469 1569.4 1469 1568.4 1468 1566.6 1470 1562.4 1469 1560.1 1471.2 1560 1472.6 1561.2 1474.9 1563.6 1475 1565.2 1472.1 1566.8 1472.1 1568.1 1474.8 1571.9 1477.2 1569 1485.4 1569 1494.6 1570 1495.4 1570.1 1498.8 1576.2 1502.9 1578.8 1503.1 1585.2 1509.9 1587.8 1509.9 1589.4 1508 1591.9 1509.2 1590 1513.6 1592.9 1516.2 1593 1520.6 1595.9 1526.8 1593.4 1528 1590.4 1525 1585 1529.4 1588.2 1532.9 1589.9 1533.2 1589.1 1534.8 1590.9 1535.2 1591.9 1538.8 1588.1 1541.2 1584.8 1549.9 1581.4 1549 1580.6 1550 1577.2 1550.1 1574.6 1554 1566.2 1553.1 1565.9 1555.8 1564.6 1557 1560.4 1557 1558.1 1554.8 1556 1550.6 1556 1541.4 1554.8 1540.1 1553.6 1541 1545.2 1540.1 1543.9 1542.8 1540.1 1546.2 1540.9 1550.8 1539.6 1552 1534.4 1552 1533.1 1553.2 1533 1555.6 1534 1556.6 1532 1559.4 1534 1561.4 1534 1565.6 1533 1566.6 1535.9 1569.2 1536 1570.6 1534.6 1572 1533.2 1571.9 1531.6 1570 1529.4 1570 1528.1 1571.2 1529 1577.6 1526 1581.4 1526.1 1583.8 1528 1585.4 1526.8 1587.9 1525.2 1587.9 1522.8 1585.1 1520.4 1586 1516 1583.6 1516.1 1577.2 1519.9 1573.8 1521.2 1571.1 1523.9 1569.8 1523.9 1565.2 1521.2 1565.1 1516.1 1570.2 1515.9 1571.8 1512.1 1576.2 1511.9 1579.8 1510.1 1581.2 1508.1 1585.2 1508 1590.6 1506.1 1593.2 1506 1597.6 1505 1598.4 1509.2 1602.9 1510.8 1603.1 1514 1607.4 1513 1615.6 1515.9 1617.2 1516 1625.6 1518 1628.4 1517.9 1631.8 1515.8 1633.9 1511.1 1632.8 1511.6 1628 1509.2 1628.1 1507.9 1630.8 1505.2 1632.1 1502.6 1636 1500.2 1635.9 1497.6 1633 1493.2 1632.9 1491.1 1630.8 1492.1 1617.2 1494.2 1615.1 1496.6 1615 1497.4 1614 1501.4 1616 1502.8 1615.9 1504 1614.4 1502 1612.6 1502.9 1605.2 1499.4 1605 1498.4 1606 1496.1 1604.8 1496 1597.4 1494 1595.6 1494.1 1593.2 1495.9 1591.8 1496.1 1589.2 1498.9 1585.8 1500.1 1580.2 1501.9 1578.2 1500.6 1577 1498.4 1577 1497.6 1578 1494.4 1577 1492.8 1578.9 1489.2 1580.1 1485 1588.6 1486.9 1589.2 1487.2 1590.9 1488.9 1591.2 1488 1595.6 1490 1598.6 1487.8 1600.9 1485.2 1601.1 1484 1602.4 1485.2 1603.9 1486.6 1603 1488.9 1604.2 1490 1606.4 1488.9 1608.8 1485.1 1609.2 1487 1610.6 1484.9 1615.8 1478.6 1620 1473.4 1620 1472.1 1618.8 1472.1 1617.2 1474.8 1615.9 1475.8 1614.1 1471.4 1614 1469.2 1615.1 1468 1618.6 1469.9 1620.2 1470 1621.6 1467 1622.4 1467.1 1623.8 1469 1624.4 1468 1626.4 1468 1633.6 1468.9 1634.2 1469.1 1636.8 1471.2 1638.9 1473.6 1639 1474.4 1640 1479.8 1640.1 1485.9 1645.2 1485.9 1646.8 1484.1 1648.2 1484 1650.6 1482.8 1651.9 1475.2 1652.1 1471.6 1656 1468.2 1655.9 1466.1 1653.8 1468 1650.4 1463.8 1645.1 1458.2 1646.1 1455 1649.4 1455.2 1650.9 1462.6 1651 1464.9 1653.2 1465.1 1658.8 1467.9 1661.2 1468.1 1663.8 1470 1665.4 1469.4 1672 1473.8 1671.9 1475.9 1668.8 1476.1 1665.2 1480.4 1661 1481.8 1661.1 1484.2 1663.9 1486.6 1664 1487.9 1665.2 1488 1669.6 1489.2 1670.9 1494.6 1671 1495.9 1669.8 1495.9 1663.2 1494.6 1662 1490.2 1661.9 1487 1658.6 1488.1 1653.2 1491 1648.6 1492.1 1641.2 1495.4 1639 1498.8 1639.1 1500.9 1641.2 1501 1650.6 1502 1651.4 1501 1654.6 1503.9 1657.2 1504 1661.6 1505.2 1662.9 1508 1661.6 1506 1658.6 1506 1652.4 1510.2 1647.1 1513.6 1648 1515.4 1646 1518.8 1646.9 1521.4 1644 1526.6 1644 1535.9 1652.2 1536 1654.6 1537.2 1655.9 1539.6 1656 1540.9 1657.2 1540.1 1663.8 1541.4 1665 1542.8 1664.1 1544 1665.4 1542.6 1667 1539.6 1665 1538.1 1666.2 1538.2 1667.9 1541 1668.4 1540.9 1670.8 1539.6 1672 1537.2 1671.9 1533.6 1668 1526.2 1668.1 1525.1 1670.8 1528 1673.4 1528 1676.6 1526.6 1678 1520.2 1675.9 1519 1674.6 1519.6 1673 1514.2 1674.1 1514.1 1675.8 1516.9 1677.2 1516.2 1678.9 1520.6 1678 1523.9 1681.2 1522.8 1684.9 1520.4 1684 1518.8 1685.9 1516.2 1685.9 1515 1684.6 1514.6 1680 1513.2 1680.1 1510.6 1684 1501.2 1684.1 1500 1685.4 1500.1 1693.8 1504.9 1697.2 1505.1 1698.8 1507.9 1701.2 1507.9 1702.8 1506.6 1704 1499.2 1704.1 1496.1 1707.2 1494.9 1711.8 1491.8 1714.9 1487.2 1715.1 1485.1 1717.2 1484.9 1718.8 1480.1 1723.2 1480.1 1724.8 1482.2 1726.9 1486 1727.4 1486 1732.6 1483.1 1733.2 1483 1737.6 1485.9 1740.2 1486 1746.6 1487.9 1749.2 1488.1 1752.8 1495.9 1761.2 1498 1765.4 1497.9 1766.8 1496 1768.4 1496 1771.6 1498 1774.4 1497 1776.4 1497 1782.6 1498.2 1783.9 1501.8 1783.9 1506 1778.6 1506 1773.4 1504 1771.6 1502.9 1762.2 1497 1756.6 1497.1 1752.2 1499.9 1748.8 1500.1 1745.2 1503 1740.6 1502.9 1737.2 1501 1735.6 1501.1 1734.2 1503 1732.6 1503 1723.4 1501.1 1721.8 1501.4 1720 1504.8 1720.1 1505.9 1721.2 1506.1 1723.8 1510.4 1726 1512.6 1726 1513.9 1724.8 1514 1721.4 1515.2 1720.1 1517.6 1720 1518.9 1721.2 1519 1724.6 1520 1725.4 1520.1 1734.8 1523.9 1737.2 1524 1741.6 1526.2 1744.9 1530.6 1744 1531.9 1745.2 1531.9 1746.8 1529.1 1749.8 1536.9 1757.2 1537.2 1758.9 1538.6 1758 1540.2 1759.9 1542.6 1760 1543.9 1761.2 1547.9 1769.2 1548.1 1771.8 1551.2 1775.9 1555.4 1772 1558.6 1772 1559.9 1773.2 1560 1776.6 1560.9 1777.2 1562.1 1782.8 1563.9 1785.2 1564.1 1788.8 1567.9 1792.2 1568.1 1794.8 1571.9 1797.2 1572.1 1799.8 1574.6 1802 1577.9 1798.8 1578 1797.4 1571.1 1790.8 1571 1786.4 1573.9 1782.8 1574 1780.4 1575 1779.6 1576 1761.4 1578.9 1758.8 1580.1 1753.2 1582.9 1750.8 1582 1749.4 1584 1745.6 1584 1741.4 1586.9 1739.8 1587 1732.4 1587.9 1731.8 1588 1727.4 1589.2 1726.1 1591.4 1725 1594.6 1725 1595.4 1726 1608.6 1725 1609.4 1726 1614.8 1726.1 1616 1727.4 1616.1 1738.8 1618.8 1739.1 1620.2 1742.9 1624.6 1743 1625.8 1742.1 1631.9 1749.2 1632.1 1752.8 1634.9 1756.2 1634.9 1757.8 1633.1 1758.2 1633.1 1759.8 1634.6 1759 1635.2 1759.9 1637.6 1760 1642.9 1753.8 1644.1 1749.2 1649.2 1744.1 1651.8 1744.1 1653 1745.4 1652.1 1746.8 1653.4 1748 1660.6 1748 1661.4 1747 1662.6 1748 1663.4 1746 1664.4 1747 1665.6 1746 1666.4 1747 1673.8 1747.9 1677.2 1744.1 1679.9 1742.8 1681.2 1740.1 1683.8 1739.9 1685.1 1737.2 1687.9 1734.8 1688.1 1727.2 1691.9 1724.8 1693.1 1719.2 1694.8 1718.9 1695.1 1717.2 1697.2 1715.1 1705.6 1716 1706.2 1715.1 1708.6 1715 1710.6 1716 1711.4 1715 1714.6 1715 1715.4 1716 1719.6 1716 1720.2 1715.1 1722.6 1715 1723.4 1716 1726.8 1716.1 1731.2 1720.9 1732.8 1721.1 1733.1 1722.8 1734.8 1723.1 1735.1 1724.8 1739.9 1728.2 1740.1 1734.8 1742.8 1736.1 1745.2 1739.9 1748.8 1741.1 1751.2 1743.9 1754.8 1744.1 1756 1745.4 1756.1 1748.8 1758.9 1751.2 1759.1 1752.8 1766.2 1758.9 1770.8 1760.1 1773.2 1762.9 1778.8 1764.1 1781.4 1767 1790.8 1768.1 1793.4 1772 1798.8 1771.9 1801.4 1768 1811.6 1768 1812.4 1767 1826.6 1766 1828.2 1767.9 1831.8 1768.1 1833.2 1769.9 1838.8 1772.1 1841 1774.4 1841 1777.6 1840 1778.6 1841.2 1779.9 1842.9 1778.8 1842 1777.6 1842.6 1776 1846.2 1779.9 1850.8 1780.1 1852 1782.6 1849.1 1785.2 1847.9 1794.8 1844.1 1797.2 1845.2 1799.9 1848.8 1799.9 1850.9 1797.8 1851.1 1795.2 1853.9 1790.8 1855.1 1786.2 1859.2 1782.1 1862.6 1781 1866.2 1784.9 1870.6 1784 1872 1785.4 1871.9 1786.8 1870 1788.4 1868.9 1794.8 1864.1 1801.2 1864.2 1806.9 1870.8 1806.9 1873.2 1804.1 1874.9 1803.8 1874.1 1800.2 1881.2 1796.1 1883.6 1796 1884.4 1795 1894.8 1796.1 1896.1 1798.8 1899.9 1801.2 1902.1 1806.8 1903.9 1808.2 1904.1 1810.8 1906.8 1812.1 1909.2 1815.9 1914.6 1816 1915.9 1817.2 1915.9 1818.8 1913 1821.6 1918.2 1826.9 1921.2 1824.1 1922.6 1824 1923.9 1825.2 1924 1828.6 1925.2 1829.9 1934.6 1831 1935.4 1832 1946.8 1832.1 1951.9 1837.2 1953.2 1839.9 1960.4 1843 1974.6 1843 1979.2 1839.1 1985.6 1839 1986.4 1838 1990.8 1838.1 1993.4 1841 1996.4 1838 2001.6 1838 2003.4 1840 2046.6 1840 2048 1838.6 2048 1.4 2046.6 0;2012.4 29 2017.6 29 2018.9 30.2 2020 35.6 2018.8 36.9 2012.4 37 2011.1 35.8 2011 30.4;1501.6 50 1490.2 56.1 1488 59.4 1489.2 60.9 1490.8 60.9 1493.6 58 1498.8 60.1 1500.2 62.9 1503.6 63 1505.4 57 1511.4 61 1520.6 61 1522.9 58.8 1522.8 56.1 1513.4 56 1511.1 54.8 1510.8 53.1 1508.4 53 1507.8 52.1 1505.2 51.9 1503.8 50.1;1214.6 65 1208.8 69.9 1204.2 69.1 1204.9 70.8 1202.1 73.8 1203.2 74.9 1205.6 75 1207.2 73.1 1212.4 71 1218.8 70.9 1217.9 67.2;1320.6 69 1319 70.4 1321 73.4 1320 80.6 1322.6 84 1324 82.6 1322 79.6 1324 76.6 1324 71.4 1322.8 69.1;1142.6 92 1138.8 95.9 1134.2 97.1 1129.8 100.9 1128.6 100 1127.6 101 1126.6 100 1125.6 101 1124.2 100.1 1121.8 102.9 1117.2 105.1 1113.8 108.9 1111.2 109.1 1110 111.6 1111.9 113.2 1111.9 114.8 1110.6 116 1107.2 116.1 1105.1 118.2 1105 120.6 1106 121.6 1105 122.4 1105 126.6 1110.2 131.9 1114.8 132.1 1120.2 137.9 1123.6 138 1124.4 139 1125.6 138 1127.9 140.2 1127.9 146.8 1126.6 148 1121.2 148.1 1120.1 150.8 1128.2 156.9 1129.8 157.1 1132.2 159.9 1134.6 160 1135.9 161.2 1134.1 166.8 1135.4 168 1138.8 168.1 1140.9 171.2 1141.1 173.8 1144.9 177.2 1145.2 178.9 1146.9 179.2 1148.1 182.8 1149.2 183.9 1151.6 184 1152.1 181.2 1153.4 180 1154.8 180.1 1157.8 182.9 1159.9 179.8 1160.1 177.2 1161.2 176.1 1163.8 175.9 1166 173.6 1166 164.4 1163 162.6 1163 160.4 1164 159.6 1164 140.4 1165 139.6 1165 136.4 1164 135.6 1164 129.4 1162.8 128.1 1161.4 129 1160.6 128 1157.2 127.9 1155.9 125.2 1152.1 122.8 1149.8 118.1 1147.2 117.9 1144.1 115.8 1143 109.4 1145.2 107.1 1147.9 106.8 1147 100.4 1148 99.4 1146.1 96.8 1145.9 93.2;621.6 96 617.1 100.2 617 102.6 615.8 103.9 610.2 105.1 602.6 112 590.4 113 585.8 109.1 580.4 109 579.6 108 576.4 108 575.6 109 561.4 109 560.1 110.2 560 113.6 561.2 114.9 566.8 116.1 570.2 118.9 576.8 121.1 580.9 125.2 581 129.6 582 130.4 582 141.6 580.1 144.2 579.9 146.8 577.8 148.9 576.1 149.2 576 152.6 577 153.6 575.9 155.8 574.6 157 573 156.4 575.9 162.8 574.6 164 571.2 164.1 569.1 166.2 569 169.6 570 170.6 567.1 173.2 567 174.6 569.9 177.8 567.6 180 559.2 181.1 552.8 186.9 549.2 188.1 547.6 190 545.2 189.1 542.8 191.9 541.2 192.1 540 193.4 540 198.6 541.2 199.9 548.6 199 549.4 198 551.4 199 554.6 198 557.4 200 562.8 199.9 564 198.6 563 197.4 564 196.6 564.1 193.2 566.2 191.1 568.4 190 574.8 190.9 581.2 184.1 585.4 182 588.8 182.1 590.6 184 593.2 180.1 596.8 179.9 599 176.6 599 169.4 600.2 168.1 605.6 168 606.4 167 610.8 167.9 611.8 166.1 608 165.6 608 161.4 609.2 160.1 634.6 159 637.2 156.1 639.9 154.8 639.9 152.2 638 149.4 640.1 145.2 647.8 140.9 651.2 137.1 652.8 136.9 658.9 129.8 660 121.4 657 118.4 659 117.4 655.1 114.8 655 110.4 653.8 109.1 645.4 108 640.6 105 637.2 105.1 634.8 107.9 633.2 107.9 632 106.6 631.9 103.2 625.8 97.1;1324.6 97 1322.8 100.9 1321.4 100 1320 101.4 1323.4 104 1326.9 102.8 1326 101.4 1328 98.6 1327.8 97.1;526.6 100 524.2 101.1 522.6 104 511.2 104.1 508.1 107.8 509.8 107.9 512.4 106 518.6 106 519.2 106.9 523.6 107 524.4 108 534.8 106.9 533.8 104.1;547.6 104 546.6 105 541.2 105.1 540 106.4 541.2 107.9 547.6 108 549.2 109.9 555.9 110.8 555.9 107.2 552.8 104.1;494.6 112 489.2 114.1 486.1 117.2 486.1 118.8 488.8 119.9 491.2 117.1 498.8 113.9 498.8 112.1;1323.6 120 1321.4 120 1320.1 121.2 1321 131.6 1319.6 134 1318.6 133 1316.1 133.2 1316.1 134.8 1318 136.4 1318 140.6 1313.1 146.2 1314.2 147.9 1315.8 147.9 1317.4 146 1321.6 146 1322.6 147 1323.9 145.8 1323.9 144.2 1322 142.6 1323 137.4 1324 136.6 1324 131.4 1322 128.6 1322 124.4 1324 122.6;471.6 136 470.2 136.1 465.1 141.2 464.2 147.9 465.8 147.9 467.9 145.8 468.1 144.2 471.9 140.8;1680.6 143 1676.1 145.2 1676 149.6 1681.1 158.8 1682.4 160 1685.6 160 1687 158.6 1687.1 149.2 1688.2 148.1 1690.8 147.9 1692 146.4 1689.6 144;1317.6 159 1316.1 160.2 1315.9 162.8 1312.1 165.2 1311.9 167.8 1310.1 169.2 1310 171.6 1309 172.4 1309.1 174.8 1312 177.4 1312.1 181.8 1314 183.4 1313.1 187.8 1314.8 187.1 1317 190.4 1314.8 192.9 1313.2 192.1 1312 194.4 1314 195.4 1313 196.4 1314 197.4 1313 198.4 1313 202.6 1314.4 204 1318.8 204.1 1320.4 207 1324.6 206 1326.8 207.1 1330.2 211.9 1332.6 212 1333.6 211 1335.9 212.2 1336.9 214.8 1334.9 218.8 1332 220.4 1334.2 223.9 1351.8 221.9 1351.9 220.2 1348.1 217.2 1349.4 216 1352.8 215.9 1355.2 213.1 1359.2 211.1 1362.8 210.9 1365.4 208 1370.8 208.1 1372.4 211 1376.6 210 1379.4 212 1383.8 212.1 1386.4 216 1388.6 216 1389.4 215 1398.8 215.1 1401 217.4 1401 220.6 1402 221.4 1401 224.6 1402.2 225.9 1405.4 223 1408.6 223 1411.9 225.2 1412 233.6 1415.9 236.2 1416 238.6 1417 239.4 1416 246.6 1419.1 252.8 1421.4 255 1429.8 255.1 1434.2 259.9 1435.8 260.1 1437 261.4 1437 267.6 1436.1 268.8 1440.2 271.9 1442.8 272.1 1445.4 275 1452.6 275 1453.2 275.9 1455.8 276.1 1457 277.4 1457 281.6 1456 282.6 1457.2 283.9 1465.8 282.9 1467 281.6 1466 280.6 1466.1 276.2 1470.4 271 1473.8 271.1 1477.2 274.9 1478.8 275.1 1483.2 278.9 1490.8 280.1 1493.4 284 1495.9 280.8 1496 277.4 1497.2 276.1 1498.8 276.1 1501.6 279 1506.4 275 1509.8 275.1 1513.4 280 1517.6 280 1525.4 276 1526.8 276.1 1528.4 279 1530.4 278 1538.6 279 1538.9 278.2 1537 277.4 1539.6 276 1540.9 277.2 1540 278.6 1541.2 279.9 1546.8 280.1 1550 284.4 1549 285.4 1549 288.6 1550 289.4 1549 290.4 1550 303.6 1548.1 306.2 1548 309.6 1549 310.4 1549.1 315.8 1550.9 315.8 1552.1 309.2 1555 305.6 1554 293.4 1555 292.6 1556.1 285.2 1559.9 282.8 1560 279.4 1558.6 278 1552.2 276.9 1550 273.6 1550.9 271.2 1547.8 268.1 1545.2 267.9 1542.8 264.1 1540.4 264 1539.1 262.8 1539 253.4 1537.8 252.1 1533.4 252 1531.6 250 1529.2 250.1 1526.6 252 1517.2 251.9 1516 250.6 1517 248.6 1517 243.4 1514.8 240.1 1509.8 245.9 1504.4 246 1503 244.6 1502.9 241.2 1498.6 238 1489.2 241.1 1488 242.4 1488 247.6 1486.6 249 1481.2 248.9 1477.8 244.1 1473.2 243.9 1469.6 238 1465.6 241 1460.2 240.9 1458 239.6 1459 238.6 1458.6 236 1455.2 236.1 1448.8 241.9 1445.2 241.9 1442.8 236.1 1440.2 236.1 1438.8 237.9 1437.4 238 1434.1 234.8 1435 231.4 1432 225.4 1434.8 223.9 1435 222.4 1433.2 221.9 1430.1 218.8 1428.1 214.8 1428 209.4 1430 205.4 1428.1 203.8 1427.9 202.2 1426.6 201 1424.4 201 1423.6 202 1421.2 201.1 1418.8 207.9 1414.2 206.9 1410.1 200.8 1411 196.4 1408.1 194.8 1407.9 191.2 1400.1 183.8 1399.9 182.2 1397.8 180.1 1394.6 184 1384.2 183.9 1380.1 179.8 1379.9 177.2 1376.9 171.2 1373.8 168.1 1370.4 168 1369 169.4 1370 172.6 1367.1 176.2 1366.8 179.9 1364.6 181 1355.4 181 1354.6 182 1353.4 181 1350.6 184 1347.2 182.9 1345.6 181 1341.4 181 1340.8 183.9 1338.2 184.1 1335.1 186.2 1334.8 187.9 1330.4 189 1326.8 184.1 1324.1 182.8 1323.8 181.1 1320.4 181 1319.1 179.8 1319.1 177.2 1324.4 172 1330.8 172.1 1334.4 176 1336.9 174.8 1336.9 172.2 1335.2 171.9 1333.8 169.1 1329.2 167.9 1325.8 164.1 1321.2 163.9 1318.9 159.2;526.6 197 524.1 199.2 522.8 204.9 520.6 206 519.2 205.1 516 207.4 516.1 210.8 518.8 212.1 521.4 216 526.8 215.9 527.9 214.8 528.1 212.2 531 210.6 530 208.6 530 200.4;433.6 198 433.4 212 434.9 210.8 435 206.4 436 205.6 436 199.4;1941.4 207 1955.6 208 1957.8 209.1 1959.1 212.8 1960.9 214.2 1962 220.6 1961.1 221.2 1960.9 223.8 1959.8 224.9 1957.2 225.1 1956.1 226.8 1958.8 228.1 1961.2 230.9 1965.8 231.1 1972.9 236.2 1973 240.6 1971.9 242.8 1968 245.4 1969 255.6 1967.8 256.9 1963.4 257 1961.2 255.9 1957.8 247.1 1953.6 249 1949.4 249 1947.1 246.8 1946 239.4 1947.9 238.8 1948 236.4 1945.1 234.8 1946 233.4 1944.1 230.8 1943.9 227.2 1940.1 223.8 1938 219.6 1939 218.6 1938 211.4;749.6 207 744 211.4 744 224.6 747.9 228.2 749.1 233.8 751.9 236.2 752.1 237.8 754.2 239.9 755.8 240.1 757.9 242.2 758.2 243.9 759.6 244 760.1 241.2 763 236.6 763 229.4 760.1 226.8 760 225.4 762.8 223.9 764.1 221.2 766.9 218.8 767 211.4 765.6 210 759.2 209.9 756.6 207;505.6 212 502.8 215.9 500.1 217.2 498.8 219.9 496 221.4 497.2 223.9 502.6 223 504 224.4 503.9 226.8 501 229.4 500.9 233.8 497.6 238 495.2 237.9 493.6 236 491.8 237.9 489.2 237.9 487.1 235.8 487.1 233.2 488.2 231.1 490.6 232 491.9 230.2 488.2 229.9 482.6 223 481.6 224 476.2 224.1 472.6 228 469.2 227.9 466.6 224 457.4 225 455.1 227.2 454.9 228.8 452.6 230 451.6 229 446.2 228.9 442.8 224.1 441.2 224.1 438 230.6 439.4 232 441.8 231.1 444.9 233.2 446 235.4 445 240.6 446.2 241.9 447.8 241.9 450.2 239.1 454.8 238.9 457.2 236.1 458.6 236 459.9 237.2 460 241.6 461.4 243 465.6 243 466.4 242 467.4 243 469.6 243 470.4 242 476.6 243 481.4 240 483.9 241.2 483.9 242.8 481.2 244.1 478.8 247.9 473.2 248.1 472 249.4 472.9 250.8 469.6 253 459.4 253 454.8 249.1 451.4 248 446.8 253.9 437.2 253.1 430.6 260 425.4 260 423.8 257.1 421.2 257.1 420.9 258.8 418.8 260.9 417.1 260.2 417.1 261.8 419 262.6 416.1 267.2 416.1 269.8 419.8 268.9 425.2 264.1 433.6 263 437.2 260.1 440.8 259.9 444.4 256 449.6 256 450.4 255 468.6 255 469.4 256 475.6 256 478.4 254 484.6 254 486.6 256 488 254.6 487.1 253.2 489.2 251.1 491.4 250 495.8 250.9 495.1 249.2 501.2 244.1 502.8 243.9 504.1 241.2 506.8 239.9 508.1 237.2 516 230.6 515.9 221.2 506.8 212.1;426.6 228 425 229.4 425.1 236.8 426.4 238 435.8 238.9 436 235.4 434.9 233.2 431.4 233 430.2 233.9 428.1 231.8 427.9 229.2;1883.4 259 1886.8 259.1 1890 262.4 1888 266.4 1888.1 267.8 1890 269.4 1888 281.6 1885.2 282.1 1885 283.6 1887.6 284 1888.8 283.1 1893 288.4 1892.9 291.8 1887.6 296 1883.2 294.9 1882.6 293 1881.2 293.9 1876.1 288.8 1876 285.4 1875 284.6 1877.2 280.1 1883 278.6 1883 275.4 1882 274.6 1882.9 273.2 1880 270.6 1880 261.4;1168.6 263 1166.8 266.9 1164.4 267 1163.1 268.2 1163 272.6 1161.1 274.2 1161 275.6 1162.8 276.1 1164.1 278.8 1167.9 281.2 1168 286.6 1170 289.4 1170 293.6 1172 295.4 1172 302.6 1168.1 305.2 1168 312.6 1166.9 314.8 1164.8 313.1 1162.4 313 1161.1 315.2 1163 317.6 1160.1 320.2 1160 321.6 1162.9 324.2 1163 325.6 1162 326.4 1162 337.6 1160 338.6 1162.4 341 1166.8 340.1 1169.2 343.9 1172.9 345.2 1173.2 346.9 1174.6 345 1175.2 346.9 1178.6 348 1179 345.4 1178.1 344.2 1181.8 342.9 1183.9 340.8 1184.1 336.2 1188 333.6 1187.9 330.2 1186 328.6 1186.1 327.2 1188 325.6 1187.9 324.2 1186 322.6 1187 320.6 1187 305.4 1186 304.6 1186 299.4 1186.9 298.8 1187 294.4 1188 293.6 1188 290.4 1187 289.6 1188 288.6 1188 286.4 1187 285.6 1187 269.4 1181.8 264.1 1172.4 266;409.6 275 407.9 278.8 404.1 281.2 404 284.6 402 287.4 402.2 289.9 403.8 289.9 409.9 282.8 410 276.4 411 275.4;1867.4 284 1870.6 284 1871.9 285.2 1873 294.6 1867.8 299.9 1865.4 300 1863 297.6 1863 290.4;1913.4 292 1914.8 292.1 1917 294.6 1912.1 297.2 1913.1 299.8 1916.4 298 1917.9 299.8 1916.6 301 1907.2 300.9 1906 299.6 1906.1 296.2;341.6 306 339.8 307.9 338.2 308.1 334.8 311.9 330.2 312.1 329 313.4 330.1 315.8 331.8 315.9 333.4 314 336.6 315 339.2 312.1 342.8 311.9 343.9 310.8 344 308.4;1793.6 313 1792 314.4 1791.9 318.8 1789.2 320.1 1787.9 322.8 1784.1 325.2 1784.1 326.8 1785.4 328 1790.8 328.1 1795.4 332 1800.8 331.9 1803 329.4 1800.1 326.8 1800.1 325.2 1802.6 324 1805.4 327 1808.8 325.9 1810 324.6 1810.1 321.2 1811.9 319.8 1811.9 317.2 1810.6 316 1809.6 317 1806.2 316.9 1802.6 313;1548.6 318 1546.8 319.9 1545.2 320.1 1544 322.6 1547.9 325.2 1549.2 327.9 1550.6 328 1551.9 326.8 1552 324.4 1550 322.6 1550.9 319.2;1267.6 328 1265.2 329.1 1264 331.6 1264.9 332.2 1265.1 334.8 1269.6 339 1271.9 335.8 1272 332.4 1270.9 330.2;1549.6 332 1546.8 335.9 1544 337.4 1546 340.4 1544 345.4 1545.4 348 1546.8 347.9 1548.1 345.2 1552 342.6 1552 335.4;1853.4 344 1858.8 344.1 1860 345.4 1860 350.6 1855.1 353.2 1854.9 355.8 1852.8 357.9 1848.2 357.9 1840.1 350.8 1841.2 348.1 1850.6 347;1832.4 352 1835.8 352.1 1838 355.4 1836 370.6 1832 373.4 1832.1 374.8 1836 377.4 1835.9 379.8 1833.6 382 1830.2 380.9 1828.1 378.8 1828 370.4 1826 365.6 1829.9 358.8 1830.1 355.2;450.6 422 442.6 427 441.8 425.1 440.1 425.2 441 426.6 439.1 428.2 438.9 429.8 434.1 433.2 436 437.4 434.8 440.9 431.4 439 428.6 441 427.6 440 426.6 441 421.4 441 418.6 437 410.2 438.1 407.9 442.8 401.1 449.2 401.9 452.8 398.8 455.9 393.2 458.1 390.8 463.9 384.4 464 381.6 461 366.4 461 361.8 457.1 359.4 457 359.1 458.8 361 460.4 360.1 465.8 361.2 466.9 363.6 467 365.2 464.1 366.8 464.1 368 466.6 366.1 468.2 366 470.6 367.4 472 377.6 472 382.4 470 387.6 470 389.2 471.9 390.8 472.1 392 473.4 390.8 475.9 388.2 476.1 386.6 478 385.2 477.1 384.9 478.8 383.2 479.1 381 481.4 382.1 486.8 386.9 491.2 387.1 492.8 389.2 494.9 393.8 493.9 397.4 491 411.6 492 416.2 495.9 422.8 496.1 424 498.6 422.1 500.2 422.1 501.8 426.8 502.1 428.4 504 444.6 504 447.2 502.1 449.6 502 450.2 502.9 454.6 503 455.4 504 462.6 504 465.2 505.9 469.8 506.9 472 502.4 468 498.6 468 485.4 469.2 483.1 470.9 483.8 470.9 482.2 469.2 481.9 469 480.4 471.9 477.8 473.1 473.2 475.4 472 480.6 472 483.4 470 487.6 470 488.2 470.9 490.8 471.1 493.2 473.9 494.8 473.9 499.9 470.8 500 461.4 496.1 458.8 494.8 456.1 492.1 454.8 490 449.6 489.9 446.2 488.6 445 484.2 444.9 482.1 442.8 480 438.6 479.9 434.2 476.8 430.1 474.2 430.9 475 429.4 473.4 428 472 429.6 473.8 432.9 471.6 434 469.6 433 462.4 434 457.2 431.9 454.1 428.8 454.9 424.2 453.2 424.9 451.9 422.2;981.6 422 978.6 424 969.2 424.1 967.9 426.8 965 429.4 966 430.4 965 438.6 964.1 439.2 962.9 444.8 960.1 448.2 960 453.6 963.9 457.2 964.1 459.8 967.9 464.2 968.1 466.8 969.2 467.9 971.8 468.1 976.9 473.2 977 478.6 972.1 481.2 972 486.6 970.8 487.9 969.2 487.9 966.4 485 964.8 486.9 963.1 487.2 962 489.6 964.4 492 974.6 492 977.4 494 978.9 493.2 980 495.4 980 503.6 982 507.4 982.1 510.8 984 512.4 984 522.6 988 525.4 986.8 527.9 985.1 528.2 985 530.6 992 537.4 991.9 542.8 988.1 545.2 988.1 546.8 990.8 548.1 995.2 552.9 996.8 553.1 1003.9 560.2 1003.9 563.8 1002.6 565 1001.2 564.1 1000.1 565.8 1001.2 566.9 1005.6 567 1006.6 568 1009.2 563.1 1018.8 563.9 1020.1 561.2 1024 557.6 1023.9 555.2 1022 552.6 1021.9 549.2 1020 546.6 1020 537.4 1022.9 533.8 1023 531.4 1024 530.6 1023 513.4 1024 512.6 1024.1 509.2 1027.9 506.8 1028 501.4 1022.1 492.8 1023 488.4 1021.4 489 1020.1 487.8 1019.9 483.2 1017.8 481.1 1015.4 482 1013.2 480.9 1008.8 476.1 1005.4 476 1004.1 474.8 1006 470.6 1006 464.4 1007.9 462.8 1008 461.4 1004.1 458.8 1002.9 448.2 1000.1 445.8 999.8 444.1 996.1 442.8 992.1 434.8 990.9 429.2 984.8 423.1;1558.6 426 1556 435.6 1560 442.6 1558.6 444 1555.2 444.1 1553.1 447.2 1552 454.6 1553.4 456 1558.6 456 1559.9 454.8 1556.1 450.8 1557.2 448.1 1558.8 448.1 1561.8 450.9 1570 443.6 1570 437.4 1568.1 435.8 1566.9 431.2;1836.4 444 1839.8 444.1 1843.2 447.9 1846.8 448.1 1849.9 452.2 1848.9 456.8 1847.2 456.1 1843.8 461.9 1840.2 461.9 1839 460.6 1838.9 457.2 1836.2 455.9 1834.1 452.8 1836 449.4 1834 446.4;1521.6 452 1520 453.4 1521.2 455.9 1525.4 454 1526.9 454.8 1526.8 452.1 1525.4 453 1524.6 452;1549.6 461 1548 462.4 1549 464.4 1548 474.6 1546.9 476.8 1545 477.6 1546.8 478.1 1547.1 479.8 1548.9 481.2 1549 485.6 1551.9 489.2 1552.1 491.8 1555.9 493.2 1556.1 495.8 1561.9 502.2 1561 503.4 1561.9 504.8 1560 505.6 1561.9 506.2 1562 510.6 1561.1 511.2 1560.9 513.8 1551.1 523.2 1548.9 530.8 1540.1 537.2 1541 542.6 1539.8 543.9 1537.4 544 1536.1 542.8 1537 541.4 1534.8 536.1 1532.1 537.2 1533 550.6 1530.1 553.2 1530 554.6 1531.4 556 1534.8 555.9 1537.4 552 1542.8 553.9 1544 552.6 1544.1 549.2 1545.4 548 1546.8 548.1 1549.4 551 1558.6 550 1560.1 553.8 1563.9 556.2 1564.6 561 1566.9 559.8 1567.1 557.2 1573.9 550.8 1575.1 546.2 1579.9 540.8 1580.1 537.2 1582.8 535.9 1584.1 533.2 1586.9 530.8 1586.9 528.2 1584.1 526.8 1584.1 525.2 1585.4 524 1589.8 524.9 1591.2 523.1 1596.9 520.8 1598 518.6 1598 497.4 1593.8 493.1 1588.2 491.9 1586.6 490 1580.4 489 1578.8 491.9 1577.2 491.9 1576 490.6 1575.9 486.2 1572.1 482.8 1571.9 479.2 1569.8 477.1 1568.2 477.1 1566.8 479.9 1565.2 479.9 1563.9 477.2 1560.1 474.8 1560 471.4 1558.8 470.1 1556.2 470.1 1554.6 472 1552.1 470.8 1552.1 469.2 1553.9 467.8 1554 465.4 1551.9 461.2;1158.6 484 1155.2 485.1 1153 487.4 1154.2 489.9 1156.8 490.1 1158 491.4 1157.9 508.8 1156.6 510 1149.2 510.1 1148 511.4 1147.9 514.8 1144.1 517.2 1144.1 520.8 1146 522.4 1145.9 526.8 1143.9 530.8 1140.1 534.2 1139.9 535.8 1137.8 537.9 1134.6 536 1132.1 537.2 1132.1 538.8 1134.8 540.1 1136 542.6 1133.1 546.2 1131.9 551.8 1130.6 553 1129.1 552.2 1129.9 556.8 1126.8 559.9 1124.2 560.1 1121.1 563.2 1120 565.4 1119.9 570.8 1116 573.4 1119.9 576.2 1121.1 581.8 1125 586.4 1124.9 589.8 1120 597.4 1120 619.6 1121 620.4 1121 626.6 1123.9 629.2 1124 631.6 1126.2 635.9 1130.6 636 1131.9 637.2 1131.9 638.8 1129 641.4 1129 644.6 1130 645.4 1129.1 646.8 1130.8 646.9 1132.2 644.1 1134.6 644 1137.9 649.2 1137 653.6 1138 654.4 1138 658.6 1136 660.4 1136 666.6 1139.1 672.8 1141.4 674 1145.4 672 1149.8 671.9 1151.9 669.8 1152.1 665.2 1153.4 664 1156.8 663.9 1163.9 657.8 1160.1 654.8 1159.1 650.2 1160.2 648.1 1162.6 648 1163.9 646.8 1165.2 643.1 1166.9 642.8 1166 641.4 1168 639.6 1168.1 633.2 1169.4 632 1173.8 631.9 1175 630.6 1173.1 628.8 1171.9 625.2 1169.4 624 1166.8 627.9 1163.4 628 1162.1 629.2 1163 630.6 1160.8 632.9 1158.6 634 1153.2 633.9 1149.1 628.8 1148.9 627.2 1143.1 622.8 1143 618.4 1143.9 617.2 1140.1 614.8 1137.9 609.2 1135.1 605.8 1135 603.4 1134 602.6 1134.9 601.2 1132 598.6 1132.1 593.2 1133.2 592.1 1135.8 591.9 1137.2 588.1 1141.8 587.9 1144.9 584.8 1148.1 577.2 1154.8 573.9 1157.9 570.8 1158 568.4 1156.1 566.8 1156.1 565.2 1157.4 564 1163.8 563.9 1165 562.6 1165.1 558.2 1166.4 557 1170 556.6 1169.9 554.2 1167 550.6 1168 549.6 1167 548.6 1167 542.4 1168 541.6 1169.1 535.2 1172 533.6 1172 531.4 1171 530.6 1171 511.4 1171.9 510.8 1172.1 508.2 1174.9 504.8 1175 502.4 1166.1 491.8 1164.9 487.2 1162.6 486 1161.2 486.9 1160.9 485.2;557.6 504 556 505.4 557 507.4 557.1 514.8 558.8 515.1 564.2 520.9 566.6 521 567.9 519.8 567 511.4 568.2 510.1 573.6 510 575.2 511.9 578.6 512 579.9 513.2 582 517.4 581 519.4 581.9 522.8 577.8 528.9 572.4 529 572 530.6 573.4 532 581.8 530.9 584 528.6 583 527.6 583 524.4 583.9 523.8 584.1 521.2 588 516.6 588 513.4 586.1 511.8 585.9 510.2 580.6 508 572.4 508 566.6 504 564.6 505 559.4 505;1512.6 532 1510.6 534 1505.2 534.1 1494.8 539.9 1485.2 542.1 1479.1 545.8 1480.4 547 1483.6 547 1484.4 546 1488.6 547 1495.2 543.1 1502.6 543 1503.4 542 1505.8 542.1 1507.4 544 1509.2 542.1 1510.6 542 1512.8 543.9 1514 541.4 1512.1 538.8 1512 536.4 1514 533.4;1073.6 568 1072.1 569.8 1078.2 575.9 1079.8 576.1 1082.2 578.9 1083.8 578.9 1083.9 576.2 1080.1 571.8 1079.9 569.2 1078.6 568;1093.6 584 1092 585.4 1092.1 589.8 1094.4 592 1098.8 591.9 1100 590.6 1099.9 585.2 1098.6 584;1017.6 585 1014 588.4 1016.1 594.8 1018.8 596.1 1021.2 599.9 1026.8 599.9 1026.9 598.2 1022.8 594.1 1020.2 593.9 1018.1 591.8 1019 586.4;1067.6 593 1066.1 594.2 1066 595.6 1068 597.4 1067.9 602.8 1066.6 604 1053.2 604.1 1051.9 606.8 1049.1 609.2 1049 611.6 1047.8 612.9 1044.4 613 1043 611.6 1043.1 608.2 1044.8 607.9 1045.9 606.2 1041.6 604 1040.1 605.2 1040 622.6 1041.2 623.9 1045.8 625.9 1048.1 620.2 1050.2 618.1 1054.8 619.9 1056.2 618.1 1058.8 617.9 1061.2 615.1 1062.8 614.9 1062.1 613.2 1065.4 611 1066.4 612 1070.8 612.1 1075.4 615 1082.8 616.1 1085.4 618 1087.9 616.8 1084.9 611.2 1083.1 609.8 1081.9 605.2 1076.1 602.8 1075.9 596.2 1073.2 595.9 1070.8 593.1;1103.6 596 1102 597.6 1104 600.4 1103 603.6 1104 604.4 1104.1 609.8 1107.9 613.2 1108.1 616.8 1110.8 616.9 1113 614.6 1110 611.6 1110.1 609.2 1112 606.4 1110.8 604.1 1108.1 602.8 1108 601.4 1111.9 598.8 1111.9 597.2 1109.4 596 1107.8 597.9 1106.4 598;1031.6 599 1031 601.6 1032.1 603.8 1033.4 605 1035.8 604.9 1034.9 600.2;797.6 608 795.1 609.2 794 614.6 797 619.4 796 620.4 796.1 622.8 798.6 624 799.9 622.8 800.1 620.2 804.9 615.8 805 613.4 803.1 611.8 803 609.4 801.8 608.1;1489.6 613 1486.8 616.9 1485.1 616.2 1486 620.6 1485 621.4 1485 624.6 1480.1 631.2 1479.9 634.8 1476.1 638.2 1475.9 639.8 1471.1 645.2 1470.9 647.8 1466.1 653.2 1466 656.6 1464 659.4 1464 666.6 1461 668.4 1462 673.6 1461 674.4 1461 678.6 1460.1 679.2 1458.9 684.8 1451.8 691.9 1449.4 692 1445.6 694 1443.2 693.9 1441.6 692 1430.4 692 1428.6 694 1425.2 693.1 1422.8 695.9 1420.1 697.2 1420.1 702.8 1421.2 703.9 1423.8 704.1 1429.2 709.9 1433.4 708 1448.6 708 1449.4 707 1454.6 707 1457.2 704.1 1464.6 704 1465.9 702.8 1468 687.4 1472.1 676.2 1477 669.6 1476 667.6 1476.1 663.2 1482.8 659.9 1484.1 657.2 1490.9 650.8 1490 640.4 1488.1 638.8 1488.1 637.2 1491.9 634.8 1492.1 632.2 1496.2 628.1 1498.6 628 1499.9 626.8 1499.1 622.2 1503 618.6 1502.9 617.2 1498.8 614.1;1900.4 618 1904.8 618.1 1910.9 622.2 1909.9 625.8 1907.8 627.9 1905.2 627.9 1903.1 626.8 1902.8 625.1 1901.4 626 1899.1 623.8 1899 619.4;811.6 633 810.1 634.2 809.8 636.9 806.4 636 805.1 637.2 804.9 638.8 803.1 640.2 803.2 641.9 806.8 642.1 808.4 644 809.4 643 812.6 643 813.6 644 814.9 642.8 816 640.6 815.9 634.2;1285.6 636 1283.2 637.1 1277.1 643.2 1275.9 647.8 1274.1 649.2 1272.9 652.8 1270.1 655.2 1270 662.6 1267.8 665.9 1264.2 665.9 1262.6 664 1257.4 664 1254.8 668.9 1252.2 668.9 1250.4 667 1247.4 670 1244.6 668 1243.1 668.8 1242.8 664.1 1237.2 663.9 1235.9 661.2 1233.4 660 1232.1 661.2 1231.9 663.8 1228.1 667.2 1227.9 670.8 1225.4 672 1222.8 669.1 1215.4 669 1209.6 665 1192.4 665 1191.6 664 1187.4 664 1183.4 666 1182.4 664 1180.1 665.2 1181 666.6 1179.8 667.9 1173.4 668 1171.9 665.2 1169.4 664 1166.8 667.9 1160.4 667 1159.1 668.2 1160 669.4 1159 670.4 1160 671.4 1159.9 674.8 1157.2 676.1 1155.9 678.8 1151.1 682.2 1151.1 683.8 1157.2 690.9 1162.8 692.1 1165.4 696 1168.4 692 1191.6 692 1194.6 690 1196.1 693.8 1199.9 696.2 1200 698.6 1201.2 699.9 1203.4 698 1205.8 698.9 1209.4 696 1214.6 696 1217.2 699.9 1222.6 702 1225.2 700.1 1228.8 699.9 1230.9 697.8 1228 694.6 1228.1 693.2 1230.6 692 1233.2 694.9 1238.8 696.1 1240.1 698.8 1242.8 700.1 1245.2 702.9 1248.4 700 1254.6 700 1258.2 702.9 1261.8 703.1 1267.4 707 1274.6 707 1277.4 705 1278.6 707 1281.2 703.1 1286.8 702.9 1289.4 700 1294.8 703.1 1297.4 707 1314.8 706.9 1318.9 702.8 1320.1 697.2 1323.9 692.8 1324.1 689.2 1327.9 685.8 1328 681.4 1329.9 679.8 1330 678.4 1327.8 676.1 1325.2 675.9 1320.6 673 1318.6 674 1309.4 674 1306.6 676 1302.4 675 1300.9 678.8 1297.8 681.9 1295.2 681.9 1293.4 680 1290.6 684 1284.8 681.1 1282.2 680.9 1277.6 678 1276.2 678.1 1274.6 680 1272.1 678.8 1272.1 677.2 1274 675.6 1275.1 669.2 1279.9 664.8 1280.1 661.2 1283.9 658.8 1286 654.6 1286 650.4 1288 647.6 1288 637.4;1936.4 678 1940.6 678 1941.9 679.2 1941 683.6 1942 685.6 1939.8 687.9 1936.2 687.9 1934.1 685.8 1935 681.4 1934 680.4;1694.4 691 1698.8 691.1 1700.9 693.2 1701 697.6 1698.8 699.9 1693.4 702 1691.1 700.8 1692 697.4 1689 694.4;386.6 700 383.6 704 379.2 702.9 378.2 701.1 377.8 703.9 371.2 707.1 369 712.4 369.1 715.8 371.4 714 376.6 714 377.4 715 378.6 714 382.8 716.1 385.2 718.9 386.6 719 390.2 715.1 398.6 715 402.8 719.9 404 718.6 403.9 716.2 402 713.6 402.9 706.2 401.2 706.1 398.6 709 394.2 708.9 388.1 703.8 387 701.6 387.9 700.2;1681.4 704 1686.8 704.1 1690 709.4 1689 710.4 1688.9 713.8 1685.1 718.2 1684.9 720.8 1682.6 724 1676.2 721.9 1674 719.6 1674.1 716.2 1676.9 712.8 1679.1 706.2;1721.4 704 1731.6 704 1733.9 706.2 1733 723.6 1730.8 725.9 1729.2 726.1 1728 728.6 1731.2 730.9 1733.8 731.1 1738 735.4 1737.9 736.8 1736 738.4 1737 744.6 1735.9 746.8 1732.8 749.9 1729.2 750.1 1727.6 752 1725.2 751.9 1721.6 749 1718.2 748.9 1714 745.6 1715 744.6 1714 743.6 1714 734.4 1716.1 729.2 1719 727.6 1718.9 725.2 1717.1 724.8 1716 719.4 1715 718.6 1715 711.4;1696.4 718 1697.8 718.1 1698.4 720 1705.6 719 1707.9 721.2 1708 727.6 1705.8 729.9 1698.2 728.9 1693.8 725.1 1691.1 724.8 1692.1 719.2 1694.6 720;1283.6 729 1280.1 731.2 1280 734.6 1284.8 737.1 1286.4 739 1289.2 736.1 1290.6 736 1293.2 738.9 1297.6 740 1304 734.6 1303.9 733.2 1301.2 731.9 1298.6 729 1293.2 729.1 1290.6 732 1289.2 731.9 1286.8 729.1;1693.4 731 1699.6 731 1703.9 733.2 1704 743.6 1702.6 745 1693.4 745 1690.8 747.9 1689.4 748 1688 745.4 1690.9 742.8 1691 733.4;1680.4 734 1683 736.4 1681.1 738.2 1681.1 739.8 1682.8 739.1 1684.9 741.2 1684.9 746.8 1683.6 748 1673.2 747.9 1672 745.4 1674.9 743.8 1676.1 737.2;1580.6 737 1580 737.6 1580.9 738.8 1578.8 740.9 1574.1 742.2 1574.1 743.8 1576 745.4 1574.8 747.9 1567.4 748 1566.6 749 1565.4 748 1564.1 749.2 1564 758.6 1566.8 760.1 1572 765.4 1572 772.6 1573 773.4 1572.1 786.8 1576.8 789.1 1579.2 791.9 1582.8 792.1 1585.2 795.9 1587.6 796 1591.2 793.1 1592.8 792.9 1593.1 791.2 1595.9 788.8 1595 786.6 1595 775.4 1598 770.6 1598 765.4 1593.9 757.2 1591.1 754.8 1590.9 753.2 1586.1 749.8 1585.9 740.2;456.6 749 455.9 752.8 450.1 757.2 449 761.6 451.2 763.9 452.8 764.1 459.6 772 458.9 767.2 456 762.6 456.1 760.2 459 757.6 459 753.4 458 752.6 459 749.4;1689.4 759 1695.6 759 1696.9 760.2 1697 764.6 1694.8 767.9 1692.2 767.9 1687.8 764.1 1685.4 764 1684.1 762.8 1685.2 760.1 1688.6 760;561.6 766 557.1 768.2 558 770.4 558 772.6 557 773.4 557.2 778.9 558.9 778.8 559.1 776.2 563.9 770.8 563.9 767.2;751.6 768 748.8 770.9 742.2 773.1 741 775.4 742 782.6 744 785.4 744 791.6 743.1 792.8 748.4 795 769.6 795 775.4 799 786.6 799 788.2 797.1 790.6 797 790.2 798.9 796.6 799 798.6 800 801.2 797.1 802.9 796.8 804 794.6 804 789.4 805.2 788.1 813.6 788 816 785.6 814.6 784 810.4 784 808.8 785.9 806.4 786 805.4 785 802.4 787 801 785.6 800.8 782.1 798.4 782 794.6 780 785.2 779.9 784 778.6 783.9 775.2 778.8 772.1 766.4 773 765.6 772 761.2 771.9 758.8 768.1;717.6 773 716.1 774.2 716 778.6 714.8 779.9 713.2 779.9 711.8 778.1 709.4 778 707.8 779.9 705.2 780.1 703.9 782.8 694.8 791.9 691.2 792.1 689.1 794.2 691.9 797.2 691.9 798.8 690.6 800 686.4 799 684.1 801.2 682.9 804.8 680 807.4 679.9 814.8 677.1 817.2 677 819.6 676 820.4 676.9 821.8 673 827.4 673 833.6 674 835.6 672 837.4 673 839.6 672.1 840.2 671.9 842.8 670.8 843.9 668.2 844.1 666 846.4 668 849.4 666 853.4 668 857.4 668 882.6 665.2 884.1 664 886.6 667.9 889.2 668 894.6 666 897.4 666.9 898.8 662.8 903.9 657.2 903.9 654.6 900 652.1 902.2 654 928.6 651 934.6 652.2 935.9 654.6 936 657.2 932.1 662.6 932 665.2 930.1 667.8 930.1 669 931.4 669 942.6 672.4 944 674.8 943.9 677.2 940.1 687.9 938.8 688 931.4 686.1 928.8 686 926.4 688.9 923.8 689 921.4 687.1 919.8 686.9 916.2 685.2 915.9 684 913.4 685.2 912.1 688.6 912 689.9 910.8 690.1 908.2 692 905.6 692 901.4 695 895.6 695 887.4 695.9 886.8 696.1 884.2 699 880.6 698 872.4 696.1 870.8 696 869.4 698.6 868 701.2 870.9 704.8 870.9 705.9 869.8 707 864.4 704.1 862.8 704.1 861.2 705.4 860 710.8 859.9 714 854.6 712.8 852.1 710.4 852 704.8 857.9 702.2 857.9 700.1 855.8 700 849.4 702 846.6 702 835.4 705 832.6 705 829.4 703 826.6 703.1 823.2 705.1 819.2 710.9 813.8 711.1 811.2 713.1 807.2 714.9 805.8 716.1 800.2 720.2 796.1 728.6 796 730.4 794 733.2 795.9 735 795.6 735 788.4 733.2 787.9 732 785.4 734.9 782.8 735.9 776.2 731.6 773 729.2 773.1 726.6 776 725.2 775.9 722.8 773.1;531.6 783 528.1 787.8 535.8 790.9 533.9 785.2;1085.6 788 1084.6 789 1081.2 789.1 1080.1 790.8 1088.8 794.1 1090 795.4 1090.1 798.8 1091.8 798.9 1092.1 797.2 1095.9 793.2 1094.8 792.1 1089.2 790.9 1089.8 789.1;817.6 796 809.1 805.2 809 808.6 811.9 813.2 813.1 818.8 815.9 821.2 817.2 823.9 819.9 825.2 820 828.6 821 829.4 820.1 833.8 822.8 835.1 823.9 837.2 825.1 846.8 827.9 849.2 828.1 851.8 830.9 855.2 833 860.4 829 865.4 829 886.6 830 887.4 830.1 890.8 834.9 895.2 836 897.6 832.1 898.8 833.4 900 834.4 899 837.8 899.1 846.2 907.9 850.8 908.1 852.1 910.8 854.8 912.1 857.2 915.9 866.6 916 872.4 921 878.8 920.1 884.9 926.2 885 928.6 886.2 929.9 888.2 928.1 890.6 928 892.9 929.2 893.2 930.9 894.8 930.1 895.1 931.8 899.2 935.9 908.6 935 912.8 937.1 916.1 946.8 918.8 948.1 921.2 950.9 926.8 952.1 927.9 953.2 928.1 955.8 930.2 957.9 932.2 956.1 934.6 956 937.2 958.9 941.6 960 945.2 956.1 952.8 953.9 950 947.6 949.9 945.2 948 943.6 948 938.4 946 933.6 947 926.4 945.2 926.9 944 924.6 944 920.4 945 919.4 942.8 917.1 941.2 916.9 940 914.6 939 904.4 936 898.6 936.8 895.1 933.4 894 930.8 895.9 927.2 896.1 924.1 899.2 923.9 902.8 918.1 905.2 920.1 909.8 923.9 913.2 922.8 915.9 918.4 916 915.6 918 911.4 918 908 914.6 910 910.6 909.1 907.2 912 906.6 910.8 904.1 908.4 904 907.4 905 906.6 904 902.4 904 900.6 906 895.4 906 893.4 904 890.6 908 885.4 908 882.6 906 876.4 906 874.1 903.8 874.8 902.1 872.2 902.1 870.6 904 868.1 902.8 868.1 901.2 870 899.6 868.8 897.1 865.4 897 863.8 895.1 861.2 894.9 858.8 892.1 856.1 890.8 854.8 888.1 849.4 888 848.1 886.8 847.9 879.2 842.1 874.8 838 866.6 838 856.4 839 855.6 839 847.4 840 846.6 839 836.4 841 834.6 840.9 833.2 838 830.6 838 818.4 838.9 817.2 836.1 814.8 833.9 809.2 828.1 802.8 826.8 800.1 825.2 799.9 821.8 796.1;1139.6 800 1136 801.4 1138 802.4 1138.1 809.8 1144.8 813.1 1146.2 814.9 1150.8 816.1 1152.2 818.9 1153.8 818.9 1154.9 817.8 1155.1 815.2 1158 813.6 1156 810.6 1155.9 805.2 1151.4 806 1150.6 805 1147.4 805 1146.8 804.1 1144.2 803.9 1140.8 800.1;1205.6 800 1204.1 801.2 1203.9 803.8 1200.1 806.2 1201.9 808.2 1201.9 810.8 1197.8 813.9 1193.4 814 1190 816.4 1191.2 818.9 1194.8 819.1 1200.9 825.2 1201.1 826.8 1203.9 829.2 1204 832.6 1205.2 833.9 1206.9 833.8 1208.1 827.2 1211.9 823.8 1211.1 821.2 1212.8 820.9 1214.2 819.1 1228.6 820 1229.4 819 1237.9 818.8 1237.9 817.2 1236.1 815.8 1235.9 813.2 1233.2 811.9 1230.8 808.1 1228.2 807.9 1221.8 801.1;1513.4 818 1519.8 818.1 1521.9 820.2 1521.9 823.8 1519.6 826 1513.2 825.9 1512 824.6 1512 819.4;1165.6 824 1164.1 825.2 1164.1 827.8 1165.2 829.9 1166.6 829 1168 830.6 1166.8 831.9 1165.4 831 1164 832.4 1163.9 843.8 1161.6 846 1159.2 845.9 1157.6 844 1154.4 844 1153.1 845.2 1151.9 850.8 1149.1 854.2 1147.9 858.8 1144.1 861.2 1144 866.6 1145.8 866.9 1147.6 865 1151.4 867 1158.6 868 1161.4 872 1162.8 871.9 1163.1 869.2 1165.4 868 1166.8 868.1 1169.4 871 1174.6 868 1176 869.4 1176.1 874.8 1178.6 875 1179.2 873.1 1180.8 872.9 1183.9 869.8 1188.1 861.2 1190.9 858.8 1192 849.4 1196 841.6 1196 835.4 1192.1 831.8 1191.9 830.2 1188.1 826.8 1186.8 824.1 1183.2 824.1 1178.8 828.9 1175.4 829 1169.8 824.1;617.6 840 616 841.4 616 848.6 618.9 851.2 619.2 853.9 630.6 854 631.9 852.8 631.9 848.2 628.8 845.1 625.2 845.1 622.8 847.9 621.2 847.9 620 846.6 619.9 841.2;638.6 844 637.1 845.2 637 848.6 638.2 850.9 639.9 851.2 640.2 852.9 641.9 853.2 641.2 854.9 644.6 856 648.9 853.8 648 849.4 650 846.4 648.8 845.1 640.4 846;625.6 861 624 862.4 625 864.4 624.1 868.8 625.4 870 629.8 869.9 631 867.6 630.9 862.2 629.6 861;640.6 864 637.1 866.2 637 869.6 638.4 871 642.8 871.1 645.9 874.2 644.9 879.8 640 882.4 640.1 884.8 641.2 885.9 643.6 886 647.9 882.8 649.1 879.2 650.9 877.8 651 868.4 652 866.4 647.6 864;1138.6 873 1136.1 875.2 1136 878.6 1134.6 880 1119.4 880 1118.6 881 1112.4 881 1111.6 880 1088.4 880 1085.6 882 1079.4 882 1077.4 880 1075.9 882.8 1073.2 884.1 1071.9 886.8 1068.8 888.9 1064.4 889 1063.6 890 1062.2 889.1 1061.8 890.9 1056.2 892.1 1054.6 894 1052.6 893 1051.2 893.9 1050.4 892 1048.1 893.2 1046.8 895.9 1041.2 897.1 1040 898.4 1040 910.6 1042.8 912.1 1044 914.6 1041.1 916.2 1041 920.6 1044 925.4 1044 930.6 1045 931.4 1046.1 938.8 1048 940.4 1048.1 945.8 1050.6 947 1051.4 946 1054.8 945.9 1056.4 944 1075.6 944 1076.4 943 1082.8 941.9 1084.2 940.1 1087.8 939.9 1090.4 938 1092.8 938.1 1094.8 939.9 1097.2 936.1 1103.6 936 1108.2 932.1 1110.8 931.9 1112 930.6 1111.9 929.2 1110 927.6 1111.1 925.2 1113.2 923.1 1114.8 922.9 1118.2 919.1 1121.8 917.9 1123.9 915.8 1124 913.4 1125.2 912.1 1138.6 912 1143.4 906 1146.8 906.1 1148.4 908 1155.6 906 1157.2 907.9 1158.6 908 1160.1 905.2 1162.6 904 1165.2 906.9 1166.6 906 1167.4 907 1170.6 907 1171.9 905.8 1172 901.4 1173.2 900.1 1174.8 900.1 1176.2 901.9 1178.8 901.9 1181.9 898.8 1183 894.4 1180.1 890.8 1179.9 885.2 1177.2 883.9 1175.8 881.1 1170.4 882 1169.6 881 1164.4 881 1156.6 877 1154.6 878 1153.6 877 1148.4 877;633.6 876 633 880.6 631.8 881.9 628.1 881.2 629.2 883.9 633.6 884 635.9 881.8 635.9 877.2;976.6 884 973.6 887 972.6 886 968.4 886 967.6 885 954.4 885 952.8 886.9 948.2 888.1 946.8 889.9 945 890.4 946.8 891.1 948 893.4 948 897.6 950 902.4 949.1 907.8 950.8 908.1 952.1 910.8 956 913.4 954 917.4 956 921.4 956 928.6 952 929.6 954.2 931.9 956.6 931 957.9 932.2 957.9 935.8 956 937.6 960.9 941.2 961 945.6 962 946.4 961.1 950.8 962.8 951.1 964.2 952.9 966.6 953 969.2 950.1 973.2 948.1 978.6 948 981.4 951 995.6 950 998.6 952 1001.4 948 1003.8 948.1 1005.2 950.9 1007.6 951 1009.2 947.1 1015.6 947 1016.4 948 1022.8 948.1 1026.4 951 1034.8 950.9 1036 949.6 1036.1 945.2 1038.9 943.8 1039 941.4 1034.1 937.8 1035.2 936.1 1037 935.6 1037 933.4 1035.8 932.1 1034.4 933 1033.6 932 1029.2 931.9 1028 930.6 1028.1 929.2 1031 926.6 1031 923.4 1029 919.6 1030.9 917.8 1031 916.4 1025.4 916 1024 914.6 1024.1 913.2 1027.9 908.8 1027.9 906.2 1026.2 905.9 1022.8 901.1 1019.4 901 1018.6 900 1001.4 901 1000.6 900 996.2 899.9 994.8 898.1 988.2 895.9 987 894.6 987.9 893.2 985.8 892.1 984.6 894 981.2 892.9 978 888.6 978.9 884.2;1129.6 928 1129 930.6 1129.9 931.8 1125.2 934.1 1125.2 935.9 1135.9 933.8 1134.8 928.1 1132.4 928 1131.4 929;1507.6 939 1504.1 943.2 1504 945.6 1505.2 946.9 1509.6 948 1511 946.6 1510 945.6 1511 944.6 1511 939.4;655.6 944 654 945.4 654 957.6 655.4 959 658.6 959 660 957.6 660 946.4;1585.4 946 1586.4 947 1590.8 946.1 1592 951.6 1588 957.4 1589.9 960.8 1587.6 962 1582.4 962 1580.8 960.1 1577.2 959.9 1576 957.4 1577.2 955.1 1578.9 954.8 1578.2 953.1 1583.9 949.8;1537.4 948 1539.8 948.1 1541 949.4 1540.9 958.8 1539.6 960 1537.2 959.1 1535.1 960.2 1533.8 962.9 1529.2 963.9 1526 958.6 1526.1 952.2 1528.4 950 1531.2 951.9 1533.8 951.9 1535.9 950.8;680.6 949 678.8 951.9 670.4 952 669.1 953.2 669 971.6 672 973.4 672 975.6 670.8 976.9 663.2 976.9 662 975.6 662.9 973.2 660.1 970.8 658.8 968.1 653.4 968 649 970.4 651.9 973.2 651.9 975.8 650.6 977 645.4 977 644.1 978.2 645.1 982.8 649 986.4 648.9 990.8 647.8 991.9 645.2 992.1 644 993.6 645.2 994.9 648.6 995 649.9 996.2 650 1008.6 648.6 1010 645.2 1010.1 644.1 1011.2 644 1013.6 649.2 1017.9 658.6 1020 660.1 1017.2 662.6 1016 664.9 1017.2 665.2 1018.9 666.6 1018 668.4 1020 674.6 1020 678.2 1015.1 686.8 1014.9 689.9 1009.8 687 1005.6 687 997.4 686 996.6 686 990.4 687 989.4 684.1 986.8 684 982.4 683 981.6 684 978.4 681 974.6 681 972.4 682 971.6 683 951.4 681.9 949.2;1569.4 959 1572.6 959 1574 960.4 1574 962.6 1573 963.4 1574 966.6 1571.6 968 1568.2 967.9 1566 965.6 1566.1 962.2;629.6 961 628.1 962.2 628.1 964.8 629.2 966.9 630.8 966.1 633 969.4 632 970.4 633 971.4 633 974.6 631 976.4 631 983.6 632.6 985 635 982.6 636.1 973.2 639 970.4 634.1 966.8 634.9 962.2 630.4 962;887.6 1016 881.6 1022 879.2 1021.9 877.6 1020 875.6 1021 867.4 1020 864.8 1021.9 862.2 1022.1 860 1026.4 859.9 1030.8 856.1 1033.2 856 1038.6 854.1 1041.2 854.1 1043.8 857.1 1049.8 861.2 1053.9 863.6 1054 864.9 1055.2 866 1057.4 865 1058.6 866.2 1059.9 874.6 1056 877.2 1059.9 883.8 1060.1 886.2 1063.9 888.4 1062 893.6 1063 895.9 1060.8 896.1 1057.2 902.9 1052.8 903.9 1034.2 902.6 1033 896.4 1033 895.1 1031.8 894.9 1029.2 890 1024.6 890 1021.4 891.9 1019.8 891.9 1017.2 890.6 1016;691.6 1025 687.8 1029.9 683.4 1029 680.1 1031.2 680 1039.6 682 1042.6 679.1 1045.2 679 1047.6 682 1050.4 681.1 1055.8 682.8 1056.1 684.9 1058.2 685.1 1062.8 690.2 1068.9 691.8 1069.1 694.2 1071.9 698.8 1072.1 701.2 1074.9 702.8 1075.1 703.9 1076.2 704.1 1078.8 706.8 1080.1 709.2 1083.9 711.8 1084.1 719.9 1092.2 723.1 1100.8 724.9 1101.2 724.1 1102.8 726.8 1103.9 731.9 1100.8 731 1098.4 731.9 1097.8 732.1 1095.2 735.9 1092.8 736 1089.4 737.9 1086.8 738.9 1081.2 732.1 1078.8 732.1 1077.2 734 1075.6 732.8 1073.1 730.6 1072 725.2 1071.9 721.8 1069.1 716.1 1066.8 715.9 1063.2 712 1059.6 711.9 1054.2 709.8 1052.1 705.2 1051.9 703.9 1049.2 701.2 1047.9 696.1 1042.8 696 1039.4 695 1038.6 695 1029.4 695.9 1028.8 696 1026.4 694.6 1025;455.6 1104 453.2 1105.1 449 1109.6 450.9 1111.2 452.1 1114.8 455.9 1117.2 455.9 1122.8 452.1 1125.2 451.8 1127.9 450.2 1128.1 448.8 1129.9 446.2 1130.1 444 1132.4 444.1 1134.8 446.8 1136.1 451.9 1141.2 452.1 1146.8 455.9 1149.2 456 1156.6 457 1158.6 455.1 1161.8 457.2 1163.9 459.6 1164 462.2 1160.1 464 1161.4 460.9 1166.8 457 1170.4 457 1186.6 456.1 1187.2 456 1189.6 457.9 1191.2 458 1193.6 453.1 1203.2 453 1207.6 454.4 1209 458.6 1209 460.2 1207.1 462.8 1207.1 465 1210.4 465.1 1222.8 471.9 1225.2 472 1231.6 469 1233.4 470 1237.6 469 1238.4 468 1244.6 471.1 1252.8 473.9 1256.2 473.1 1258.8 476.9 1261.2 477.1 1262.8 480.9 1266.2 481.4 1268 482.9 1267.8 485.1 1263.2 488.2 1260.1 490.6 1259 494 1261.4 492.9 1269.8 490.8 1272.9 489 1272.4 490 1276.6 488 1279.4 487.9 1285.8 486.6 1287 480 1286.4 481 1297.6 482 1298.4 482 1306.6 486.2 1313.9 487.8 1313.9 489.4 1312 491.9 1313.2 491 1317.6 495.9 1323.2 496.1 1327.8 500.9 1329.2 500.1 1330.8 503.9 1333.2 504 1337.6 506.2 1339.9 514.4 1344 522.6 1344 524 1342.6 524 1339.4 522.1 1336.2 527.6 1336 534.6 1343 537.2 1340.1 541.8 1339.9 543.9 1337.8 544.1 1336.2 551.2 1329.1 552.8 1328.9 554.9 1326.8 555.1 1321.2 558.2 1318.1 560.6 1319 567.9 1314.8 566.9 1312.2 565.2 1311.9 563.1 1309.8 563 1307.4 561.8 1306.1 556.1 1303.8 556 1301.4 560.1 1293.2 564.2 1290.1 566.8 1290.9 567.9 1289.8 568.1 1287.2 570.8 1285.9 575.9 1280.8 576 1277.4 578 1273.4 576.8 1271.1 575.1 1270.8 573.8 1268.1 572.2 1268.1 571.9 1270.8 570 1273.4 569.9 1276.8 567.1 1280.2 565.9 1283.8 563.6 1286 562.6 1285 560.2 1285.1 558.8 1287.9 553.2 1288.1 552 1289.6 553.9 1293.8 553.1 1293.8 552.8 1292.1 551.4 1292 549.8 1293.9 546.2 1294.1 545.1 1295.2 544.9 1297.8 542.8 1299.9 537.2 1299.9 535.9 1297.2 532.1 1294.8 532.1 1291.2 535 1288.6 536 1279.4 533.8 1277.1 532.4 1277 533 1278.6 531.8 1279.9 528.2 1279.9 527 1278.6 527 1274.4 528 1273.6 528.1 1269.2 531 1266.6 531.1 1257.2 535.9 1253.8 536 1249.4 532.1 1246.8 531.9 1244.2 530 1241.4 532.1 1237.2 535.9 1233.8 537.1 1227.2 538.8 1226.9 539.2 1225.1 542.9 1223.8 542 1222.6 542 1218.4 544 1214.6 544.1 1209.2 546 1206.6 544 1202.4 547.9 1201.2 546.6 1200 545.6 1201 542.2 1200.9 542.6 1199 537.2 1199.9 536 1198.6 535.9 1191.2 533 1188.6 533.1 1187.2 534.8 1186.9 535.9 1185.2 534.6 1184 532.4 1185 531.8 1184.1 529.2 1183.9 527.9 1181.2 525.2 1179.9 522.8 1176.1 521.2 1176.1 519.9 1178.8 516.8 1180.9 510.4 1181 499.1 1170.8 499.1 1168.2 501 1166.4 498.1 1161.8 497.9 1157.2 494.1 1151.8 494.9 1148.2 493.4 1149 492 1147.6 491 1137.4 490 1136.6 490.9 1132.2 488.1 1130.8 488 1128.4 487 1127.6 487.1 1124.2 488.9 1122.2 487.8 1121.1 485.2 1120.9 483.8 1119.1 477.6 1116 465.2 1115.9 460.9 1107.2 457.8 1104.1;721.6 1117 720 1119.4 719.9 1122.8 712.1 1128.2 710.9 1132.8 707.8 1135.9 701.2 1138.1 698.8 1139.9 693.2 1141.1 688 1147.4 688 1158.6 692 1161.4 691.9 1162.8 690.1 1164.2 690.1 1166.8 693.2 1170.9 694.8 1171.1 696.9 1173.2 697.2 1174.9 698.9 1174.2 699.1 1175.8 704 1181.4 705 1192.6 702.8 1195.9 700 1197.4 700.1 1198.8 702 1200.4 702 1205.6 701.1 1206.8 703.9 1209.2 704.1 1210.8 706.8 1212.1 710.2 1215.9 714.8 1216.1 717.2 1222.9 731.6 1224 732.4 1225 734.8 1224.1 736 1225.4 735 1226.4 735.1 1228.8 736.9 1230.2 737.1 1233.8 739.2 1235.9 743.6 1234 747.4 1236 750.8 1236.1 756.9 1241.2 756.2 1242.9 759.8 1242.1 763.2 1246.9 775.8 1248.1 780.9 1253.2 780.4 1255 782.4 1254 788.6 1255 788.1 1253.2 790.6 1252 792 1253.4 791.1 1254.8 792.2 1255.9 794.8 1256.1 797.2 1259.9 798.8 1259.9 801.2 1256.1 805.8 1257.1 809.9 1263.2 810.1 1266.8 811.4 1268 814.8 1268.1 816 1269.4 815.9 1270.8 813 1273.4 813 1276.6 814 1277.4 813 1283.6 815.9 1285.2 816 1290.6 812.1 1293.2 812.1 1298.8 816.2 1301.9 818.6 1302 821.4 1300 834.8 1297.9 836 1296.6 836 1285.4 838.8 1283.9 840 1281.4 836.1 1278.8 836 1276.4 834 1272.6 834.9 1268.2 833.4 1269 832.1 1267.8 831 1265.6 832 1264.6 831.9 1262.2 829.2 1260.9 828.9 1259.2 823.1 1253.8 824 1249.4 820.8 1246.1 815.4 1245 814.6 1244 809.2 1243.9 804.1 1238.8 803.9 1237.2 801.2 1235.9 799.9 1233.2 797.2 1231.9 795.9 1229.2 793.2 1227.9 791.9 1225.2 788.1 1222.8 787.8 1221.1 785.2 1221.1 782.6 1224 777.2 1224.1 774.6 1228 757.4 1228 756.1 1226.8 756 1223.4 754.8 1222.1 752.2 1221.9 750.6 1220 745.2 1219.9 742.8 1217.1 741.2 1216.9 737.1 1212.8 733.8 1205.1 730.2 1205.1 727.8 1207.9 725.4 1208 716.1 1202.8 714 1198.6 714.1 1196.2 715.9 1194.8 715.9 1193.2 714.6 1192 713.2 1192.9 712 1191.6 712 1185.4 714.2 1183.1 716.4 1182 718.8 1182.1 720.4 1184 722.6 1184 723.4 1183 726.6 1183 727.4 1184 735.8 1183.1 738 1185.4 736.9 1190.8 733.4 1189 732.9 1190.8 730 1192.4 730.1 1194.8 731.8 1195.1 734.6 1198 735.9 1196.8 736 1193.4 737.2 1192.1 740.8 1191.9 744.2 1187.1 748.8 1184.9 752 1181.6 752 1174.4 750.8 1173.1 731.4 1173 730.6 1172 729.2 1172.1 728 1174.6 731.9 1177.2 730.8 1179.9 721.2 1180.9 719 1178.6 719 1174.4 719.9 1173.2 718.8 1172.1 716.2 1171.9 712.1 1167.8 712 1161.4 714.9 1158.8 716.1 1153.2 717.4 1152 720.6 1152 722.1 1154.8 723.6 1155 725.2 1152.1 728.8 1151.9 733.2 1147.1 734.8 1147.9 736 1145.6 735 1144.6 736 1143.6 735 1142.6 735.1 1139.2 737.2 1136.1 740 1134.6 739.9 1129.2 737.2 1127.9 735.9 1125.2 732.1 1122.8 731.9 1119.2 729.8 1117.1;382.6 1124 381 1125.4 383 1130.4 382 1131.6 384.6 1133 387 1128.6 387 1125.4 385.6 1124;1264.6 1125 1261 1129.4 1261 1134.6 1262.4 1136 1264.9 1134.8 1265 1130.4 1267 1128.6 1265.9 1125.2;1250.6 1128 1249.1 1129.2 1248 1134.6 1248.9 1135.2 1249.1 1137.8 1251.6 1140 1252 1129.4;1398.6 1139 1397 1140.4 1398.4 1143 1411 1142.6 1410.6 1141 1401.4 1141;1243.6 1140 1241.1 1143.2 1240 1148.6 1246.6 1152 1247 1149.4 1246 1148.4 1247 1147.6 1247 1143.4 1245.9 1141.2;905.6 1202 905.1 1206.8 907.2 1208.9 910.8 1209.9 909.9 1205.2;1426.6 1211 1423.6 1214 1419.4 1214 1417.2 1212.1 1416 1213.4 1415.9 1218.8 1414.6 1220 1411.4 1220 1410.6 1221 1409.4 1220 1408.1 1221.2 1408.1 1222.8 1412 1225.4 1411.9 1227.8 1408 1231.4 1408 1246.6 1409 1247.4 1409 1251.6 1412.8 1251.9 1415.8 1249.1 1418 1251.4 1416.1 1254.8 1417.2 1255.9 1419.6 1256 1420.1 1252.2 1422.2 1250.1 1425.6 1250 1426.6 1251 1429.2 1248.1 1430.6 1248 1432 1250.6 1429.1 1254.8 1434.6 1255 1434.2 1253.1 1436.8 1253.1 1436 1256.6 1437.1 1258.8 1438.2 1259.9 1440.6 1260 1450.9 1254.8 1451 1244.4 1451.9 1243.8 1452.1 1241.2 1454.9 1238.8 1455 1236.4 1453.2 1235.9 1450.1 1232.8 1450 1229.4 1448 1226.6 1448 1218.4 1445.8 1216.1 1441.2 1215.9 1438.6 1212 1430.4 1212 1429.4 1213;540.6 1228 540 1229.6 541.2 1230.9 543.8 1231.1 547.2 1235.9 549.9 1235.8 548.9 1232.2 544.8 1228.1;545.6 1262 544 1263.4 544 1265.6 545.2 1266.9 547.8 1266.9 549.4 1264 550.8 1264.1 552.2 1265.9 553.9 1265.8 554 1263.4 552.8 1262.1;1629.4 1264 1630.8 1264.1 1633.4 1267 1635.8 1265.1 1638.4 1268 1640.8 1267.9 1642.4 1266 1644.8 1266.1 1647.9 1268.2 1648.1 1270.8 1650.8 1272.1 1653.4 1276 1658.8 1275.9 1661.4 1272 1665.8 1272.9 1667 1271.6 1666 1267.4 1667.2 1266.1 1670.6 1266 1672.2 1267.9 1674.6 1268 1676.2 1266.1 1678.6 1266 1683.2 1271.9 1692.6 1271 1702.2 1278.9 1712.8 1281.1 1717.9 1285.2 1719.9 1289.2 1720 1298.6 1717.1 1302.2 1717 1304.6 1718.2 1305.9 1722.8 1307.1 1724 1310.6 1720.6 1314 1712 1313.4 1712.2 1317.9 1714.6 1318 1716.2 1316.1 1718.6 1316 1722 1319.4 1722 1323.6 1721 1324.4 1721.9 1327.8 1720.6 1329 1717 1329.4 1717 1353.6 1716 1354.4 1716 1357.6 1719.9 1361.2 1720 1366.6 1718.8 1367.9 1716.2 1368.1 1716 1370.6 1720.4 1376 1731.8 1375.1 1733.9 1377.2 1734 1381.6 1729.8 1384.9 1720.2 1387.1 1718.8 1388.9 1713.2 1389.1 1708.6 1393 1701.2 1391.9 1697.6 1388 1694.4 1388 1693.1 1389.2 1692 1391.4 1693 1393.4 1693 1400.6 1692 1401.6 1693.2 1402.9 1697.2 1400.1 1700.6 1400 1701.4 1399 1706.6 1399 1709 1401.4 1707.9 1406.8 1702.8 1411.9 1700.1 1413.2 1699.9 1414.8 1697.1 1417.2 1697 1420.6 1695.8 1421.9 1690.4 1421 1688.8 1422.9 1685.4 1424 1682.8 1420.1 1680.4 1420 1679.1 1418.8 1680 1417.6 1680 1413.4 1681.2 1412.1 1688.6 1412 1690 1410.6 1689.9 1404.2 1685.2 1402.9 1683.8 1400.1 1675.2 1400.9 1672.1 1398.8 1669.6 1394 1668 1395.4 1669 1399.6 1667.8 1400.9 1663.4 1400 1661.4 1401 1660.1 1399.8 1660 1396.4 1662 1393.6 1662 1388.4 1658.8 1384.1 1656.1 1382.8 1655.8 1374.1 1651.2 1374.1 1647.8 1377.9 1644.4 1378 1641 1375.6 1642.9 1373.8 1642.8 1372.1 1635.1 1368.8 1635.1 1364.2 1637.2 1362.1 1641.6 1362 1643.9 1364.2 1644.1 1368.8 1646.8 1369.9 1648 1368.6 1648.1 1364.2 1649.9 1362.8 1651.1 1359.2 1652.2 1358.1 1654.8 1357.9 1656 1355.4 1651.1 1349.8 1651 1347.4 1650 1346.6 1651 1345.4 1649.6 1344 1648 1345.4 1647.9 1354.8 1646.6 1356 1640.4 1356 1639.1 1354.8 1638.9 1350.2 1634.1 1345.8 1634.1 1342.2 1636.4 1339 1644.6 1340 1646 1338.6 1645.9 1337.2 1640.1 1331.8 1639 1329.6 1639.9 1328.2 1638 1326.6 1639.1 1321.2 1640.9 1319.8 1640.9 1318.2 1638.8 1316.1 1635.2 1314.9 1633.8 1313.1 1627.2 1310.9 1618 1300.6 1618 1293.4 1616 1290.6 1615 1281.4 1618.4 1277 1621.4 1280 1623.9 1278.8 1623.1 1277.2 1629.9 1270.8 1629.9 1268.2 1628 1266.6;1384.4 1271 1388.9 1273.2 1389 1275.6 1390 1276.4 1390 1281.6 1389 1282.6 1392 1285.4 1390.6 1288 1389.2 1287.9 1387.6 1286 1384.2 1285.9 1382.6 1284 1379.4 1284 1378.6 1285 1377.4 1284 1376.6 1286 1375.6 1285 1374.4 1286 1373.8 1285.1 1371.2 1284.9 1368.1 1282.8 1366.6 1279 1365.2 1279.1 1363.6 1281 1359.4 1281 1358 1279.6 1358 1276.4 1359 1275.6 1358 1274.4 1360.4 1272 1363.8 1272.1 1365.9 1274.2 1366.1 1276.8 1367.6 1277 1369.2 1274.1 1378.6 1274;950.6 1272 949 1273.4 949.8 1274.9 947.4 1275 946.4 1274 945 1275.4 946 1282.6 947.4 1284 949.8 1283.9 952 1280.6 952 1277.4 951 1276.6 952 1273.4;833.6 1309 828.1 1311.2 828 1314.6 826.8 1315.9 825.2 1315.9 823.8 1313.1 820.4 1313 815.2 1315.1 812.1 1318.2 812 1326.6 808.1 1331.2 808 1335.6 806.1 1337.2 805.9 1340.8 802.8 1344.9 801.1 1345.2 802 1346.6 800.1 1348.2 799.9 1350.8 795.1 1355.2 794 1360.6 793 1361.4 792.9 1365.8 788.1 1371.2 788.9 1378.8 787.6 1380 784.2 1380.1 783 1381.6 785.2 1383.9 787.8 1384.1 789.1 1386.8 791.9 1389.2 792 1396.6 793 1397.4 793.1 1400.8 795.9 1404.2 796.1 1405.8 798.2 1407.9 799.8 1408.1 803.2 1411.9 806.6 1412 807.9 1413.2 806.8 1415.9 805.2 1415.1 798.1 1421.2 799.1 1424.8 802.2 1427.9 806.6 1428 814.8 1432.1 816.1 1434.8 818.8 1436.1 822.4 1441 824 1439.6 823.1 1438.2 825.2 1436.1 829.8 1434.9 833.2 1432.1 836.8 1431.9 841.2 1428.1 845.8 1428.9 846.1 1425.2 849.2 1420.1 854.8 1420.1 857.4 1424 862.8 1422.9 864 1420.6 862.8 1418.1 851.4 1416 850.1 1414.8 851.2 1412.1 853.8 1411.9 857.2 1408.1 861.6 1408 863.4 1406 866.4 1408 868.4 1406 872.6 1406 873.4 1407 877.8 1407.1 880.9 1409.2 881 1411.6 882 1412.4 881 1413.4 881.1 1416.8 886 1419.4 885.9 1422.8 883 1425.4 883.1 1426.8 885.9 1429.8 882.6 1434 878.2 1432.1 877 1433.4 878 1434.6 876.9 1436.8 875.6 1438 874.6 1437 872.2 1437.1 871.9 1438.8 869.1 1440.2 869 1442.6 870.4 1444 874.6 1443 875.2 1443.9 877.8 1444.1 878.4 1448 880 1446.6 879.1 1444.2 881.4 1442 884.8 1442.1 888.9 1445.2 889 1451.6 890 1452.4 889.1 1459.8 891.9 1461.2 892.1 1463.8 895.9 1468.2 897.1 1474.8 900 1477.4 899.9 1478.8 896 1483.4 896 1493.6 899.9 1497.2 900 1502.6 902 1505.4 902 1509.6 900 1512.4 902 1518.6 899.6 1521 890.2 1520.1 888 1522.4 888 1527.6 889.9 1529.2 889.4 1531 891.8 1530.9 892.4 1529 895.4 1532 902.6 1531 904 1529.6 904.1 1521.2 908.8 1518.9 912 1515.6 910.1 1513.8 910 1511.4 912 1509.6 911 1508.6 911 1505.4 912 1504.6 912.1 1501.2 913.4 1500 918.8 1500.1 920 1501.4 921.1 1510.8 922.8 1510.9 924 1508.6 924 1504.4 925.9 1502.8 926.1 1501.2 937.9 1493.8 940 1489.6 940 1485.4 930.2 1485.1 929 1486.4 930 1488.4 929 1489.4 929 1492.6 926.6 1496 923.2 1494.9 922.8 1493.1 921.2 1493.9 918.1 1490.8 918.9 1489.2 917.2 1488.9 916.1 1486.8 916.1 1485.2 920 1481.4 916.1 1478.8 916 1473.4 917.4 1472 920.8 1471.9 921 1468.4 917.1 1464.8 914.8 1460.1 912.4 1460 911.1 1458.8 912 1451.4 910 1449.4 911.2 1448.1 914.6 1448 915.9 1446.8 917 1441.4 915.2 1441.1 912.6 1443 910.1 1442.8 912 1437.4 908.1 1434.8 907.9 1432.2 906 1430.6 907.9 1417.2 906.6 1416 901.4 1416 900 1414.6 900.1 1413.2 903 1411.6 902.9 1409.2 900 1406.6 900.1 1401.2 901.2 1400.1 906.8 1398.9 908 1397.6 906.8 1396.1 901.2 1395.9 894.8 1390.1 886.4 1389 885.6 1388 869.4 1389 867.1 1386.8 867.9 1385.2 866.4 1385 865.6 1387 863.6 1386 858.2 1386.1 855.8 1387.9 853.2 1388.1 850.8 1391.9 847.2 1392.1 843.1 1396.2 842.9 1397.8 841.1 1399.2 840.9 1401.8 837.6 1405 834.2 1404.9 832.8 1403.1 829.2 1401.9 828.8 1400.1 826.4 1400 825.6 1399 821.4 1400 820.1 1398.8 820.1 1397.2 822.9 1395.8 823 1393.4 820 1390.6 820 1369.4 822.9 1367.8 824.2 1365.1 832 1362.6 827 1356.6 827.1 1353.2 830 1349.6 828.1 1345.2 830.6 1344 832.2 1345.9 834.6 1346 837.2 1343.1 842.8 1341.9 848 1338.6 846.8 1337.1 843.4 1337 842 1335.6 842.1 1330.2 844.2 1328.1 846.8 1327.9 846.9 1326.2 840.1 1322.8 840 1319.4 839 1318.6 840 1314.4 838.1 1312.8 837.9 1309.2;1621.4 1316 1626.4 1318 1630.8 1316.1 1633 1319.4 1632.9 1322.8 1630.6 1325 1625.2 1324.9 1624.1 1323.8 1623.9 1321.2 1620.1 1318.8;1121.6 1321 1116.1 1325.2 1118 1328.4 1118 1332.6 1116 1334.6 1118.8 1336.1 1120.1 1338.8 1124.9 1342.2 1124.2 1346.9 1126.9 1346.8 1126 1345.6 1126.6 1344 1128.2 1346.9 1134.8 1348.1 1137.4 1351 1140.6 1351 1147.2 1345.1 1148.8 1344.9 1154.9 1337.8 1155 1330.4 1152.1 1327.8 1150.8 1324.1 1148.2 1324.1 1142.6 1329 1133.4 1329 1128.1 1326.8 1125.8 1321.1;169.6 1325 166.8 1327.9 164.6 1329 162.4 1328 159.6 1330 152.4 1330 149.6 1328 146.2 1328.1 144 1330.4 144 1340.6 143.1 1342.8 144.4 1344 149.6 1344 150.6 1345 154.2 1341.1 155.6 1341 161.4 1348 164.4 1346 174.8 1346.9 178.9 1342.8 180.2 1340.1 185.8 1338.9 187.9 1336.8 188 1330.4 186.8 1329.1 183.4 1329 179.2 1326.9 177.6 1325;1625.4 1332 1630.6 1332 1631.9 1333.2 1633 1336.6 1629.8 1340.9 1626.2 1340.9 1624.1 1338.8 1624 1333.4;1293.6 1356 1292 1358.4 1292.4 1374 1293.9 1373.8 1295 1368.4 1296 1367.6 1295 1356.4;713.6 1364 710.8 1367.9 708.1 1369.2 708.1 1374.8 709.4 1376 723.8 1375.9 724 1372.4 725 1371.6 723.9 1365.2 722.6 1364;1240.6 1372 1236.8 1375.9 1234.1 1377.2 1234.1 1378.8 1239.2 1384.9 1243.4 1387 1245.8 1386.9 1247 1384.6 1246.9 1381.2 1244.1 1378.8 1243.9 1373.2;1648.4 1379 1652.9 1380.2 1652 1383.6 1654 1386.6 1651.8 1388.9 1649.2 1389.1 1648.1 1391.8 1649.8 1391.9 1651.4 1390 1654.8 1390.1 1657 1392.4 1655.8 1397.9 1654.6 1397 1650.2 1397.9 1648.1 1395.8 1647.9 1392.2 1644.1 1390.8 1644.1 1389.2 1646 1387.6 1646.1 1381.2;1176.6 1380 1168.1 1387.2 1168 1390.6 1166.8 1391.9 1163.2 1392.1 1160.8 1394.9 1155.6 1397 1149.4 1397 1147.2 1395.1 1146.9 1396.8 1144.1 1399.2 1143.9 1402.8 1138.8 1407.9 1136.1 1409.2 1136.1 1417.8 1138.4 1420 1139.9 1418.8 1140 1411.4 1141.2 1410.1 1150.8 1409.9 1152 1408.6 1152.1 1404.2 1154.2 1402.1 1158.6 1402 1162.8 1400.1 1164 1401.4 1163.9 1403.8 1160.1 1406.8 1161.4 1408 1166.8 1406.9 1174.9 1398.8 1176.1 1393.2 1178.9 1389.8 1179.1 1388.2 1183.9 1384.8 1184 1382.4 1182.8 1381.1;1106.6 1388 1105 1389.4 1105 1394.6 1106 1395.6 1104 1399.4 1104 1403.6 1106.8 1404.1 1109.2 1406.9 1111.8 1406.9 1113.2 1404.1 1117.8 1403.9 1125.9 1395.8 1125.9 1393.2 1124.4 1393 1122.8 1395.9 1120.4 1396 1119.6 1397 1112.2 1396.9 1109.1 1393.8 1107.9 1389.2;1270.6 1392 1269.1 1393.2 1269 1395.6 1268 1396.4 1269 1397.6 1268.1 1398.8 1272.8 1398.1 1275.9 1401.2 1276 1405.6 1278.2 1407.9 1279.8 1408.1 1284.2 1411.9 1286.8 1411.9 1288 1410.6 1287.9 1406.2 1285.2 1404.9 1280.8 1399.1 1279.2 1398.9 1277.6 1397 1274.2 1396.9;1095.6 1396 1093 1399.4 1093 1405.6 1094.2 1406.9 1097.6 1407 1098.6 1408 1100 1406.6 1100 1399.4;1323.6 1404 1322.1 1405.2 1322 1406.6 1323.9 1408.2 1324.1 1410.8 1325.6 1411 1327 1405.4 1325.8 1404.1;1155.6 1412 1153 1413.4 1153 1415.6 1154 1416.4 1153.1 1419.8 1155.4 1421 1158.8 1420.9 1160 1419.6 1159.9 1413.2 1158.6 1412;1170.6 1422 1167.8 1423.9 1165.2 1424.1 1164 1425.6 1165.4 1427 1166.4 1426 1170.6 1426 1172.9 1427.2 1172 1428.4 1172 1432.6 1174 1435.6 1172.8 1436.9 1169.2 1437.1 1166.6 1440 1161.4 1440 1158.6 1438 1157.2 1438.9 1156 1436.6 1156 1433.4 1157 1432.4 1155.6 1431 1153.2 1431.1 1150.8 1433.9 1148.1 1435.2 1148 1437.6 1149.2 1438.9 1154.6 1439 1156.9 1441.2 1157 1445.6 1158.2 1446.9 1159.8 1446.9 1161.4 1444 1164.8 1444.1 1166.6 1446 1168.2 1442.1 1171.8 1442.9 1171.1 1441.2 1173.2 1439.1 1174.8 1438.9 1185.2 1428.1 1187.9 1426.8 1188 1423.4 1186.6 1422 1179.4 1422 1178.6 1423 1172.4 1423;1055.6 1424 1054.8 1425.9 1053.4 1425 1051.1 1427.2 1051 1430.6 1052.2 1431.9 1055.8 1431.9 1057.4 1430 1062.6 1430 1064.4 1432 1066.9 1430.8 1065.8 1429.1 1061.2 1427.9 1058.8 1424.1 1056.4 1425;1251.6 1428 1248 1432.6 1253.2 1437.9 1258.8 1440.1 1260.4 1443 1265.6 1443 1266.6 1444 1267.9 1442.8 1267.6 1442 1264.2 1441.9 1264.9 1438.2 1261.8 1435.1 1260.2 1434.9 1254.8 1429.1;1221.6 1429 1216.1 1433.2 1214.8 1435.9 1212.2 1436.1 1210.8 1437.9 1206.4 1437 1204.4 1438 1202.4 1437 1199.8 1439.9 1190.4 1440 1188.1 1441.8 1189.4 1443 1202.6 1443 1203.4 1444 1209.6 1442 1211.2 1443.9 1212.6 1444 1213.4 1443 1216.8 1442.9 1217.6 1441 1221.4 1444 1233.8 1443.9 1235 1442.6 1233.8 1437.1 1230.2 1437.1 1226.6 1440 1221.4 1439 1220.1 1437.8 1220.1 1436.2 1224 1432.6 1223.9 1430.2;917.6 1432 916 1433.4 917 1434.4 916 1435.4 916.1 1437.8 918.2 1440.9 919.8 1441.1 922.8 1443.9 922.9 1438.2;1087.6 1432 1086.1 1433.2 1086 1434.6 1088 1437.4 1088.1 1441.8 1089.6 1442 1092 1437.6 1092 1433.4 1090.6 1432;1571.6 1432 1569 1435.4 1569 1440.6 1570.4 1442 1572.8 1441.9 1575 1439.6 1574.9 1436.2;1055.6 1436 1054 1437.4 1053.2 1443.9 1056.6 1444 1058.2 1442.1 1062.6 1442 1063.9 1440.8 1064 1438.4 1062.8 1437.1 1056.4 1437;1553.6 1440 1552 1441.4 1552 1445.6 1553.2 1447.9 1554.6 1448 1556 1445.6 1556 1442.4;1166.6 1447 1165 1450.6 1167.9 1453.2 1166.8 1455.9 1156.4 1456 1154.6 1458 1151.1 1457.2 1150.9 1461.8 1148 1462.4 1152 1464.4 1151.9 1466.8 1148.1 1470.2 1149.2 1471.9 1159.6 1473 1163.4 1476 1164.9 1474.8 1166.1 1468.2 1167.9 1466.2 1166.6 1465 1162.2 1465.1 1160 1467.4 1160.1 1468.8 1161.9 1469.8 1159.4 1470 1156.1 1468.8 1155 1464.4 1156.2 1463.1 1158.8 1462.9 1161.4 1460 1167.8 1460.9 1170.9 1457.8 1169.9 1452.2;1423.4 1450 1424.4 1451 1425.8 1450.1 1426.4 1452 1427.8 1450.1 1428.2 1452.9 1429.6 1452 1432.4 1454 1436.8 1453.9 1440.4 1450 1445.6 1450 1449.9 1453.2 1450 1455.6 1447.6 1458 1442.2 1458.1 1438.8 1463.9 1429.4 1464 1422.1 1456.8 1423 1452.4 1422 1451.4;1213.6 1452 1210.8 1455.9 1207.2 1456.1 1205.1 1458.2 1202.8 1463.9 1196.1 1467.2 1196.1 1469.8 1198.2 1471.9 1202.4 1470 1206.8 1471.9 1208 1470.6 1207 1468.4 1207.9 1467.8 1208.1 1465.2 1210.9 1462.8 1211 1460.4 1212.2 1459.1 1215.6 1459 1216.9 1460.2 1217.4 1468 1225.2 1460.1 1230.9 1459.8 1230.9 1458.2 1227.8 1456.1 1221.4 1456 1218.8 1452.1;1082.6 1456 1081.9 1458.8 1079.8 1460.9 1073.4 1462 1072 1463.4 1072.1 1465.8 1078.2 1470.9 1080 1470.6 1080.1 1465.2 1085.4 1462 1088.8 1462.1 1090.4 1464 1094.8 1463.1 1098.4 1468 1101.2 1464.1 1103.9 1463.8 1104 1461.4 1102.8 1460.1 1095.4 1461 1088.8 1457.1;1489.4 1460 1495.6 1460 1499.9 1462.2 1501 1466.6 1498.8 1471.9 1495.4 1472 1494.4 1473 1490.1 1469.8 1490 1464.4 1488 1462.6;1050.6 1460 1049.1 1461.2 1049.1 1462.8 1051.8 1464.1 1053 1466.4 1052 1467.4 1052 1476.6 1053.2 1477.9 1055.6 1478 1059.9 1474.8 1060 1469.4 1061.9 1466.8 1062 1464.4 1052.8 1460.1;1557.6 1460 1556.1 1461.8 1561.8 1466.9 1561.9 1461.2 1560.6 1460;1104 1464.4 1104.1 1467.8 1106.2 1469.9 1110.8 1470.1 1113.1 1474.8 1115.9 1477.2 1116.1 1478.8 1117.4 1480 1119.9 1479.8 1119.9 1476.2 1114.8 1470.1 1113.2 1469.9 1111.8 1468.1 1109.2 1467.9 1106.8 1464.1;1450.4 1466 1453.8 1466.1 1455.9 1468.2 1456 1471.6 1454.8 1473.9 1451.4 1473 1450.8 1473.9 1448.4 1474 1447.1 1472.8 1447.1 1469.2;1584.4 1468 1587.8 1468.1 1590 1470.4 1589.9 1473.8 1586.6 1478 1584.2 1477.9 1582 1474.6 1583.1 1469.2;1096.6 1472 1093 1474.4 1093.1 1475.8 1096 1477.4 1095.9 1478.8 1092.1 1482.2 1093.4 1484 1096.8 1483.9 1100 1480.6 1098 1476.6 1098.9 1472.2;1078.6 1480 1074.8 1483.9 1072.1 1485.2 1072.1 1486.8 1073.4 1488 1078.8 1488.1 1080.4 1491 1084.8 1489.9 1086.9 1487.2 1084.8 1485.1 1083.2 1484.9 1081.1 1482.8 1080.9 1481.2;1164.6 1481 1162.8 1483.9 1160.1 1485.2 1158.8 1487.9 1157.1 1488.2 1158 1492.6 1156 1494.4 1156.1 1497.8 1158.8 1499.1 1162.4 1504 1164.8 1503.9 1165.1 1502.2 1167.2 1500.1 1168.8 1499.9 1172 1495.6 1172 1493.4 1170.8 1492.1 1165.4 1492 1164.1 1490.8 1164.1 1488.2 1168 1485.6 1167.9 1483.2;1039.6 1487 1037.1 1489.2 1037.1 1490.8 1039.9 1493.2 1041.2 1495.9 1043.8 1495.9 1044.9 1493.2 1042.1 1490.8 1041.9 1487.2;1062.6 1508 1060.1 1510.2 1060.1 1511.8 1065.2 1518.9 1067.8 1518.9 1067.9 1516.2;1138.6 1508 1137.1 1509.8 1139.2 1511.9 1142.8 1512.1 1145.4 1515 1146.9 1514.8 1147 1512.4 1148.2 1511.1 1151 1510.6 1149.6 1508 1146.4 1508 1145.6 1509 1144.4 1508 1142.6 1510;1157.6 1508 1155.8 1509.9 1154.1 1510.2 1153.9 1512.8 1152.1 1514.2 1152.1 1515.8 1157.9 1521.2 1157 1522.6 1158.9 1523.2 1160.2 1527.9 1166.8 1527.9 1167.9 1526.2 1164 1523.6 1164.1 1520.2 1165.9 1518.2 1163.8 1516.1 1161.4 1516 1160.1 1514.8 1159.9 1509.2;1081.6 1509 1076.1 1514.2 1076 1522.6 1078.2 1525.9 1084.6 1527 1086 1525.4 1083 1522.6 1083 1516.4 1082 1515.6 1083 1512.4;1201.6 1509 1200.9 1511.8 1199.6 1513 1197.2 1512.1 1194.8 1515.9 1190.6 1514 1188.4 1514 1187.1 1515.2 1186 1517.6 1188.9 1520.2 1189.2 1523.9 1190.8 1523.9 1192.4 1522 1198.6 1522 1201.2 1520.1 1203.6 1520 1207.9 1517.8 1205.9 1513.2 1203.1 1510.8 1202.8 1509.1;935.6 1512 932 1514.4 933.4 1521 935.8 1520.9 939 1517.6 938.9 1512.2;1092.6 1512 1092 1514.6 1093 1515.6 1092.1 1516.2 1092 1518.6 1094 1522.6 1092.8 1524.9 1089.4 1524 1089 1525.6 1092.8 1526.1 1094 1529.4 1093.9 1531.8 1092 1533.4 1092.1 1535.8 1094.8 1535.1 1096.1 1537.8 1098.6 1539 1100 1537.6 1100 1523.4 1096.1 1518.8 1095.9 1515.2;1001.6 1516 1000 1517.6 1001.4 1519 1002.9 1518.2 1002.1 1522.8 1003.4 1524 1006.8 1524.1 1011.9 1529.2 1012 1535.6 1006.8 1539.9 1003.2 1540.1 1000.1 1543.2 1000.1 1545.8 1002.8 1547.1 1005 1550.6 1004 1551.4 1003.9 1554.8 1001.8 1556.9 997.4 1558 995 1555.6 995.9 1553.2 992.1 1550.8 992.1 1548.2 993.9 1546.8 994 1545.4 990 1541.6 990.1 1539.2 992 1537.6 991.9 1535.2 990.8 1533.1 989.1 1534.2 988 1536.4 988 1548.6 988.9 1549.2 989 1553.6 990 1554.4 989 1559.6 990.8 1559.1 994.2 1563.9 998.8 1564.1 1001.4 1569 1002.8 1568.9 1005.4 1566 1017.6 1568 1019.9 1565.2 1018.8 1563.1 1016.2 1562.9 1010.1 1557.8 1011 1552.4 1010 1550.4 1011 1549.4 1008.1 1546.8 1008.1 1545.2 1010.6 1544 1012.2 1545.9 1013.8 1545.9 1016 1541.6 1016.1 1537.2 1019.2 1535.1 1026.6 1536 1029.4 1538 1032.8 1536.9 1035 1532.6 1034 1528.4 1036 1526.6 1034 1522.4 1037 1519.4 1035.8 1517.1 1029.4 1516 1027.9 1518.8 1021.8 1524.9 1016.4 1526 1014.1 1523.8 1013.9 1521.2 1010.8 1518.1 1005.4 1518 1003.8 1516.1;1555.6 1516 1554 1517.6 1555.9 1519.2 1558.2 1525.9 1562.8 1523.9 1565.9 1519.8 1565.8 1518.1 1563.2 1517.9 1561.8 1516.1;1485.6 1517 1484.9 1521.8 1482.8 1523.9 1481.2 1524.1 1480 1526.6 1484.9 1530.2 1484.2 1531.9 1486.9 1533.2 1485.1 1534.2 1485.1 1535.8 1486.6 1535 1487.6 1536 1492 1533.6 1490.6 1532 1489.2 1532.9 1488 1530.6 1488.1 1529.2 1490.9 1526.8 1491 1523.4 1487.1 1518.8 1486.9 1517.2;1145.6 1520 1144 1521.6 1145.9 1523.2 1146.1 1527.8 1149.8 1527.9 1150.9 1521.2;1521.6 1526 1520 1527.4 1520.4 1536 1521.9 1535.8 1522 1531.4 1524 1528.6 1523.9 1527.2;1564.6 1529 1562.9 1532.8 1561.2 1532.1 1561 1533.6 1562.9 1534.2 1563.1 1536.8 1565.2 1538.9 1566.6 1539 1568 1537.6 1568 1531.4 1566.8 1529.1;1138.6 1532 1137.1 1533.2 1137.2 1534.9 1142.6 1536 1143.9 1534.8 1142.8 1532.1;1201.6 1532 1200 1533.4 1201 1534.4 1200 1535.4 1200 1540.6 1201.9 1542.2 1202 1546.6 1200.1 1548.2 1200 1549.6 1201.9 1551.2 1202 1553.6 1198.1 1557.2 1198 1562.6 1201.2 1565.9 1205.8 1567.1 1207.9 1569.2 1207.9 1570.8 1204 1573.4 1205 1574.4 1204 1575.4 1204.1 1578.8 1206.6 1580 1207.4 1579 1210.9 1578.8 1210 1575.4 1211.9 1573.8 1212 1571.4 1211 1570.6 1210.9 1566.2 1204.1 1559.8 1203 1557.6 1205.1 1553.2 1207.9 1550.8 1208 1545.4 1206 1542.6 1205.9 1537.2 1203.9 1533.2;1113.6 1534 1112 1535.4 1112.9 1545.8 1106.8 1551.9 1101.4 1552 1097.8 1549.1 1096.2 1548.9 1095.9 1545.2 1094 1542.6 1094.6 1541 1093.2 1541.1 1089.1 1545.2 1089 1547.6 1092.2 1551.9 1094.8 1552.1 1100.4 1555 1106.6 1554 1107.2 1554.9 1109.8 1555.1 1111.2 1556.9 1112.9 1557.2 1113.2 1558.9 1114.8 1559.1 1116.9 1561.2 1118 1563.4 1118 1578.6 1119.2 1579.9 1122.6 1580 1123.9 1578.8 1124 1573.4 1125.2 1572.1 1129.6 1574 1131.9 1571.8 1131.1 1570.2 1135.9 1565.8 1136 1561.4 1137.2 1560.1 1138.8 1560.1 1140.2 1562.9 1145.6 1563 1150.2 1566.9 1154.9 1567.8 1154.9 1566.2 1150.1 1562.8 1150.8 1561.1 1143.2 1558.9 1144 1557.4 1142.8 1556.1 1141.1 1556.8 1140 1554.6 1140 1545.4 1138.8 1544.1 1136.8 1545.9 1133.4 1546 1128.2 1543.9 1127 1542.6 1127.8 1541.1 1124.4 1542 1121.6 1540 1117.2 1539.9 1116 1538.6 1115.9 1535.2;893.6 1540 892 1541.4 891.9 1546.8 889.8 1548.9 881.4 1548 878.8 1551.9 877.1 1552.2 878 1554.6 875.9 1558.8 873.2 1560.1 870.8 1563.9 867.2 1564.1 861.8 1568.9 857.4 1569 855.4 1568 853.1 1570.2 853 1572.6 854 1573.4 853.1 1574.8 854.4 1576 858.8 1576.1 861.9 1580.2 862 1586.6 859.9 1590.8 852 1598.4 852 1607.6 853 1608.4 852 1609.4 852 1613.6 854 1616.4 854 1620.6 852 1622.6 854.9 1625.2 854.4 1628 856.8 1627.9 860.2 1624.1 863.8 1624.1 865 1625.4 864.1 1637.8 867.8 1638.1 869.4 1640 872.8 1638.1 875.9 1640.2 876.1 1641.8 878.2 1643.9 879.9 1644.2 880.1 1646.8 882 1649.4 880.1 1652.2 880.1 1654.8 884.9 1657.2 886.1 1662.8 888 1665.4 888 1669.6 890 1672.4 890 1679.6 888.1 1682.8 889.4 1684 892.6 1684 895.2 1682.1 898.6 1682 902.9 1685.2 901.2 1686.9 903.6 1687 904.9 1688.2 905 1708.6 901.8 1712.9 897.2 1713.1 896 1714.4 894.9 1720.8 893.2 1721.1 892.8 1722.9 888.1 1725.2 890.2 1727.9 892 1728.4 892 1732.6 890.8 1734.9 875.4 1735 874.8 1734.1 872.4 1734 871.6 1735 859.4 1736 857.1 1737.2 855.9 1742.8 853.2 1744.1 850.8 1747.9 847.4 1748 844.6 1750 843.2 1749.9 841.6 1748 840 1749.4 840.1 1752.8 846.8 1756.1 849.4 1760 851.8 1759.9 854.4 1758 857.8 1758.1 859.4 1760 871.6 1760 873.2 1758.1 876.6 1758 877.4 1759 883.8 1760.1 888.9 1765.2 890 1779.6 888 1782.4 888 1795.6 886 1797.4 886.1 1799.8 888 1801.4 888 1806.6 885 1808.4 886 1828.6 884 1831.4 886 1835.4 885.9 1836.8 884 1838.4 884 1844.6 886.9 1847.2 888 1852.6 885.2 1853.1 884.1 1854.8 885.4 1856 890.8 1856.1 890.9 1857.8 889.1 1858.2 889.2 1859.9 894.6 1860 898.4 1863 903.6 1862 906.6 1864 908 1862.6 907 1860.4 907.9 1859.8 908.1 1857.2 911.9 1853.8 912.1 1852.2 914.8 1850.9 917.2 1848.1 922.6 1848 924.8 1849.1 928.9 1852.2 928 1854.6 929.6 1856 932.2 1852.1 935.9 1851.8 936 1849.4 937.2 1848.1 941.8 1849.9 943 1847.6 943 1843.4 944.2 1842.1 947.9 1842.8 947 1841.6 948 1840.6 948 1838.4 947 1837.6 947.9 1836.2 945.8 1834.1 944.1 1833.8 942 1829.6 943.1 1825.2 946.8 1823.9 947.9 1821.2 946.6 1820 945.2 1820.9 943.1 1818.8 943 1811.4 941.8 1810.1 939.2 1809.9 936.6 1808 933.2 1807.9 931.1 1805.8 931.1 1801.2 933.2 1799.1 935.8 1798.9 936 1796.4 931.1 1791.8 930.9 1789.2 928 1786.6 929.4 1784 930.8 1784.1 932.4 1787 937.6 1787 938.9 1785.8 939 1782.4 940 1781.6 938.9 1772.2 937.2 1772.9 935.1 1770.8 934 1768.6 934.9 1764.2 932.2 1764.9 928.6 1761 925.2 1761.1 921.8 1764.9 913.2 1767.9 912 1766.6 912 1760.4 911 1759.6 912 1740.4 915.2 1736.1 918.6 1736 919.9 1734.8 920.1 1726.2 922.4 1724 924.8 1724.1 927.4 1726 934.6 1726 934 1721.4 935.8 1721.1 937.2 1723.9 943.9 1727.2 944.1 1729.8 947.9 1733.2 949.2 1735.9 951.9 1737.2 953.2 1739.9 955.8 1740.1 957.2 1741.9 964.8 1745.1 968.2 1747.9 971.6 1748 973.2 1749.9 976.6 1750 977.9 1751.2 978 1754.6 977.1 1755.2 976 1760.6 979.9 1765.2 980 1770.6 978 1773.4 977 1781.6 978.9 1783.2 979.1 1784.8 987.2 1791.9 990.6 1792 991.9 1793.2 992 1797.6 993 1798.4 992.9 1804.8 987.2 1807.1 984.1 1810.2 984 1814.6 982.8 1815.9 978.4 1816 977 1817.4 978.2 1819.9 986.6 1820 988 1821.4 987.9 1822.8 986 1824.4 985 1837.6 981 1842.4 981.2 1843.9 983.9 1845.2 983.9 1846.8 982.6 1848 979.2 1848.1 977.1 1851.2 976.9 1853.8 974.8 1855.9 968.4 1856 964.8 1858.9 963.2 1859.1 962.9 1860.8 960.1 1863.2 960.1 1866.8 962.6 1868 966.4 1866 972.6 1866 975.2 1867.9 978.8 1868.1 986.2 1875.9 989.6 1876 990.9 1873.2 987.1 1869.8 987 1867.4 986 1866.6 988 1862.6 986.1 1860.8 986 1858.4 988 1856.6 988.1 1849.2 990.8 1848.1 992.4 1851 1004.6 1850 1006.4 1852 1007.4 1851 1010.8 1851.1 1018.9 1859.2 1020.1 1865.8 1022.1 1869.8 1025 1872.4 1025.1 1878.8 1029.2 1882.9 1030.8 1883.1 1033 1886.4 1033 1899.6 1034.8 1900.1 1036 1902.6 1034.6 1904 1029.2 1904.1 1028.1 1906.8 1030.8 1908.1 1033.2 1910.9 1034.8 1911.1 1037.2 1913.9 1038.8 1914.1 1040.9 1916.2 1040 1918.6 1041.2 1919.9 1044.6 1918 1047.9 1920.2 1048.1 1921.8 1052 1925.4 1051.9 1930.8 1048.1 1933.2 1048.1 1934.8 1050.8 1936.1 1054.2 1940.9 1058.6 1940 1060 1941.4 1059.9 1942.8 1057 1945.4 1058 1948.6 1057.1 1949.2 1056.9 1951.8 1049.1 1957.2 1050 1960.6 1049.1 1961.2 1048.9 1963.8 1046.8 1965.9 1043.2 1967.1 1041.6 1969 1040.2 1968.1 1038.8 1969.9 1035.2 1971.1 1031.6 1974 1024.4 1974 1020.6 1972 1018.2 1972.1 1017.9 1973.8 1015.8 1975.9 1013.2 1976.1 1009.1 1979.2 1009.1 1982.8 1013 1987.4 1013.1 1998.8 1017.4 2002 1021.4 2000 1024.8 1999.9 1029.2 1995.1 1030.9 1994.8 1030 1993.4 1032.2 1991.1 1038.8 1989.9 1045.4 1984 1054.6 1984 1058.6 1986 1061.2 1984.1 1064.8 1983.9 1071.9 1978.8 1072.1 1976.2 1076.2 1971.1 1079.6 1971 1085.2 1978.9 1094.6 1980 1098.4 1983 1110.6 1984 1113.4 1988 1115.4 1986 1117.6 1986 1118.4 1987 1122.6 1986 1126.4 1988 1130.6 1988 1135.2 1990.9 1137.8 1991.1 1141.2 1993.9 1143.8 1994.1 1146.9 1997.2 1147.1 1999.8 1150 2003.4 1149.1 2010.8 1150.6 2012 1153.4 2010 1158.8 2010.1 1161.9 2014.2 1162 2018.6 1166 2026.4 1166 2030.6 1163.9 2035.8 1159 2038.4 1161 2041.4 1161.1 2047.8 1171.6 2047 1172.8 2047.9 1175 2042.6 1176 2022.4 1175 2021.6 1174.9 2017.2 1172.1 2014.8 1170.9 2009.2 1168.2 2007.9 1165.8 2005.1 1161.2 2003.9 1151.8 1995.1 1148.2 1993.9 1142.8 1989.1 1137.2 1987.9 1133.8 1984.1 1129.4 1984 1124.8 1981.1 1121.4 1981 1120.6 1980 1112.4 1980 1109.6 1976 1107.6 1978 1097.4 1976 1092.8 1973.1 1088.2 1971.9 1085.8 1969.1 1084.2 1968.9 1082 1965.6 1083.1 1960.2 1086.6 1958 1089.2 1960.9 1090.6 1961 1093.2 1958.1 1096.9 1956.2 1093.6 1953 1090.8 1955.9 1088.4 1956 1084.8 1951.1 1082.2 1951.9 1082.2 1951.1 1084 1950.6 1082.9 1948.2 1081.2 1947.9 1076.1 1942.8 1075.9 1941.2 1073.2 1939.9 1071.9 1937.2 1068.1 1934.8 1066.8 1932.1 1065.2 1931.9 1059.1 1926.8 1059.9 1914.2 1056.6 1912 1052.2 1911.9 1048.1 1908.8 1047.9 1906.2 1044.1 1902.8 1043.9 1899.2 1040.1 1894.8 1040 1892.4 1039 1891.6 1040.1 1889.2 1044 1885.6 1042 1876.4 1044 1874.6 1043.1 1872.2 1045.4 1871 1065.6 1872 1066.4 1871 1074.6 1870 1078.4 1872 1079.4 1871 1080.4 1872 1081.4 1871 1082.4 1872 1087.6 1872 1089.2 1873.9 1092.6 1874 1093.4 1875 1106.6 1875 1107.4 1876 1110.8 1875.9 1111.1 1874.2 1113.4 1872 1126.6 1872 1129.2 1873.9 1131.8 1874.1 1133.2 1875.9 1139.2 1878.9 1142.6 1878 1145.6 1880 1147.9 1878.8 1149.2 1876.1 1152.8 1875.9 1157.2 1872.1 1158.8 1871.9 1161.2 1868.1 1163.8 1867.9 1165.2 1866.1 1166.8 1865.9 1170.9 1861.8 1171 1859.4 1170 1858.6 1170.9 1857.2 1169.2 1856.1 1166.6 1860 1155.4 1860 1150.8 1863.9 1144.4 1864 1142.6 1866 1138.4 1866 1137.6 1865 1135.4 1865 1134.6 1866 1121.4 1865 1118.6 1868 1114.4 1868 1113.6 1869 1110.4 1868 1108.6 1870 1107.2 1869.9 1105.4 1868 1102.8 1871.9 1097.4 1872 1094.8 1870.1 1085.2 1867.9 1081.6 1863 1078.8 1864.9 1076.4 1865 1075.6 1864 1069.2 1863.9 1066.6 1861 1065.6 1862 1056.2 1861.9 1052.2 1859.9 1047.8 1855.1 1041.6 1852 1037.2 1851.9 1033.8 1849.1 1032.2 1848.9 1029.8 1846.1 1028.2 1846.1 1026.6 1848 1024.1 1846.8 1024.1 1845.2 1025.9 1843.8 1026 1841.4 1022.1 1836.8 1022 1834.4 1023 1833.6 1022.1 1830.2 1024.4 1828 1030.6 1828 1033.4 1830 1038.6 1830 1040.2 1828.1 1042.8 1827.9 1047 1822.4 1042.6 1817 1035.4 1817 1029.2 1819.9 1027.1 1816.8 1026.9 1814.2 1024.8 1812.1 1021.2 1811.9 1017.8 1809.1 1013.2 1807.9 1004 1799.6 1003 1786.4 1004.9 1784.8 1005.2 1783.1 1006.9 1782.8 1006 1781.4 1008 1779.6 1007 1762.4 1004.1 1759.8 1004 1757.4 1008 1754.6 1006 1752.6 1006.1 1751.2 1008 1749.6 1007.1 1746.2 1009.2 1744.1 1015.8 1742.9 1018 1739.6 1017.9 1737.2 1015.8 1735.1 1011.4 1735 1010 1733.6 1010.1 1731.2 1012 1729.6 1012 1722.4 1010 1719.6 1012 1715.6 1011.9 1713.2 1010.6 1712 996.4 1712 993.8 1710.1 991.4 1710 988.6 1712 980.4 1712 977.8 1714.9 976.4 1715 974.8 1712.1 969.2 1711.9 961.8 1704.1 958.2 1702.9 955.8 1700.1 952.2 1700.9 951 1699.6 952 1697.4 950.6 1696 946.6 1698 944.6 1697 942.6 1698 940.1 1697.2 940 1704.6 940.9 1705.2 941 1707.6 939.8 1708.9 935.4 1709 934.4 1710 929.2 1707.9 927.1 1705.8 926.9 1703.2 924.8 1701.1 922.2 1700.9 919 1697.6 920 1685.4 922.9 1681.8 923.1 1678.2 924.9 1676.8 927 1672.6 926 1666.4 927.9 1661.2 926.8 1660.1 924.2 1659.9 915.8 1652.1 913.2 1651.9 911.9 1649.2 909.2 1647.9 907.9 1645.2 902.8 1640.1 900.1 1638.8 894 1626.6 894.1 1620.2 895.4 1619 899.8 1619.1 901.1 1621.8 903.9 1624.2 904.1 1626.8 905.4 1628 908 1627.6 906.9 1622.2 900.8 1616.1 889.4 1616 887.2 1614.9 882.1 1608.8 882.9 1604.2 881.2 1604.9 879.9 1602.2 874.1 1597.8 874 1594.4 875 1593.4 872.1 1590.8 872 1589.4 873.2 1588.1 877.6 1588 878.9 1586.8 879.9 1580.2 878.2 1580.1 877.1 1581.2 876.9 1583.8 872.6 1586 869.2 1585.9 864.1 1582.8 864.1 1580.2 868 1577.6 866.1 1575.8 866.1 1573.2 869.2 1570.1 870.8 1570.9 871.2 1569.1 876.8 1567.9 881.2 1564.1 882.6 1564 884 1566.6 881 1569.4 882 1572.6 880 1576.4 880.1 1579.8 881.8 1579.9 885.2 1576.1 886.8 1575.9 887.9 1574.8 888.1 1572.2 892.2 1568.1 895.8 1568.1 897 1569.4 897 1577.6 894.1 1581.2 892 1586.4 892 1594.6 894.8 1595.9 896.1 1593.2 898.9 1590.8 900.1 1585.2 902 1582.6 902 1578.4 903 1577.6 902.1 1573.2 904.2 1571.1 906.6 1571 907.9 1569.8 908 1565.4 906.2 1564.1 905.1 1565.2 904.9 1567.8 903.2 1568.9 899.2 1566.9 891.1 1558.8 891.1 1554.2 893.2 1552.1 894.9 1551.8 897 1547.6 896.9 1545.2;930.6 1540 929.1 1541.2 928.9 1542.8 924.8 1545.9 923.6 1545 917.4 1545 914.8 1547.9 910.2 1548.1 907.1 1551.2 906.8 1552.9 905.4 1552 904.1 1553.2 904.1 1554.8 905.6 1556 908.2 1554.1 910.8 1553.9 913.4 1551 921.6 1551 928.2 1546.1 930.8 1545.9 932 1544.6 932 1541.4;1169.6 1540 1168.1 1541.2 1168 1543.6 1167 1544.4 1168 1546.6 1166.8 1547.9 1163.4 1547 1161 1548.4 1161.1 1549.8 1164 1552.4 1163 1556.6 1164.1 1558.8 1165.4 1560 1167.8 1559.9 1169 1558.6 1168.2 1557.1 1169.8 1556.9 1171.4 1555 1174.6 1555 1176.1 1557.8 1181.8 1562.9 1184 1557.6 1181.9 1545.2 1180.6 1544 1176.2 1543.9 1173.8 1541.1;1489.6 1540 1488 1541.4 1487.9 1547.8 1486.1 1549.2 1485.9 1551.8 1482.8 1555.9 1479.2 1555.9 1477.8 1552.1 1476.2 1551.9 1473.8 1549.1 1472 1549.4 1472.1 1554.8 1474.8 1556.1 1477.2 1559.9 1479.8 1560.1 1482.2 1562.9 1485.6 1563 1486.4 1564 1490.8 1563.9 1492 1562.6 1492 1559.4 1490.1 1556.2 1494.6 1556 1496 1554.6 1492.9 1547.2 1491.1 1545.8 1490.9 1540.2;1523.6 1540 1522 1541.4 1521.9 1546.8 1517.1 1549.2 1518.2 1551.9 1525.6 1551 1526.9 1549.8 1527.9 1543.2;1057.6 1544 1054.6 1546 1051.2 1546.1 1051 1547.6 1052.9 1549.2 1053.1 1553.8 1057.2 1556.9 1059.6 1557 1060.1 1553.2 1063.9 1550.8 1064 1545.4 1062.6 1544;1149.6 1544 1148.1 1545.2 1148.1 1547.8 1150.2 1549.9 1154.8 1550.9 1156 1549.6 1155.9 1547.2 1152.8 1544.1;1446.6 1545 1444.8 1546.9 1441.2 1548.1 1439.9 1550.8 1437.2 1552.1 1435.9 1554.8 1433 1557.4 1432 1565.6 1433.9 1567.2 1434.1 1570.8 1436.8 1572.1 1438.4 1575 1439.9 1574.8 1440 1568.4 1442.2 1566.1 1445.4 1568 1448 1566.6 1446.8 1564.1 1444.2 1563.9 1440 1559.6 1440.1 1554.2 1441.2 1553.1 1443.8 1552.9 1447.9 1547.8;933.6 1552 932.1 1553.8 937.8 1557.1 941.9 1563.2 942 1568.6 941 1569.4 941.8 1571.9 945.2 1567.1 946.6 1568 947.9 1566.8 947.9 1565.2 944.1 1562.8 944 1557.4 942.8 1556.1 941.2 1555.9 937.8 1552.1;1369.6 1556 1368 1557.4 1368.1 1562.8 1369.4 1564 1373.8 1562.9 1374.9 1561.2 1372.1 1558.8 1370.8 1556.1;1053.6 1561 1048 1565.4 1048.1 1566.8 1050.8 1568.1 1052.9 1571.2 1052.9 1575.8 1051.6 1577 1049.4 1577 1048.6 1576 1041.4 1576 1038.6 1580 1036 1578.6 1035.9 1565.2 1034.8 1564.1 1032.4 1564 1029.1 1566.2 1029.1 1567.8 1030.8 1568.1 1032.9 1570.2 1033 1572.6 1034 1573.4 1034 1581.6 1032 1586.4 1032 1590.6 1033.2 1591.9 1038.8 1592.1 1040.1 1594.8 1041.6 1595 1043 1593.6 1042.1 1590.2 1044.2 1588.1 1046.6 1588 1051.9 1592.2 1052.1 1595.8 1053.6 1596 1054 1587.4 1057.4 1584 1060.9 1585.2 1060 1590.6 1061.2 1591.9 1064.6 1592 1065.6 1591 1066.4 1592 1069.6 1592 1071.9 1589.8 1071 1582.4 1075.9 1578.8 1075.9 1577.2 1074.8 1576.1 1072.4 1576 1070.8 1577.9 1067.2 1578.9 1066 1577.6 1065.9 1573.2 1064.1 1571.8 1063.9 1570.2 1061.8 1568.1 1060.2 1567.9 1056.1 1563.8 1055.9 1562.2;1163.6 1564 1162 1565.6 1162.9 1566.2 1164 1571.6 1161.1 1574.2 1161 1575.6 1162.9 1577.2 1163.1 1579.8 1164.9 1581.2 1165.1 1582.8 1166.6 1583 1166.1 1581.2 1169.8 1579.9 1170 1577.4 1168 1575.6 1166.9 1565.2;1405.6 1565 1401 1569.4 1401.1 1570.8 1404 1573.4 1403.9 1576.8 1402.4 1576 1401.1 1577.2 1401.4 1580 1403.4 1579 1405.6 1580 1407 1578.6 1405 1576.4 1406 1575.6 1406 1570.4 1407.9 1568.8 1408 1567.4;1453.6 1565 1453.1 1566.8 1457.2 1569.9 1459.9 1567.8 1458.8 1565.1;913.6 1568 912 1569.4 912 1574.6 914.6 1576 916 1574.6 916 1569.4;1357.6 1569 1356.8 1570.9 1353.1 1572.2 1353 1578.6 1355.2 1580.9 1358.6 1582 1362.9 1578.8 1361 1575.4 1362.9 1573.8 1363 1572.4 1361.4 1573 1359.2 1571.9;1270.6 1572 1269 1573.4 1269.1 1578.8 1273.2 1582.9 1275.6 1583 1276.6 1582 1278.8 1583.1 1281.2 1586.9 1287.6 1587 1288.6 1588 1293.4 1584 1298.8 1584.1 1301.4 1588 1306.6 1588 1307.9 1586.8 1307.9 1582.2 1301.8 1577.1 1294.4 1577 1290.8 1579.9 1285.4 1580 1283.9 1577.2 1281.2 1575.9 1278.8 1573.1 1276.6 1572 1272.4 1572 1271.4 1573;1182.6 1575 1177.8 1581.9 1173.4 1582 1172.1 1583.2 1171.8 1588.9 1169.6 1590 1164.1 1589.2 1164.1 1593.8 1165.4 1595 1166.6 1594 1169.2 1595.9 1171.8 1596.1 1172 1598.6 1169.2 1600.1 1167.9 1602.8 1164.1 1606.2 1164.1 1608.8 1166.9 1609.8 1162.1 1609.2 1162 1614.6 1163.9 1614.8 1165.4 1611 1170.8 1612.1 1179.9 1621.2 1180.1 1622.8 1182.9 1625.2 1185 1629.4 1183.8 1631.9 1181.4 1632 1180.1 1633.2 1181.2 1635.9 1189.8 1635.1 1191.9 1637.2 1193.4 1642 1194.9 1641.8 1195.1 1640.2 1197.2 1638.1 1202.8 1638.1 1200 1641.4 1200 1646.6 1201 1647.4 1200.2 1650.9 1201.9 1650.8 1203.9 1646.8 1204.1 1641.2 1208 1638.6 1206 1634.6 1208 1631.6 1207.2 1629.1 1211.8 1628.1 1218.6 1635 1220 1633.6 1220 1630.4 1218 1627.4 1220.2 1624.1 1228.6 1624 1232.9 1621.8 1231.8 1619.1 1229.2 1619.9 1226.6 1616 1225.2 1616.1 1222.8 1618.9 1219.2 1618.9 1218 1617.6 1218 1614.4 1220.2 1611.1 1229.8 1611.1 1231.9 1613.2 1232 1617.6 1233.2 1618.9 1234.4 1618 1235.4 1619 1236.4 1618 1238.8 1618.1 1243.4 1623 1249.6 1623 1254.2 1619.1 1257.8 1619.1 1261 1623.4 1260 1624.4 1260.1 1628.8 1263.4 1633 1264.9 1631.8 1265.1 1630.2 1266.8 1629.9 1269.2 1627.1 1270.6 1628 1271.9 1626.8 1270.8 1624.1 1269.2 1624.9 1265.1 1621.8 1264 1619.6 1263.9 1614.2 1260.1 1610.8 1258.6 1608 1257.2 1608.1 1255.9 1610.8 1252.1 1613.2 1252 1615.6 1250.8 1616.9 1245.4 1618 1242 1614.6 1243 1604.4 1241.6 1603 1238.6 1606 1236.4 1606 1235.6 1605 1229.4 1606 1225.6 1604 1222.4 1604 1218.8 1607.9 1211.4 1609 1208.1 1606.8 1208 1601.4 1206.8 1600.1 1192.2 1600.9 1191 1599.6 1191.9 1593.2 1190.6 1592 1185.2 1591.9 1183.1 1589.8 1184 1576.4;1087.6 1576 1083 1580.4 1084 1590.6 1082.9 1592.8 1078.8 1597.9 1074.2 1596.1 1070.8 1603.9 1068.6 1605 1065.2 1603.9 1061.9 1597.2 1060.6 1596 1058.6 1597 1057.4 1596 1054.8 1599.9 1052 1600.4 1052.1 1602.8 1054 1605.4 1054 1610.6 1051.8 1612.9 1047.2 1611.9 1048 1609.4 1046.8 1608.1 1045.1 1609.2 1046 1610.4 1045.4 1612 1041.4 1608 1038.8 1611.9 1037.1 1612.2 1036 1614.6 1037.4 1616 1040.6 1615 1041.2 1615.9 1043.8 1616.1 1049.2 1621.9 1050.8 1622.1 1052.4 1624 1053.8 1623.1 1056 1625.4 1057.1 1633.8 1061.2 1637.9 1065.6 1638 1067 1636.6 1066.1 1635.2 1068 1634.6 1067 1633.6 1068 1630.4 1066.1 1628.8 1066.1 1625.2 1069.4 1623 1070.9 1623.8 1070.9 1622.2 1069.1 1621.8 1069.1 1620.2 1074.9 1614.8 1077.2 1610.1 1078.8 1610.9 1079.1 1609.2 1080.8 1608.9 1082.4 1607 1089.6 1607 1093.2 1610.9 1094.6 1610 1096.9 1612.2 1098 1614.4 1098 1620.6 1095.8 1623.9 1093.6 1625 1081.2 1624.1 1080.1 1625.2 1079.9 1627.8 1078.6 1629 1077.2 1628.1 1076 1629.4 1076 1634.6 1077.9 1636.2 1077.9 1638.8 1075.6 1641 1068.1 1640.2 1068.1 1642.8 1070.2 1645.9 1071.8 1645.9 1073.4 1644 1075.9 1645.2 1076 1649.6 1078 1652.4 1076 1655.4 1076 1658.6 1077.9 1660.2 1078 1664.6 1074.8 1667.9 1070.4 1667 1065.1 1669.2 1066 1677.6 1065 1679.6 1069.4 1682 1074.8 1681.9 1076 1680.6 1076.1 1676.2 1077.9 1674.8 1080.1 1669.2 1082.8 1667.9 1085.2 1664.1 1092.6 1664 1095.2 1662.1 1098.6 1662 1100.2 1663.9 1102.6 1664 1103.9 1665.2 1104 1672.6 1105.1 1674.8 1106.4 1676 1109.6 1675 1112.9 1677.2 1113 1680.6 1110.8 1683.9 1105.4 1684 1104 1685.4 1104.1 1686.8 1105.9 1688.2 1106.1 1690.8 1107.2 1691.9 1109.6 1692 1113.9 1688.8 1115.2 1686.1 1119.8 1685.9 1122 1682.6 1122 1677.4 1120.9 1675.2 1112.1 1670.8 1112.1 1665.2 1113.4 1664 1121.8 1663.9 1123.9 1661.8 1123.9 1658.2 1122.6 1657 1113.2 1655.9 1110 1652.6 1110.6 1648 1105.4 1648 1104.1 1649.2 1104.1 1650.8 1106 1652.4 1106 1656.6 1102.6 1660 1099.2 1658.9 1098.8 1657.1 1097.2 1657.9 1095.6 1656 1090.2 1656.9 1087.1 1653.8 1087 1650.4 1091.4 1647 1094.8 1647.1 1096.2 1648.9 1098.8 1649.9 1100 1648.6 1100 1637.4 1101.4 1636 1107.8 1636.1 1109 1637.4 1109.1 1642.8 1110.9 1642.8 1112 1640.6 1110.9 1628.2 1105.4 1629 1103.2 1627.9 1103.9 1625.2 1100.1 1622.8 1100.1 1621.2 1101.2 1619.1 1102.6 1620 1105.4 1618 1111.6 1618 1112.4 1619 1117.6 1618 1119.2 1619.9 1122.8 1619.9 1124 1618.4 1122.1 1616.8 1122 1614.4 1124 1612.6 1124 1605.4 1121.2 1604.1 1120.9 1606.8 1119.2 1607.1 1114.6 1611 1110.8 1608.1 1106.4 1608 1102.8 1611.9 1101.2 1611.9 1100 1610.6 1099.9 1607.2 1096.1 1602.8 1095.9 1601.2 1087.1 1594.8 1087.1 1589.2 1090.9 1586.8 1090 1585.4 1092 1581.6 1091.9 1579.2 1090.1 1577.8 1089.9 1576.2;1240.6 1576 1239.6 1578 1236.2 1577.1 1235.9 1579.8 1234.1 1581.2 1234 1582.6 1238.2 1587.9 1240.9 1589.2 1242.2 1591.9 1243.8 1591.9 1245.4 1590 1252.6 1590 1253.4 1591 1254.6 1590 1255.6 1591 1256.9 1589.8 1255.8 1588.1 1252.2 1587.9 1245.8 1581.1 1244.1 1580.8 1242.9 1577.2;1333.6 1578 1331.2 1579.1 1330.9 1580.8 1329.1 1582.2 1328.1 1586.8 1329.4 1588 1330.4 1587 1334.6 1587 1336.2 1588.9 1337.8 1588.9 1338.1 1585.2 1339.9 1583.2 1338.8 1581.1 1337.1 1580.8 1336.8 1579.1;1003.6 1580 1002.1 1581.2 1002.2 1583.9 1007.9 1583.8 1008 1581.4 1006.8 1580.1;1012.6 1581 1010.8 1583.9 1008 1584.6 1012.9 1589.2 1013.1 1593.8 1014.2 1594.9 1016.6 1595 1019.9 1591.8 1020 1586.4 1014.8 1581.1;1138.6 1584 1133.8 1588.9 1132.1 1589.2 1132.2 1590.9 1134.4 1592 1138.9 1591.8 1139 1586.4 1140 1585.4;1355.6 1588 1354.1 1589.2 1353.2 1594.9 1359.6 1595 1362.9 1593.8 1363 1589.4 1361.8 1588.1;1345.6 1592 1344 1595.4 1344.1 1598.8 1345.4 1600 1348.8 1599.9 1347.9 1593.2;1140.6 1593 1140.1 1595.8 1143.9 1600.2 1145.1 1605.8 1146.8 1606.9 1149.2 1604.1 1151.9 1602.8 1151.9 1601.2 1149.2 1599.9 1146.8 1596.1 1144.2 1595.9 1141.8 1593.1;932.6 1596 932 1598.6 933 1599.6 932.1 1600.2 932 1602.6 933 1603.4 933 1607.6 932 1608.4 932 1616.6 933.2 1618.9 934.6 1619 935.1 1613.2 938.9 1609.8 940.1 1605.2 943.9 1602.8 945 1597.4 937.4 1598 934.8 1596.1;1188.4 1602 1190.8 1602.1 1193.4 1604 1196.6 1603 1197.9 1604.2 1197.2 1611.9 1199.2 1610.1 1202.6 1610 1203.2 1610.9 1205.8 1611.1 1208.9 1614.2 1210 1616.4 1210 1622.6 1207.8 1624.9 1197.4 1624 1193.6 1621 1190.6 1624 1188.1 1622.8 1188.1 1621.2 1190 1619.6 1190 1612.4 1187 1609.6 1187 1603.4;1285.6 1604 1284.1 1605.2 1283.9 1607.8 1282.1 1609.2 1283.2 1610.9 1285.6 1611 1286.9 1609.8 1287 1604.4;1030.6 1605 1028.1 1607.2 1028.1 1610.8 1029.4 1612 1030.4 1611 1035.8 1610.9 1035.9 1606.2 1034.6 1605;1325.6 1611 1322.6 1614 1321.6 1613 1313.4 1613 1312.6 1612 1296.4 1612 1292.1 1615.2 1292 1617.6 1294.6 1618 1297.2 1616.1 1300.6 1616 1301.4 1615 1306.8 1615.1 1310 1619.6 1307.8 1621.9 1305.4 1621 1304.1 1622.2 1304 1625.6 1305.4 1627 1306.4 1626 1313.8 1626.9 1319.4 1622 1323.8 1622.9 1324.1 1621.2 1326.8 1619.9 1329.4 1616 1331.9 1617.2 1332.1 1620.8 1335.2 1623.9 1336.6 1624 1338.9 1621.8 1339.9 1615.2 1335.6 1613 1332.2 1612.9 1330.6 1611 1328.4 1611 1327.6 1612;1431.6 1611 1430.1 1612.2 1430 1614.6 1429 1615.4 1431.1 1620.8 1433.4 1623 1438.8 1622.9 1439.9 1621.2 1434.1 1616.8 1433.9 1612.2;874.4 1615 880.8 1615.1 883.9 1617.2 885.2 1619.9 887.9 1621.2 890 1630.6 888.8 1632.9 887.1 1633.2 887 1638.6 889.9 1641.2 890 1642.6 888.1 1644.2 887.8 1645.9 886.6 1645 883.4 1646 881.2 1644.9 880.1 1642.2 883.6 1642 883.9 1641.2 882.6 1640 881.6 1641 879.2 1640.9 875.9 1633.2 873.2 1631.9 871.9 1629.2 868.1 1626.8 868 1623.4 867 1622.6 868.1 1620.2;1364.6 1616 1363.9 1618.8 1361.2 1620.1 1360 1622.6 1364.6 1622 1367.9 1624.2 1369 1626.4 1368.1 1627.8 1370 1629.4 1369.9 1630.8 1368 1632.4 1368 1636.6 1369.8 1637.1 1370 1638.6 1367.4 1639 1364.8 1637.1 1362.2 1637.1 1360.1 1639.2 1360 1643.6 1363.2 1646.9 1367.9 1649.2 1369 1651.4 1369.1 1658.8 1370.2 1659.9 1372.6 1660 1373.4 1659 1376.8 1658.9 1380 1656.6 1380 1653.4 1379 1652.6 1379 1633.4 1380 1632.6 1380 1629.4 1376.1 1626.8 1375 1622.4 1377 1619.4 1375.1 1618.8 1374.8 1616.1 1371.4 1616 1370.4 1617 1369.6 1616;1480.4 1622 1483.8 1622.1 1487.9 1625.2 1487.9 1630.8 1483.6 1633 1482.6 1632 1475.4 1632 1474.4 1633 1472.2 1631.9 1470 1627.6 1471 1626.6 1470.1 1625.2 1472.4 1623 1478.6 1624;1145.6 1624 1144 1625.4 1144.1 1628.8 1148.9 1633.2 1150 1635.6 1146.8 1639.9 1144.1 1641.2 1144 1649.6 1148.6 1650 1152 1646.6 1151.9 1644.2 1150.1 1642.2 1151.4 1641 1155.8 1641.9 1159.1 1636.2 1161.9 1634.8 1162 1633.4 1156.4 1633 1154.8 1635.9 1153.2 1635.9 1152 1634.6 1151.9 1629.2 1149.2 1627.9 1147.9 1625.2;1457.6 1624 1456 1625.4 1455.9 1630.8 1453 1635.4 1453.1 1636.8 1457.4 1640 1461 1634.6 1459 1632.6 1459 1625.4;908 1628.4 908.1 1631.8 910 1633.4 909.1 1634.8 911.2 1635.9 916.6 1636 918.9 1633.8 917.6 1632 913.2 1631.9 910.8 1628.1;1088.4 1630 1090.6 1630 1091.4 1631 1094.8 1630.1 1096 1635.6 1091.8 1639.9 1089.1 1640.2 1089.8 1643.9 1084.4 1645 1082.1 1642.8 1082 1639.4 1086.9 1634.8 1087 1631.4;1336.6 1629 1335.9 1631.8 1331.8 1635.9 1329.4 1636 1328.6 1637 1321.2 1636.1 1320 1638.4 1320.1 1642.8 1321.2 1643.9 1323.6 1644 1325.2 1642.1 1327.8 1642.1 1330.2 1643.9 1332.8 1644.1 1334 1645.4 1333.1 1646.8 1334.4 1648 1336 1646.6 1335.1 1644.2 1338.2 1642.1 1342.8 1643.9 1344 1642.6 1343.9 1637.2 1340.1 1634.8 1339.9 1633.2 1338.1 1631.8 1337.9 1629.2;1545.4 1632 1550.8 1632.1 1552.9 1635.2 1553.1 1642.8 1554.8 1643.1 1558 1646.4 1558 1650.6 1555.8 1652.9 1549.2 1652.9 1547 1650.6 1546.9 1645.2 1545.6 1644 1540.4 1644 1539.1 1642.8 1539.1 1637.2 1540.4 1636 1542.8 1636.9;1021.6 1634 1017 1637.4 1021.2 1642.9 1024.4 1641 1025.1 1642.8 1027.4 1644 1030.9 1642.8 1025.1 1636.8 1024.8 1635.1;937.6 1636 936.1 1637.2 934.1 1641.8 936.4 1644 942.8 1643.9 943.9 1641.2 942.8 1640.1 940.2 1639.9 939 1638.6 939.9 1637.2;1174.6 1637 1173 1638.6 1175.9 1641.2 1176 1644.6 1173 1646.6 1174.4 1648 1176.4 1647 1177.6 1648 1179 1646.6 1179 1640.4 1180 1638.4 1175.4 1638;1242.6 1639 1238.8 1643.9 1236.1 1645.2 1236 1650.6 1237.4 1652 1241.8 1651.1 1241.8 1651.9 1240.1 1652.2 1241 1653.4 1240.1 1654.8 1241.4 1656 1244.6 1656 1247 1653.6 1247 1646.4 1246 1645.6 1245.9 1642.2;1161.6 1640 1160 1641.4 1161.2 1643.9 1166.6 1644 1167.9 1642.8 1166.8 1640.1;1307.6 1640 1303.8 1644.9 1301.4 1645 1300.1 1646.2 1300.2 1647.9 1310.9 1647.8 1312 1645.4 1310.1 1644.8 1311 1643.4 1310.1 1642.8 1309.9 1640.2;1397.6 1640 1395.1 1643.2 1394.9 1647.8 1394.1 1647.8 1393.9 1645.2 1393.1 1645.2 1392.1 1650.8 1398.8 1654.1 1403.2 1659.9 1404.8 1659.9 1407 1657.6 1407 1649.4 1404.1 1646.8 1404 1645.4 1407.9 1642.8 1407.9 1641.2 1406.6 1640 1403.4 1640 1401.8 1641.9 1400.4 1642;1425.6 1640 1424 1641.4 1424.1 1644.8 1425.2 1645.9 1427.8 1646.1 1430 1648.6 1427.8 1651.9 1425.1 1652.2 1425 1654.6 1424 1655.4 1424.1 1656.8 1426 1657.4 1425.1 1659.8 1430.6 1658 1433.8 1659.9 1436.2 1657.1 1438.9 1655.8 1438.9 1651.2 1437.6 1650 1434.2 1650.9 1432.1 1648.8 1431.9 1647.2 1426.1 1642.8 1427 1641.4;1301.6 1654 1300.1 1655.2 1300 1658.6 1302.1 1662.8 1303.6 1663 1305.2 1660.1 1306.9 1659.8 1307 1658.4;1528.6 1656 1526.6 1658 1521.2 1657.1 1522 1659.6 1521 1660.4 1521.1 1662.8 1523.4 1664 1526.8 1663.9 1529.1 1659.2 1531 1657.6;1268.6 1657 1265 1662.6 1268 1665.4 1268.9 1674.8 1265.1 1677.2 1263.9 1682.8 1256 1690.4 1257.4 1692 1259.6 1691 1260.2 1691.9 1262.8 1692.1 1264.4 1696 1265.8 1695.9 1268 1693.6 1267 1684.4 1269.9 1678.8 1270.1 1676.2 1275.9 1669.8 1276.1 1665.2 1280 1662.6 1278.8 1660.1 1272.4 1660;941.6 1658 940.1 1659.2 940 1660.6 942.2 1663.9 947.9 1663.8 947.9 1662.2 945.8 1660.1;967.6 1661 966.6 1662 961 1662.4 962.2 1663.9 966.6 1664 968 1665.4 967.9 1666.8 965 1668.4 964 1678.6 965.4 1680 967.2 1678.1 969.8 1677.9 971.9 1675.8 972.1 1673.2 976 1670.6 974.8 1668.1 973.2 1667.9 971.1 1665.8 970.9 1663.2;1285.6 1664 1284 1665.4 1283.9 1670.8 1281 1672.4 1281.1 1673.8 1283 1675.4 1282 1676.4 1282.4 1679 1283.8 1678.9 1284.1 1677.2 1287.9 1674.8 1288 1669.4 1290 1667.6 1288.8 1665.1;1413.6 1667 1411.6 1669 1402.4 1669 1401.4 1668 1400 1669.4 1400.1 1673.8 1403.9 1677.2 1405.2 1679.9 1407.9 1681.2 1409.4 1684 1412.8 1683.9 1414 1682.6 1414.1 1678.2 1422 1671.6 1421.9 1670.2 1418.8 1667.1;1041.6 1668 1040 1669.4 1040 1678.6 1042.8 1680.1 1045.6 1684 1047 1682.6 1046 1681.6 1047 1679.6 1047 1668.4;1213.6 1668 1213.1 1670.8 1216.2 1673.9 1217.8 1673.9 1218.9 1668.2;1429.6 1669 1428.1 1670.2 1428 1671.6 1430.2 1673.9 1434.6 1672 1436 1674.6 1433.1 1676.2 1433 1683.6 1431.9 1685.8 1428.2 1685.1 1426.8 1687.9 1423.1 1689.2 1423.4 1691 1428.6 1691 1432.2 1688.1 1433.8 1687.9 1435.1 1685.2 1437.9 1682.8 1443 1672.6 1442.9 1671.2 1439.6 1669;1097.6 1672 1094.8 1675.9 1092.1 1677.2 1091 1681.6 1092.2 1682.9 1098.6 1685 1100 1683.6 1100 1680.4 1099 1679.6 1100 1673.4;1459.6 1672 1457.1 1674.2 1455.9 1678.8 1452.1 1681.2 1453.2 1682.9 1456.8 1682.9 1462.4 1679 1463.9 1680.2 1464.1 1682.8 1465.9 1682.8 1466.9 1676.2 1465.4 1677 1463.2 1675.9 1462.9 1674.2;1202.6 1674 1201.1 1678.8 1203.9 1680.2 1204 1682.6 1205.2 1683.9 1208.8 1683.9 1210 1681.4 1207.9 1677.2;1239.6 1676 1238.1 1677.2 1237.9 1679.8 1236.1 1681.2 1235.9 1682.8 1232 1687.4 1232.1 1690.8 1236 1693.4 1234.1 1697.8 1235.8 1698.1 1237.4 1701 1239.9 1700.8 1240 1697.4 1241.4 1696 1243.6 1696 1244.9 1697.2 1244 1698.6 1245.2 1699.9 1248 1698.6 1246 1696.6 1246 1694.4 1247 1693.6 1246.9 1686.2 1244.1 1682.8 1243.9 1679.2;1152.6 1677 1152.1 1682.8 1153.4 1684 1156.8 1683.9 1158.9 1681.8 1158.9 1680.2 1157.2 1679.9 1154.8 1677.1;957.6 1684 953 1689.4 955.4 1692 957.9 1690.8 960 1685.6;1357.6 1684 1356 1685.6 1358.4 1688 1366.6 1688 1368 1686.6 1364.6 1684 1362.6 1686 1360.2 1685.9;981.6 1685 980.1 1686.2 980.1 1688.8 984.2 1691.9 987.8 1691.9;988 1692.4 988 1696.6 989.2 1697.9 993.6 1699 994.9 1697.8 994.8 1694.1 990.6 1692;1123.6 1693 1122 1694.4 1121.9 1699.8 1118.8 1703.9 1113.2 1703.9 1110.6 1700 1109.1 1701.2 1109 1710.6 1106.1 1713.2 1106.1 1714.8 1107.4 1716 1113.6 1716 1115.6 1715 1116.4 1716 1128.8 1716.1 1129.1 1718.8 1131.9 1721.2 1132.1 1722.8 1135.9 1725.2 1136 1738.6 1137.2 1739.9 1139.8 1740.1 1142.6 1742 1144.4 1739 1146.6 1739 1150.4 1741 1155.6 1741 1157.2 1739.1 1160.6 1739 1164.8 1741.1 1165.1 1743.8 1167.8 1744.9 1170.9 1741.2 1168.8 1739.1 1167.2 1738.9 1162.8 1734.1 1159.6 1736 1157.6 1735 1146.4 1735 1145.4 1736 1144 1734.6 1144 1722.4 1145.1 1720.2 1146.8 1720.9 1148 1719.6 1148.1 1716.2 1151.9 1714.8 1151.2 1711.1 1154.8 1711.9 1158.8 1709.9 1160.9 1707.8 1160.9 1706.2 1158.2 1706.1 1155.6 1708 1145.4 1708 1141.6 1710 1137.4 1708 1134.2 1709.9 1130 1706.6 1130 1702.4 1132 1698.6 1130.9 1695.2 1128.6 1693;1286.6 1696 1282.6 1698 1281.4 1697 1280.1 1698.2 1279.9 1699.8 1277 1702.4 1277 1705.6 1278.2 1706.9 1280.4 1708 1298.9 1707.8 1298.9 1706.2 1296.8 1704.1 1293.2 1703.9 1291.9 1701.2 1289.2 1699.9;1086.6 1697 1085.1 1698.2 1085 1701.6 1089.6 1708 1091 1706.6 1090 1701.4 1087.9 1697.2;1054.6 1700 1052.1 1702.2 1052 1704.6 1055.9 1709.2 1056.1 1712.8 1061.2 1717.9 1063.8 1717.9 1064 1712.4 1062 1710.6 1062.9 1709.2 1061.1 1708.8 1057.9 1702.2;1163.6 1700 1162 1701.4 1162 1706.6 1164.6 1708 1166.9 1705.8 1167 1702.4;1179.6 1700 1177 1702.4 1177 1704.6 1178.2 1705.9 1184.8 1709.1 1185.2 1710.9 1196.8 1713.1 1197.1 1714.8 1199.4 1717 1201.9 1715.8 1202.1 1714.2 1204.2 1712.1 1210.6 1712 1211.4 1711 1217.6 1711 1218.6 1712 1221 1708.6 1220.9 1706.2 1217.6 1704 1204.4 1705 1202.8 1703.1 1201.4 1703 1198.8 1705.9 1194.4 1706 1193.8 1705.1 1188.2 1703.9 1184.8 1700.1;1387.6 1703 1386.6 1704 1378.2 1705.1 1376.8 1706.9 1373.2 1708.1 1372.1 1710.8 1376.8 1713.1 1377.1 1714.8 1379.4 1717 1384.6 1717 1386.2 1718.9 1388.6 1719 1392.8 1716.9 1393.1 1715.2 1394.8 1714.9 1395.9 1712.8 1395.9 1710.2 1390.1 1705.8 1389.8 1703.1;1120.4 1705 1122.8 1705.1 1122.4 1707 1127.8 1706.1 1129.9 1708.8 1128.6 1710 1118.2 1709.9 1118.1 1708.2;1335.6 1704 1334 1705.4 1335 1707.4 1334.2 1711.9 1337.6 1712 1338.4 1713 1345.6 1713 1346.4 1712 1350.9 1712.8 1350.8 1711.1 1348.1 1710.8 1348 1706.4 1346.8 1705.1;1233.6 1710 1232.1 1711.2 1232.2 1712.9 1235.8 1712.1 1237.4 1715 1239.6 1715 1240.9 1713.8 1241 1711.4 1239.8 1710.1 1234.4 1711;1277.6 1710 1276 1711.4 1275.9 1719.8 1273.2 1721.1 1272 1723.4 1272 1733.6 1270.8 1734.9 1244.2 1734.9 1243 1733.6 1244 1732.6 1244 1721.4 1243 1720.6 1244 1717.4 1242.6 1716 1234.8 1719.9 1232.2 1720.1 1228.1 1723.2 1227.8 1733.9 1226.1 1733.8 1225.9 1729.2 1224.4 1729 1222.8 1731.9 1220.1 1733.2 1220.1 1734.8 1227.2 1739.9 1230.8 1740.1 1234.2 1744.9 1238.6 1743 1239.4 1744 1242.8 1744.1 1245.4 1746 1252.6 1746 1254.4 1748 1257.2 1744.1 1259.6 1744 1260.4 1743 1287.8 1741.9 1287.8 1740.1 1282.2 1738.9 1280 1734.6 1280.1 1727.2 1281.4 1726 1286.8 1725.9 1287 1724.4 1281.4 1724 1280.1 1722.8 1280 1711.4;1285.6 1710 1284 1711.4 1284 1720.6 1286.6 1722 1288 1720.6 1288 1711.4;1090.6 1711 1089.9 1716.8 1088.2 1717.1 1087 1718.6 1092 1721.4 1092 1725.6 1090 1728.4 1090 1732.6 1092 1735.4 1092 1737.6 1090.8 1738.9 1085.2 1736.9 1082.8 1732.1 1080.2 1732.1 1078.9 1734.8 1077.4 1735 1075.8 1732.1 1073.2 1731.9 1070.6 1729 1064.1 1733.2 1064 1736.6 1065.1 1738.8 1067.4 1740 1073.6 1740 1078.4 1743 1082.8 1742.1 1089.2 1751.9 1094.6 1752 1095.4 1751 1098.9 1750.8 1099 1747.4 1097.6 1746 1096.2 1746.1 1094.6 1748 1092 1746.6 1094.1 1742.2 1095.9 1740.8 1096 1734.4 1097 1733.6 1095.9 1729.2 1093 1727.4 1095.9 1725.8 1096.1 1721.2 1098.8 1719.9 1100 1717.4 1098.6 1716 1092.2 1715.9 1092 1711.4;978.4 1725 979.4 1726 986.6 1726 988.9 1727.2 989 1733.6 987.1 1734.2 986.8 1735.9 978.4 1735 977.1 1733.8 977 1726.4;2012.4 1726 2017.6 1726 2018.9 1727.2 2019 1733.6 2017.8 1734.9 2012.4 1735 2011.1 1733.8 2011 1727.4;930.6 1729 930 1732.6 931.2 1733.9 934.6 1734 935.9 1732.8 934.8 1730.1;1510.6 1735 1509 1736.4 1510 1737.4 1510.1 1740.8 1511.4 1742 1515.8 1741.9 1517 1740.6 1516.9 1737.2 1513.8 1735.1;877.4 1741 879.6 1741 880.4 1742 890.6 1742 891.6 1741 892.9 1742.2 891.9 1750.8 886.8 1755.9 880.4 1757 878.1 1754.8 878.1 1752.2 879.9 1750.8 880 1749.4 876 1743.6;993.4 1742 1003.6 1742 1004 1743.6 1001.8 1745.9 997.4 1746 996.8 1745.1 994.2 1744.9 993 1743.6;932.6 1744 931.6 1745 925.4 1745 924.1 1746.2 925 1754.6 926.2 1755.9 928.8 1755.9 930.9 1753.8 931.1 1750.2 935.9 1745.8 934.8 1744.1;1219.6 1760 1218.6 1761 1213.4 1761 1212 1762.4 1212.1 1764.8 1214.8 1766.1 1217.4 1769 1220.8 1768.9 1222.9 1766.8 1223.1 1765.2 1224.8 1764.9 1227 1762.6 1225.8 1760.1;962.6 1761 960.8 1762.9 957.2 1764.1 956 1766.6 960.9 1770.2 961 1772.6 962 1773.4 961.1 1774.8 964.9 1778.2 966.1 1781.8 968.6 1784 970 1782.6 970 1777.4 968 1774.6 968 1767.4;1042.6 1764 1038.8 1767.9 1037.1 1768.2 1037.1 1769.8 1040.2 1771.9 1043.8 1772.1 1045.2 1773.9 1051.8 1776.1 1053 1777.4 1052.1 1778.8 1054.8 1779.1 1056 1781.4 1057 1797.6 1055.1 1799.2 1054.8 1800.9 1053.1 1801.2 1053.9 1802.8 1052.1 1804.2 1051.9 1806.8 1050 1809.4 1051.2 1811.9 1054.6 1812 1058.8 1809.9 1063 1805.6 1062 1797.4 1060 1794.6 1060.1 1789.2 1063 1787.6 1062 1785.6 1062 1777.4 1059.9 1773.2 1055.1 1769.8 1055 1766.4 1056 1765.4 1054.8 1764.1 1050.4 1765 1049.6 1764;1130.6 1768 1129 1769.4 1130.2 1771.9 1138.8 1772.1 1141.4 1776 1146.6 1776 1147.9 1774.8 1148 1770.4 1146.8 1769.1 1145.4 1770 1142.6 1768;1105.6 1992 1102.6 1996 1097.2 1993.1 1096 1994.4 1096 1998.6 1097.2 1999.9 1114.6 2000 1119.9 1997.8 1116.1 1994.8 1114.8 1992.1;1057.6 1994 1051.6 1997 1047.2 1997.1 1043.8 1999.9 1037.2 2001.1 1035.9 2003.8 1033.8 2005.9 1032.1 2006.2 1032.1 2007.8 1034 2009.4 1034 2014.6 1031.1 2017.8 1034.4 2020 1037.8 2019.9 1041.2 2016.1 1043.9 2014.8 1045.2 2012.1 1047.9 2010.8 1048.1 2009.2 1053.2 2004.1 1056.8 2002.9 1060.2 1999.1 1063.8 1998.9 1062.8 1996.1 1061.2 1996.9;1130.6 2000 1126 2005.4 1127.2 2007.9 1130.6 2008 1131.9 2009.2 1131.9 2010.8 1129.1 2012.2 1129.1 2013.8 1130.4 2015 1137.8 2014.9 1141.9 2010.8 1142.9 2007.2 1140.9 2003.2 1137.8 2000.1";
      private static const WATER_LIGHT:String = "1755.2 0 1746.1 8.4 1746 13.2 1744.1 14.4 1743.9 17.6 1738.1 22.4 1738 27.2 1736.1 28.4 1736 33.2 1734.1 34.4 1733.9 37.6 1723.6 47.9 1718.4 48.1 1715.2 52 1690.4 52.1 1686.1 56.4 1685.9 61.6 1680.4 62.1 1674 70.8 1674.1 73.6 1677.9 76.4 1678.1 79.6 1680 80.8 1680 85.2 1678 86.8 1678 93.2 1680 95.2 1674.1 100.4 1674 103.2 1675.9 104.4 1676.1 109.6 1686 118.8 1685.9 127.6 1684.1 128.4 1683.9 131.6 1680 136.8 1679.9 141.6 1676 146.8 1676 151.2 1677.9 152.4 1678.1 155.6 1682.8 160 1685.6 159.9 1687.9 157.6 1688 150.8 1690 149.2 1689.9 144.4 1686 143.2 1686 138.8 1688 137.2 1688.1 128.4 1691.9 125.6 1692.1 122.4 1694.4 120.1 1697.6 119.9 1704.4 112.1 1711.6 109.9 1715.9 105.6 1714 88.8 1717.9 85.6 1718 78.8 1720.4 76.1 1731.2 76 1732.4 74.1 1735.6 73.9 1739.9 69.6 1740.1 66.4 1743.2 64 1744.4 65.9 1749.6 66.1 1758.4 75.9 1767.6 76.1 1771.9 80.4 1772.1 85.6 1774.8 88 1777.6 86.1 1780 88.8 1775.6 95.9 1770.8 96 1768.1 98.4 1767.9 103.6 1762.1 108.4 1761.9 115.6 1758.1 118.4 1757.9 123.6 1754.1 126.4 1753.9 129.6 1749.2 134 1736.1 134.4 1735.9 145.6 1730.1 146.4 1730 151.2 1728.1 152.4 1728 157.2 1726 158.8 1727.9 169.6 1720 174.8 1720.1 177.6 1728.4 185.9 1746 190.8 1744 192.8 1744 209.2 1742.1 210.4 1741.9 213.6 1734.4 216.1 1728 222.8 1728 235.2 1724 241.2 1727.9 246.4 1728.1 251.6 1732.8 256 1737.2 256 1738.8 254 1745.2 256 1750.8 252 1761.2 252 1762.4 250.1 1765.9 249.6 1766.1 246.4 1768 245.2 1768.1 236.4 1773.9 231.6 1774 226.8 1777.9 223.6 1778.1 218.4 1782.4 214.1 1789.6 211.9 1790.1 204.4 1793.6 203.9 1795.9 201.6 1795.9 198.4 1794 197.2 1794 190.8 1795.9 189.6 1796 184.8 1797.9 183.6 1798.1 180.4 1801.9 177.6 1802.4 174.1 1805.9 173.6 1806.4 170.1 1809.6 169.9 1810.8 168 1819.2 168 1820.8 166 1829.2 166 1830.4 167.9 1833.2 168 1835.9 165.6 1836.4 160.1 1845.6 160.1 1848 163.2 1846.1 164.4 1846 169.2 1844.1 170.4 1844 173.2 1853.9 182.4 1854.1 187.6 1860.8 192 1881.6 192.1 1883.9 194.4 1884 199.2 1886 201.2 1883.2 204 1866.8 204 1864.1 206.4 1866.4 209.9 1871.6 210.1 1876 214.8 1873.6 217.9 1870.4 218.1 1869.9 221.6 1868 222.8 1868.1 229.6 1872 232.8 1871.9 239.6 1866.4 240.1 1862 246.8 1862.1 253.6 1865.9 254.4 1867.9 261.6 1865.6 263.9 1860.8 264 1857.6 260.1 1854.4 259.9 1853.2 258 1848.8 258 1844.1 262.4 1843.9 265.6 1841.6 267.9 1838.4 268.1 1834.1 272.4 1833.9 275.6 1832 276.8 1832 299.2 1834.8 302 1837.9 300.4 1837.9 305.6 1834.1 306.4 1833.9 311.6 1828.1 316.4 1827.9 319.6 1819.6 327.9 1814.1 328.4 1813.9 335.6 1808.4 336.1 1806.1 338.4 1806 347.2 1804.1 348.4 1804 353.2 1802.1 354.4 1800 361.2 1801.9 362.4 1802 369.2 1803.9 370.4 1804.1 373.6 1808 376.8 1808 385.2 1806.1 386.4 1804 393.2 1810.4 399.9 1813.6 400.1 1815.9 402.4 1813.9 409.6 1808.4 409.9 1807.9 406.4 1803.6 402.1 1798.4 402.1 1798 407.2 1799.9 409.6 1792.1 414.4 1792 421.2 1789.6 423.9 1778.4 424.1 1776.1 426.4 1775.6 429.9 1768.4 430.1 1761.6 437.9 1744.8 440 1743.6 441.9 1740.4 442.1 1737.2 446 1732.4 445.9 1731.9 442.4 1729.6 440.1 1726.4 440.1 1718.1 446.4 1717.9 451.6 1715.2 454 1712.1 451.6 1711.9 448.4 1706.8 444 1697.6 453.9 1694.4 454.1 1691.9 461.6 1687.6 465.9 1684.4 466.1 1682.1 468.4 1682.1 471.6 1684 472.8 1683.9 477.6 1682.1 478.4 1681.9 481.6 1674 488.8 1674 497.2 1672 498.8 1672 519.2 1674 520.8 1674 529.2 1672.1 530.4 1672 533.2 1673.9 534.4 1674.1 537.6 1675.9 538.4 1676.1 541.6 1677.9 542.4 1682.4 553.9 1685.6 554.1 1686.8 556 1689.6 555.9 1690.8 554 1697.2 554 1698.8 556 1707.2 556 1708.4 559.9 1715.2 560 1721.9 564.4 1721.9 567.6 1718.1 570.4 1717.9 573.6 1716.1 574.4 1715.9 579.6 1712 582.8 1716.8 588 1729.6 587.9 1736.4 580.1 1741.2 580 1742.4 578.1 1745.6 577.9 1746.1 574.4 1750.4 570.1 1759.6 569.9 1760.4 568.1 1767.6 565.9 1768.8 562 1773.2 562 1774.4 563.9 1777.2 564 1782.4 560.1 1785.6 559.9 1788 557.2 1788.1 550.4 1790.8 548 1809.6 548.1 1817.9 554.4 1818.4 561.9 1821.6 562.1 1824.4 565.9 1829.2 566 1830.8 568 1833.6 567.9 1834.8 566 1841.2 566 1842.4 567.9 1847.2 568 1848.8 570 1855.6 568.1 1858.8 572 1867.2 572 1868.4 570.1 1871.2 570 1872.8 574 1881.6 572.1 1885.9 576.4 1886.1 579.6 1896 586.8 1895.9 599.6 1891.6 603.9 1888 604.8 1888.1 607.6 1893.6 608.1 1898 614.8 1897.9 617.6 1894 622.8 1894.1 627.6 1897.6 628.1 1899.9 630.4 1900.4 637.9 1913.2 636 1919.9 642.4 1919.9 647.6 1915.6 651.9 1912.4 652.1 1912.4 653.9 1917.2 654 1918.4 652.1 1921.6 652.1 1922.4 653.9 1929.6 656.1 1931.9 658.4 1931.9 661.6 1929.2 664 1926.4 663.9 1925.2 662 1918.4 662.1 1917.9 665.6 1914.4 666.1 1913.9 669.6 1910.4 670.1 1907.6 673.9 1898.8 674 1897.6 675.9 1894.4 676.1 1892 678.8 1891.9 687.6 1887.6 691.9 1878.4 689.9 1877.2 688 1870.4 687.9 1866 683.2 1866 674.8 1867.9 673.6 1868 668.8 1869.9 667.6 1870 664.8 1862.4 663.9 1862.1 658.4 1865.6 657.9 1866.8 656 1871.2 656 1874.4 659.9 1879.6 659.9 1880.4 658.1 1883.9 657.6 1883.9 650.4 1880.4 649.9 1879.2 648 1873.2 652 1866.4 649.9 1865.9 646.4 1864 645.2 1863.9 636.4 1860.4 635.9 1859.2 634 1854.8 634 1853.6 637.9 1850.4 638.1 1848.1 640.4 1847.9 647.6 1842.4 651.9 1840.1 649.6 1839.9 646.4 1838.1 645.6 1838 642.8 1839.9 641.6 1840.1 636.4 1843.9 633.6 1843.9 626.4 1841.6 624.1 1838.4 623.9 1837.6 622.1 1834.4 621.9 1833.2 620 1830.4 620.1 1829.2 622 1824.8 622 1821.6 618.1 1814.8 618 1813.6 616.1 1810.8 616 1805.2 620 1794.4 620.1 1791.6 623.9 1786.4 624.1 1781.6 631.9 1776.8 630 1775.6 631.9 1770.4 632.1 1768.1 634.4 1767.6 637.9 1760.1 638.4 1760.1 641.6 1764 646.8 1764.1 653.6 1768 658.8 1768 663.2 1765.6 665.9 1762.4 665.9 1761.2 664 1750.4 664.1 1745.6 671.9 1742.4 672.1 1741.6 673.9 1738.4 674.1 1736.8 676 1736 670.8 1738 669.2 1737.9 664.4 1735.2 662 1733.6 663.9 1730.4 664.1 1728 666.8 1728 683.2 1730.4 685.9 1733.6 686.1 1736 689.2 1734.1 690.4 1733.6 693.9 1728.4 695.9 1718 685.2 1719.9 683.6 1720.1 680.4 1724 677.2 1724 666.8 1722.1 665.6 1721.9 662.4 1714.8 662 1713.6 663.9 1708.8 664 1707.6 665.9 1704.8 666 1700 661.2 1700 652.8 1701.9 651.6 1702 648.8 1698.4 647.9 1698 644.8 1700.4 642.1 1703.6 641.9 1708 637.2 1704 631.2 1704 620.8 1707.9 617.6 1708 604.8 1709.9 603.6 1711.9 598.4 1702.4 595.9 1695.6 588.1 1686.4 587.9 1684.1 585.6 1684 580.8 1682.1 579.6 1681.9 576.4 1675.6 570.1 1668.4 567.9 1664.1 563.6 1664 556.8 1662 555.2 1662 550.8 1664 549.2 1664 542.8 1660 537.2 1659.9 522.4 1656 519.2 1655.9 494.4 1651.2 490 1648.1 490.4 1647.9 493.6 1645.6 495.9 1640.8 496 1639.2 498 1634.4 497.9 1629.2 494 1620.8 494 1615.6 497.9 1612.4 498.1 1608.1 502.4 1608.1 521.6 1610.8 524 1612.8 522 1617.6 522.1 1622 526.8 1622 533.2 1620.1 534.4 1619.9 539.6 1614.1 544.4 1613.9 549.6 1601.6 561.9 1598.4 560.1 1584.1 574.4 1583.9 577.6 1576.1 584.4 1575.9 587.6 1574.1 588.4 1573.9 595.6 1566.4 598.1 1560.1 604.4 1559.9 607.6 1558 608.8 1558 615.2 1556 616.8 1556.1 621.6 1558.4 623.9 1561.6 624.1 1562.4 625.9 1565.6 626.1 1566.8 628 1568.4 626.1 1571.6 626.1 1575.9 630.4 1576 635.2 1573.2 638 1568.8 638 1566.8 636 1565.6 637.9 1562.4 638.1 1561.9 641.6 1558.4 642.1 1557.9 645.6 1554.1 646.4 1552 657.2 1556.8 662 1559.6 661.9 1560.8 660 1565.2 660 1566.8 662 1573.2 662 1574.8 660 1585.2 660 1587.9 662.4 1589.9 671.6 1588.1 672.4 1587.9 675.6 1570.1 692.4 1570.4 705.9 1577.6 705.9 1578.1 702.4 1583.9 697.6 1584.1 694.4 1586.4 692.1 1589.6 691.9 1592.4 688.1 1599.2 688 1600.4 686.1 1603.2 686 1604.4 687.9 1609.2 688 1611.9 690.4 1611.9 693.6 1610 694.8 1610 707.2 1616 712.8 1616 723.2 1614.1 724.4 1614 729.2 1612.1 730.4 1612 733.2 1615.9 736.4 1616.1 741.6 1619.9 744.4 1620 753.2 1623.9 756.4 1624 761.2 1626.4 763.9 1637.2 764 1638.4 765.9 1645.2 766 1646.8 768 1669.2 768 1674.8 764 1677.6 764.1 1679.9 766.4 1680 771.2 1677.6 773.9 1670.4 774.1 1665.6 779.9 1658.4 780.1 1653.6 785.9 1651.2 784 1646.1 784.4 1645.9 793.6 1642.4 794.1 1641.9 797.6 1638.4 798.1 1637.9 801.6 1636 802.8 1636 825.2 1639.9 830.4 1640.1 833.6 1641.9 834.4 1642.1 837.6 1643.9 838.4 1644.1 845.6 1659.9 860.4 1660.1 865.6 1668 872.8 1667.9 891.6 1666.1 892.4 1663.9 899.6 1657.6 905.9 1654.4 906.1 1653.9 909.6 1652 910.8 1652.1 913.6 1654 914.8 1653.9 917.6 1652 918.8 1652 925.2 1655.9 930.4 1656.1 933.6 1658.8 936 1663.6 935.9 1670.8 926 1675.2 926 1676.8 928 1687.6 928.1 1695.9 936.4 1696 943.2 1697.9 944.4 1698.1 947.6 1702.4 951.9 1709.2 952 1711.9 954.4 1711.6 959.9 1704 958.8 1704 969.2 1708 974.8 1708 997.2 1706.1 998.4 1705.9 1001.6 1702.4 1002.1 1701.2 1004 1684.4 1003.9 1680.1 999.6 1680 990.8 1676.1 987.6 1673.9 980.4 1669.6 976.1 1666.4 975.9 1663.6 972.1 1658.1 971.6 1657.9 964.4 1654 961.2 1655.9 952.4 1653.6 950.1 1650.4 949.9 1643.6 942.1 1634.1 941.6 1636 939.2 1636.1 926.4 1640.4 922.1 1643.9 921.6 1646 906.8 1648 905.2 1647.9 902.4 1646 901.2 1646 894.8 1644 893.2 1643.9 878.4 1641.2 876 1612.4 875.9 1605.6 868.1 1598.4 865.9 1597.9 862.4 1594.4 861.9 1584.1 851.6 1581.9 844.4 1574.1 839.6 1574.1 836.4 1576 835.2 1576 826.8 1574.1 825.6 1573.9 822.4 1572.1 821.6 1571.9 818.4 1568 813.2 1569.9 811.6 1570.1 808.4 1573.9 805.6 1573.9 800.4 1568.4 799.9 1565.2 796 1562.4 796.1 1551.6 807.9 1546.8 808 1545.2 810 1538.8 810 1537.6 808.1 1532.8 808 1531.6 806.1 1528.4 805.9 1527.6 804.1 1520.4 803.9 1509.6 792.1 1506.4 791.9 1505.2 790 1500.4 790.1 1500.1 793.6 1504 797.2 1498.1 802.4 1500 804.8 1500 809.2 1494 814.8 1494 821.2 1492 822.8 1493.9 833.6 1491.6 835.9 1488.8 836 1485.6 832.1 1482.4 832.1 1482.1 839.6 1495.2 840 1500.4 836.1 1505.2 836 1506.4 834.1 1509.6 833.9 1510.4 832.1 1521.2 832 1522.4 830.1 1527.6 829.9 1530.4 826.1 1533.6 826.1 1535.9 828.4 1536.1 831.6 1537.9 832.4 1537.9 835.6 1536.1 836.4 1535.9 839.6 1533.6 841.9 1528 842.8 1528.1 849.6 1532 852.8 1532 863.2 1526.1 868.4 1528 875.2 1524.1 878.4 1523.9 881.6 1522.1 882.4 1520.1 887.6 1524.8 892 1529.2 892 1531.9 889.6 1532 874.8 1535.9 869.6 1536.1 862.4 1538.8 860 1545.6 860.1 1548 862.8 1548.1 873.6 1549.9 874.4 1550.1 877.6 1551.9 878.4 1552.1 881.6 1554.4 883.9 1557.6 884.1 1562.8 888 1565.6 887.9 1566.8 886 1571.2 886 1572.4 887.9 1577.2 888 1578.8 890 1585.6 890.1 1586.4 891.9 1597.6 896.1 1603.9 902.4 1604.8 906 1607.9 905.6 1608.4 902.1 1611.6 902.1 1613.9 904.4 1614 907.2 1608 913.2 1613.9 918.4 1613.9 921.6 1608.4 925.9 1605.6 922.1 1602.1 921.6 1601.6 918.1 1598.4 917.9 1592.1 911.6 1591.6 904.1 1586.4 904.1 1584 906.8 1584.1 909.6 1588 914.8 1586 916.8 1586 923.2 1591.9 926.4 1592 931.2 1594 933.2 1588.4 934.1 1585.9 941.6 1577.6 949.9 1574.4 950.1 1571.2 956 1568.4 955.9 1565.2 952 1560.4 952.1 1556.8 956 1555.6 954.1 1550.8 954 1548.1 951.6 1547.6 946.1 1542.8 946 1541.6 944.1 1536.8 944 1535.2 942 1522.8 942 1519.9 951.6 1516.1 954.4 1515.9 957.6 1513.6 959.9 1510.8 960 1509.2 958 1502.4 957.9 1496.1 951.6 1496.1 948.4 1498 947.2 1497.6 942.1 1494.4 941.9 1493.2 940 1478.8 940 1477.6 938.1 1474.4 937.9 1472 935.2 1472 930.8 1474 928.8 1472.1 927.6 1471.9 924.4 1464.1 925.6 1464 920.8 1460.1 915.6 1459.9 910.4 1448.1 899.6 1447.9 896.4 1436.1 885.6 1435.9 882.4 1430.1 877.6 1430 872.8 1428 871.2 1428 860.8 1435.9 855.6 1435.9 850.4 1430.8 850 1428.4 851.9 1419.6 842.1 1416.4 841.9 1413.6 838.1 1410.4 837.9 1409.9 834.4 1408 833.2 1407.9 826.4 1394.1 813.6 1393.9 810.4 1392 809.2 1392 802.8 1393.9 801.6 1394.1 798.4 1397.6 797.9 1398.1 794.4 1399.9 793.6 1400.1 786.4 1402.4 784.1 1405.2 784 1407.9 786.4 1408.4 789.9 1412 789.2 1412 778.8 1408.1 775.6 1408 770.8 1406 769.2 1406.1 766.4 1409.9 763.6 1410 760.8 1404.1 755.6 1404 748.8 1400.1 743.6 1400 736.8 1398 735.2 1399.9 733.6 1400 730.8 1396.1 727.6 1396 724.8 1400.4 720.1 1405.2 720 1407.9 717.6 1408.1 710.4 1411.9 707.6 1412.1 704.4 1414 703.2 1413.9 696.4 1401.2 684 1398.4 684.1 1397.2 686 1380.8 686 1379.2 684 1366.8 684 1361.6 687.9 1358.4 688.1 1357.6 689.9 1354.4 690.1 1353.2 694 1346.4 693.9 1341.2 688 1336.8 688 1334.1 690.4 1333.9 693.6 1332 694.8 1331.9 699.6 1328 704.8 1328.1 707.6 1330 708.8 1330 715.2 1328 716.8 1325.9 731.6 1320.8 732 1318.4 730.1 1316.1 732.4 1316 737.2 1323.2 738 1324.8 736 1333.2 736 1334.4 737.9 1337.6 738.1 1338.1 741.6 1340 742.8 1339.9 751.6 1329.6 761.9 1326.4 762.1 1322.1 766.4 1321.9 769.6 1320.1 770.4 1319.9 773.6 1317.6 775.9 1306.8 776 1305.2 778 1294.4 776.1 1294 783.2 1296 785.2 1293.2 788 1278.8 788 1276.1 785.6 1275.6 782.1 1272.4 782.1 1270.1 784.4 1269.9 787.6 1265.6 791.9 1258.8 792 1255.6 795.9 1250.4 796.1 1250.1 801.6 1253.9 806.4 1254.4 811.9 1257.6 812.1 1258.8 814 1263.2 814 1265.2 812 1270.4 815.9 1277.2 816 1278.4 814.1 1283.6 813.9 1287.9 809.6 1288.1 806.4 1290.4 804.1 1292.8 806 1297.6 805.9 1298.1 802.4 1300.8 800 1311.2 800 1314.8 804 1337.2 804 1342.8 800 1344.8 802 1349.6 800.1 1352 802.8 1352.1 813.6 1356 816.8 1356.1 827.6 1365.2 828 1368 830.8 1367.9 839.6 1365.6 841.9 1360 842.8 1360.1 845.6 1370 852.8 1368 854.8 1368.1 857.6 1370 858.8 1369.9 863.6 1366.4 864.1 1364.1 866.4 1364 871.2 1362.1 872.4 1362 875.2 1379.9 892.4 1376.1 899.6 1381.6 900.1 1383.9 902.4 1384 911.2 1386.8 914 1388.8 912 1413.2 912 1416.8 908 1418.4 909.9 1421.6 910.1 1422.1 913.6 1424 914.8 1422 916.8 1422 921.2 1423.9 922.4 1424 925.2 1415.6 931.9 1404.8 932 1399.2 936 1386.8 936 1384.1 938.4 1383.6 941.9 1374.1 942.4 1373.9 953.6 1371.6 955.9 1366.1 956.4 1366.1 961.6 1370.4 965.9 1373.6 966.1 1374.4 967.9 1385.6 972.1 1386 977.2 1381.2 982 1375.2 978 1372.4 978.1 1370.1 980.4 1370.1 983.6 1374.4 987.9 1377.9 988.4 1378 993.2 1375.6 995.9 1372.4 995.9 1367.2 992 1360.8 992 1356.1 998.4 1356.1 1009.6 1358.8 1012 1361.6 1011.9 1362.8 1010 1367.6 1010.1 1369.9 1012.4 1369.9 1015.6 1365.2 1020 1358.8 1020 1357.2 1018 1352.8 1018 1351.6 1019.9 1348.8 1020 1346.8 1018 1344.1 1020.4 1346.4 1023.9 1349.9 1024.4 1350.1 1031.6 1353.6 1032.1 1355.9 1034.4 1355.9 1041.6 1353.6 1043.9 1350.4 1043.9 1345.6 1038.1 1342.4 1039.9 1334.8 1032 1333.6 1033.9 1330.1 1034.4 1329.6 1037.9 1326.4 1038.1 1323.6 1041.9 1320.4 1042.1 1319.6 1043.9 1317.2 1042 1312.4 1042.1 1312 1047.2 1313.9 1048.4 1313.9 1051.6 1312.1 1052.4 1307.9 1063.6 1304.1 1066.4 1304 1071.2 1300.1 1074.4 1299.9 1079.6 1292.1 1086.4 1291.9 1093.6 1286.8 1094 1285.6 1090.1 1280.1 1090.4 1282 1093.2 1280.1 1094.4 1279.9 1099.6 1270 1108.8 1270 1115.2 1268 1116.8 1269.9 1125.6 1262.4 1126.1 1260 1133.2 1262.8 1136 1264.8 1134 1269.2 1134 1270.8 1136 1287.6 1135.9 1288.1 1130.4 1290.4 1128.1 1293.6 1127.9 1294.4 1126.1 1297.6 1125.9 1298.1 1122.4 1301.6 1121.9 1302.1 1118.4 1307.9 1113.6 1308.1 1108.4 1312 1105.2 1312.1 1096.4 1317.9 1091.6 1316 1086.8 1320.4 1082.1 1329.2 1082 1330.4 1080.1 1335.6 1079.9 1336.4 1078.1 1339.6 1077.9 1340.4 1076.1 1343.6 1075.9 1348.8 1072 1350.8 1074 1355.2 1074 1357.6 1072.1 1359.9 1074.4 1360 1079.2 1361.9 1080.4 1362 1085.2 1363.9 1086.4 1364.4 1089.9 1369.6 1089.9 1370.1 1086.4 1375.2 1082 1383.9 1090.4 1384.1 1093.6 1385.9 1094.4 1386.1 1097.6 1388 1099.2 1382.1 1104.4 1382.4 1107.9 1385.6 1107.9 1390.4 1102.1 1393.6 1102.1 1400.4 1109.9 1403.6 1110.1 1406.4 1113.9 1409.9 1114.4 1410.1 1117.6 1411.9 1118.4 1412.1 1121.6 1414.4 1123.9 1421.6 1120.1 1423.9 1122.4 1424.1 1127.6 1426.4 1129.9 1429.9 1130.4 1432 1137.2 1429.2 1140 1416.1 1140.4 1418.4 1143.9 1427.9 1144.4 1428 1153.2 1425.6 1155.9 1386.8 1156 1385.2 1154 1378.4 1154.1 1369.6 1163.9 1366.4 1164.1 1361.6 1169.9 1354.4 1172.1 1352.1 1174.4 1351.9 1177.6 1344.1 1182.4 1344.1 1185.6 1351.6 1185.9 1354.4 1182.1 1357.6 1181.9 1358.4 1180.1 1361.6 1179.9 1366.8 1176 1409.2 1176 1414.8 1172 1416.8 1174 1423.2 1174 1424.8 1170 1429.2 1170 1431.2 1172 1432.8 1170 1441.2 1170 1442.4 1168.1 1445.2 1168 1448 1170.8 1446 1172.8 1446.1 1177.6 1449.6 1178.1 1454.4 1183.9 1461.2 1184 1462.8 1182 1469.2 1182 1470.4 1180.1 1473.6 1180.1 1475.9 1182.4 1476.1 1185.6 1482.4 1191.9 1493.6 1194.1 1496.4 1197.9 1499.6 1198.1 1501.9 1200.4 1499.9 1211.6 1496 1214.8 1496 1221.2 1500 1227.2 1495.6 1231.9 1482.8 1232 1477.6 1237.9 1474.1 1238.4 1473.9 1241.6 1466.1 1248.4 1465.9 1251.6 1462.1 1254.4 1461.9 1257.6 1460.1 1258.4 1460 1267.2 1458 1268.8 1460 1275.2 1458.1 1276.4 1457.9 1279.6 1451.2 1286 1450 1285.2 1449.9 1280.4 1445.6 1276.1 1436.8 1276 1431.6 1272.1 1424.4 1271.9 1423.6 1270.1 1416.1 1267.6 1415.6 1262.1 1410.8 1262 1408.4 1263.9 1405.6 1260.1 1398.4 1257.9 1393.6 1252.1 1384.8 1252 1383.2 1250 1377.6 1255.9 1374.4 1256.1 1372.1 1258.4 1371.9 1263.6 1367.6 1267.9 1358.8 1268 1357.2 1270 1350.8 1270 1347.6 1266.1 1338.8 1266 1337.6 1264.1 1332.4 1263.9 1328 1259.2 1332 1253.2 1331.9 1246.4 1324.8 1246 1323.2 1244 1322 1244.8 1322 1249.2 1323.9 1250.4 1324 1253.2 1321.6 1255.9 1312.8 1256 1307.2 1260 1298.4 1260.1 1297.9 1269.6 1293.6 1273.9 1290.1 1274.4 1290 1279.2 1309.2 1280 1311.9 1282.4 1312 1303.2 1307.2 1308 1286.8 1308 1284.1 1310.4 1284 1337.2 1289.2 1338 1290.8 1336 1297.6 1335.9 1303.9 1329.6 1304.1 1326.4 1308.4 1322.1 1311.6 1322.1 1313.9 1324.4 1313.9 1327.6 1310.1 1330.4 1309.9 1333.6 1308 1334.8 1308 1355.2 1306 1356.8 1306 1365.2 1302.1 1368.4 1301.9 1371.6 1300 1372.8 1300 1385.2 1303.9 1390.4 1304 1395.2 1300.1 1400.4 1299.9 1405.6 1297.6 1407.9 1294.4 1408.1 1286.1 1416.4 1286.1 1419.6 1289.6 1420.1 1292 1422.8 1292 1429.2 1290.1 1430.4 1289.9 1433.6 1287.6 1435.9 1282.8 1436 1281.6 1437.9 1278.4 1438.1 1276.1 1440.4 1275.9 1445.6 1271.6 1449.9 1268.4 1450.1 1264.1 1454.4 1264 1457.2 1267.9 1462.4 1268.8 1468 1273.6 1467.9 1276.8 1462 1285.2 1462 1290.8 1466 1297.2 1466 1298.4 1464.1 1303.2 1464 1306.8 1468 1309.6 1467.9 1311.9 1465.6 1312 1458.8 1308.1 1453.6 1307.9 1446.4 1304.1 1443.6 1302.1 1432.4 1307.6 1431.9 1309.9 1429.6 1310.1 1426.4 1311.9 1425.6 1312.1 1422.4 1313.9 1421.6 1312 1406.8 1315.9 1401.6 1316.1 1398.4 1317.9 1397.6 1318.1 1394.4 1325.6 1391.9 1328.8 1388 1333.6 1388.1 1335.9 1390.4 1336.4 1393.9 1339.9 1393.6 1340 1382.8 1338 1381.2 1338 1374.8 1341.9 1371.6 1342 1368.8 1338.1 1365.6 1338.1 1362.4 1342.4 1358.1 1347.6 1357.9 1356.8 1348 1359.6 1348.1 1360.8 1350 1363.6 1349.9 1364.8 1348 1371.2 1348 1374 1350.8 1371.6 1363.9 1358.1 1364.4 1358.1 1369.6 1361.6 1370.1 1362.8 1372 1369.2 1372 1374.8 1368 1389.2 1370 1392.4 1366.1 1395.6 1365.9 1396.4 1364.1 1399.6 1363.9 1404.4 1360.1 1409.6 1359.9 1412.4 1356.1 1415.6 1356.1 1418 1358.8 1416.1 1367.6 1417.9 1368.4 1418.1 1371.6 1421.9 1374.4 1422.1 1377.6 1425.9 1380.4 1426.1 1387.6 1431.9 1392.4 1432.1 1395.6 1434 1396.8 1432 1407.2 1436 1413.2 1433.6 1415.9 1430.4 1416.1 1427.6 1419.9 1420.8 1420 1419.6 1418.1 1416.8 1418 1415.2 1420 1402.8 1420 1401.2 1422 1396.8 1422 1394.8 1420 1385.2 1426 1370.8 1426 1368.8 1424 1366.1 1426.4 1368.4 1429.9 1373.6 1430.1 1377.9 1434.4 1378 1437.2 1374.1 1440.4 1373.9 1443.6 1372.1 1444.4 1367.9 1455.6 1365.6 1457.9 1362.1 1458.4 1362.1 1465.6 1365.6 1466.1 1370.4 1471.9 1381.2 1472 1386.8 1476 1389.6 1475.9 1390.4 1474.1 1393.6 1473.9 1398.8 1470 1404 1470.8 1402 1472.8 1402 1477.2 1403.9 1479.6 1397.6 1485.9 1392.4 1485.9 1391.9 1482.4 1389.2 1480 1386.4 1480.1 1384.1 1482.4 1384 1487.2 1385.9 1488.4 1386 1491.2 1384.1 1492.4 1384 1497.2 1390.4 1503.9 1393.6 1503.9 1394.4 1502.1 1401.6 1499.9 1403.9 1497.6 1404.1 1492.4 1410.4 1486.1 1413.6 1485.9 1414.8 1484 1416.8 1486 1441.2 1486 1442.8 1484 1453.2 1484 1454.8 1482 1461.6 1481.9 1462.4 1478.1 1465.6 1477.9 1466.8 1476 1471.6 1475.9 1472.8 1474 1485.6 1478.1 1486.4 1481.9 1493.2 1482 1494.4 1478.1 1497.6 1477.9 1498.8 1476 1505.6 1475.9 1508.4 1472.1 1511.6 1471.9 1515.9 1467.6 1516 1460.8 1517.9 1459.6 1518 1456.8 1513.6 1452.1 1506.1 1449.6 1506.1 1444.4 1509.6 1444.1 1510.4 1445.9 1513.6 1446.1 1518.8 1450 1524 1447.2 1523.6 1444.1 1516.8 1444 1514.1 1441.6 1514.1 1438.4 1517.9 1435.6 1518 1432.8 1514.4 1431.9 1512 1429.2 1512.1 1424.4 1520 1417.2 1519.9 1414.4 1512 1409.2 1512.1 1404.4 1516.4 1400.1 1525.2 1400 1526.4 1398.1 1533.2 1398 1534.8 1396 1543.6 1396.1 1553.9 1406.4 1556 1421.2 1560 1424.8 1559.9 1427.6 1554.1 1432.4 1554.4 1435.9 1567.6 1433.9 1568.1 1430.4 1570.8 1428 1575.6 1428.1 1576.4 1429.9 1579.6 1430.1 1581.9 1432.4 1581.9 1435.6 1580 1437.2 1583.9 1442.4 1583.9 1445.6 1581.6 1447.9 1574.8 1448 1572.1 1450.4 1572.1 1457.6 1575.6 1457.9 1578.8 1454 1581.6 1454.1 1582.8 1456 1587.2 1456 1590.8 1452 1593.9 1454.4 1593.9 1457.6 1585.6 1463.9 1578.8 1464 1573.2 1468 1562.4 1468.1 1560.1 1470.4 1560 1473.2 1569.6 1474.1 1570.1 1477.6 1571.9 1478.4 1570 1480.8 1569.9 1485.6 1568 1486.8 1568 1493.2 1569.9 1494.4 1570.1 1499.6 1572.4 1501.9 1575.6 1502.1 1576.4 1503.9 1579.6 1504.1 1584.4 1509.9 1587.6 1509.9 1589.2 1508 1591.9 1510.4 1590 1515.2 1591.9 1516.4 1592.1 1521.6 1596 1525.2 1588.8 1526 1586.1 1528.4 1586.1 1531.6 1590 1534.8 1589.9 1541.6 1583.6 1547.9 1580.4 1548.1 1577.6 1551.9 1574.4 1552.1 1573.6 1553.9 1564.8 1554 1563.6 1555.9 1560.8 1556 1556 1551.2 1555.9 1540.4 1546.4 1540.1 1540.1 1546.4 1539.9 1549.6 1537.6 1551.9 1534.4 1552.1 1533.9 1555.6 1532.1 1556.4 1532 1561.2 1534 1562.8 1534 1571.2 1532.4 1571.9 1530.8 1570 1528.1 1572.4 1528 1577.2 1526 1578.8 1526 1583.2 1527.9 1585.6 1518.8 1586 1516 1583.2 1516.1 1578.4 1517.9 1577.6 1518.4 1574.1 1521.9 1573.6 1522.1 1570.4 1524 1569.2 1523.6 1566.1 1520.4 1566.1 1514.1 1572.4 1513.9 1575.6 1512.1 1576.4 1511.9 1579.6 1508 1584.8 1506 1599.2 1514 1606.8 1514 1611.2 1512 1613.2 1515.9 1618.4 1516 1627.2 1518 1628.8 1517.9 1631.6 1515.6 1633.9 1512.1 1631.6 1511.2 1628 1509.6 1629.9 1506.4 1630.1 1505.9 1633.6 1502.4 1634.1 1501.2 1636 1497.6 1632.1 1494.4 1631.9 1492.1 1629.6 1492.1 1618.4 1496.4 1614.1 1502 1613.2 1501.9 1606.4 1498.4 1605.9 1496.1 1603.6 1496 1596.8 1494 1595.2 1494.1 1592.4 1495.9 1591.6 1496.1 1588.4 1499.9 1585.6 1500 1580.8 1502 1578.8 1499.6 1576.1 1496.8 1576 1495.6 1577.9 1492.4 1578.1 1489.6 1581.9 1486.4 1582.1 1485.9 1585.6 1484 1586.8 1488 1590.8 1488 1597.2 1486 1598.8 1486 1603.2 1487.9 1604.4 1488 1607.2 1486.1 1608.4 1485.9 1613.6 1477.2 1620 1474.1 1619.6 1473.6 1616.1 1468 1616.8 1468.4 1625.9 1483.2 1622 1487.9 1626.4 1487.9 1629.6 1485.2 1632 1468 1630.8 1468.1 1635.6 1472.4 1639.9 1479.6 1640.1 1483.9 1644.4 1483.9 1649.6 1481.2 1652 1474.4 1652.1 1471.6 1655.9 1468.8 1656 1468 1648.8 1465.6 1646.1 1458.8 1646 1456 1648.8 1456.4 1651.9 1461.6 1652.1 1463.9 1654.4 1464.1 1657.6 1467.9 1660.4 1468.1 1663.6 1470 1664.8 1470.8 1672 1473.6 1671.9 1475.9 1669.6 1476.1 1664.4 1478.8 1662 1485.6 1664.1 1490.4 1671.9 1493.6 1671.9 1495.9 1669.6 1495.9 1662.4 1490.4 1661.9 1488 1659.2 1488.1 1652.4 1491.9 1647.6 1492.1 1642.4 1494.8 1640 1497.6 1640.1 1499.9 1642.4 1502.4 1657.9 1505.9 1655.6 1506.1 1652.4 1510.4 1648.1 1515.2 1648 1516.4 1646.1 1521.2 1646 1522.4 1644.1 1525.2 1644 1526.4 1645.9 1529.6 1646.1 1537.9 1654.4 1538.1 1657.6 1540 1658.8 1537.6 1669.9 1535.2 1668 1526.1 1668.4 1526 1673.2 1528 1675.2 1525.6 1677.9 1522.1 1678.4 1524 1681.2 1521.6 1683.9 1516.4 1683.9 1514.8 1680 1509.6 1683.9 1502.8 1684 1500.1 1686.4 1500 1693.2 1505.9 1698.4 1505.9 1703.6 1498.4 1704.1 1496.1 1706.4 1495.9 1709.6 1491.6 1713.9 1488.4 1714.1 1480 1722.8 1480.1 1725.6 1484 1728.8 1484 1733.2 1482.1 1734.4 1482 1737.2 1485.9 1740.4 1486.1 1749.6 1487.9 1750.4 1488.1 1753.6 1496 1760.8 1496 1781.2 1498.4 1783.9 1501.6 1783.9 1502.4 1782.1 1506 1781.2 1504 1762.8 1500.1 1759.6 1499.9 1756.4 1498 1755.2 1498 1750.8 1499.9 1749.6 1500.1 1744.4 1504 1739.2 1502 1737.2 1502 1732.8 1503.9 1731.6 1504.1 1726.4 1506.8 1724 1508.4 1725.9 1511.2 1726 1514.4 1722.1 1517.2 1722 1519.9 1724.4 1520 1733.2 1523.9 1738.4 1524.1 1743.6 1529.9 1744.4 1530.1 1751.6 1538.4 1759.9 1541.6 1760.1 1543.9 1762.4 1548.4 1773.9 1553.2 1774 1554.4 1772.1 1557.2 1772 1559.9 1774.4 1560 1779.2 1563.9 1784.4 1564.1 1789.6 1569.9 1794.4 1570.1 1797.6 1575.2 1802 1577.9 1799.6 1578 1796.8 1572.1 1791.6 1572 1784.8 1576 1779.2 1576 1760.8 1579.9 1757.6 1580.1 1754.4 1583.9 1749.6 1584 1742.8 1587.9 1737.6 1588 1728.8 1590.4 1726.1 1613.6 1726.1 1616 1728.8 1616 1737.2 1617.9 1738.4 1618.1 1741.6 1621.6 1742.1 1622.8 1744 1627.6 1744.1 1631.9 1748.4 1634.1 1759.6 1637.2 1760 1643.9 1753.6 1646.4 1746.1 1653.2 1746 1654.8 1748 1673.2 1748 1674.4 1746.1 1677.6 1745.9 1678.4 1742.1 1685.9 1739.6 1686.1 1736.4 1688 1735.2 1688.1 1728.4 1689.9 1727.6 1690.1 1724.4 1693.9 1721.6 1694.4 1718.1 1697.6 1717.9 1698.8 1716 1725.2 1716 1726.4 1717.9 1729.9 1718.4 1730.4 1721.9 1733.9 1722.4 1734.4 1725.9 1737.9 1726.4 1742.1 1737.6 1745.6 1738.1 1750.4 1743.9 1753.6 1744.1 1755.9 1746.4 1756.1 1749.6 1766.4 1759.9 1771.6 1760.1 1774.4 1763.9 1779.6 1764.1 1782.4 1767.9 1789.2 1768 1790.4 1769.9 1797.2 1772 1802.8 1768 1821.2 1768 1822.4 1766.1 1827.2 1766 1832.4 1769.9 1835.6 1770.1 1839.9 1774.4 1840.1 1777.6 1842.4 1779.9 1849.9 1780.4 1848 1793.2 1846 1794.8 1846.4 1799.9 1849.6 1799.9 1851.9 1797.6 1856.1 1786.4 1860.4 1782.1 1869.6 1784.1 1872 1786.8 1870 1788.8 1869.9 1793.6 1866.1 1796.4 1865.9 1799.6 1864 1800.8 1864 1805.2 1866.4 1807.9 1869.6 1807.9 1875.9 1801.6 1876.1 1798.4 1879.6 1797.9 1880.4 1796.1 1893.6 1796.1 1894.4 1797.9 1897.9 1798.4 1898.1 1801.6 1901.9 1804.4 1902.1 1807.6 1905.9 1810.4 1906.1 1813.6 1913.9 1816.4 1914 1823.2 1916.4 1825.9 1923.6 1826.1 1928.8 1832 1947.6 1832.1 1956.4 1841.9 1959.6 1842.1 1960.8 1844 1973.2 1844 1976.4 1840.1 1985.2 1840 1986.8 1838 1989.6 1838.1 1990.8 1840 1995.2 1840 1996.8 1838 2001.2 1838 2002.8 1840 2045.2 1840 2048 1837.2 2048 2.8 2045.2 0;1501.2 50 1499.6 51.9 1496.4 52.1 1495.6 53.9 1492.4 54.1 1488.1 58.4 1488.4 59.9 1495.2 60 1501.2 64 1504.8 60 1509.2 60 1510.8 62 1519.2 62 1521.9 59.6 1521.6 56.1 1514.8 56 1509.6 52.1 1504.8 52 1503.6 50.1;1213.2 66 1209.6 69.9 1202.4 70.1 1202.1 75.6 1205.6 75.9 1208.8 72 1217.6 71.9 1217.9 66.4;1143.2 92 1141.6 93.9 1138.4 94.1 1137.6 95.9 1134.4 96.1 1131.6 99.9 1122.4 100.1 1115.6 107.9 1112.4 108.1 1111.9 113.6 1109.6 115.9 1106.4 116.1 1105.9 119.6 1104.1 120.4 1104 125.2 1110.4 131.9 1115.6 132.1 1120.4 137.9 1127.9 140.4 1127.9 145.6 1125.6 147.9 1122.1 148.4 1122.1 153.6 1125.6 154.1 1130.4 159.9 1133.9 160.4 1134.1 167.6 1137.6 168.1 1139.9 170.4 1140.1 173.6 1145.9 178.4 1146.1 181.6 1149.6 182.1 1151.2 184 1152.8 182 1159.6 181.9 1160.1 178.4 1166 173.2 1166 164.8 1164 163.2 1164 140.8 1165.9 139.6 1166 136.8 1164.1 135.6 1164 130.8 1161.6 128.1 1154.1 125.6 1151.6 118.1 1146.8 118 1144.1 115.6 1144.1 110.4 1148 107.2 1148 98.8;621.2 96 613.6 103.9 610.4 104.1 605.6 109.9 602.4 110.1 601.2 112 588.8 112 585.2 108 562.8 108 560.1 110.4 560.1 113.6 562.4 115.9 567.6 116.1 570.4 119.9 575.6 120.1 579.9 124.4 580 129.2 582 130.8 582 141.2 580.1 142.4 579.9 145.6 576.1 148.4 576 153.2 574 154.8 574 159.2 575.9 161.6 568.1 166.4 567.9 179.6 560.4 180.1 559.6 181.9 556.4 182.1 551.6 187.9 546.8 188 545.6 189.9 542.4 190.1 541.9 193.6 540 194.8 540.1 197.6 542.4 199.9 547.2 200 548.8 198 553.2 198 554.8 200 561.6 199.9 563.9 197.6 564.1 194.4 568.4 190.1 575.6 189.9 578.4 186.1 581.6 185.9 584.8 182 587.6 182.1 589.2 184 590.4 182.1 593.6 181.9 599.9 175.6 600.1 170.4 602.4 168.1 607.2 168 609.9 165.6 608 162.8 610.4 160.1 633.2 160 634.4 158.1 637.6 157.9 638.1 154.4 640 153.2 640.1 146.4 644.4 142.1 647.6 141.9 659.9 129.6 660 118.8 658.1 117.6 657.9 114.4 656.1 113.6 655.9 110.4 653.6 108.1 644.8 108 639.2 104 637.2 106 632.4 105.9 631.9 102.4 625.6 96.1;527.2 100 520.1 104.4 520.4 107.9 533.9 107.6 533.9 104.4;543.2 104 542 104.8 542.4 107.9 547.6 108.1 552.8 112 555.9 109.6 555.9 106.4 553.6 104.1;493.2 112 486.1 116.4 488.4 119.9 492.4 116.1 495.9 115.6 495.9 112.4;1319.2 130 1316 134.8 1318 136.8 1318 141.2 1314.1 144.4 1314.8 146 1324 145.2 1324 130.8;469.2 138 464.1 142.4 464.4 145.9 467.6 145.9 471.9 141.6 471.9 138.4;1317.2 158 1314.1 162.4 1313.9 165.6 1310.1 168.4 1309.9 171.6 1308 172.8 1308.1 175.6 1311.9 178.4 1312.1 181.6 1314 182.8 1314 193.2 1312 194.8 1312 201.2 1318.4 205.9 1325.6 206.1 1330.4 211.9 1333.6 212.1 1335.9 214.4 1333.9 219.6 1332 220.8 1334.4 223.9 1345.2 224 1346.4 222.1 1349.6 221.9 1350.4 216.1 1353.6 215.9 1356.4 212.1 1361.6 211.9 1364.8 208 1383.6 212.1 1386.8 216 1397.6 216.1 1401.9 220.4 1402.4 223.9 1409.2 224 1411.9 226.4 1412.1 233.6 1416 236.8 1416.1 249.6 1422.4 255.9 1431.6 256.1 1435.9 260.4 1436.1 267.6 1446.4 275.9 1453.6 276.1 1458.4 283.9 1463.6 283.9 1465.9 281.6 1466.1 276.4 1470.8 272 1475.6 272.1 1480.4 277.9 1483.6 278.1 1484.8 280 1489.6 280.1 1490.8 282 1495.6 281.9 1496.4 278.1 1503.2 278 1504.8 276 1509.6 276.1 1514.8 280 1519.6 279.9 1520.4 278.1 1523.6 277.9 1525.2 276 1526.4 277.9 1533.2 278 1534.8 280 1547.6 280.1 1550 282.8 1550 291.2 1548 292.8 1548 297.2 1550 298.8 1550 303.2 1548 304.8 1548 315.2 1551.9 315.6 1552.1 308.4 1556 305.2 1556 300.8 1554 299.2 1554 292.8 1555.9 291.6 1556.1 286.4 1557.9 285.6 1558.1 282.4 1560 280.8 1552.1 275.6 1549.6 268.1 1542.1 265.6 1541.9 262.4 1540 261.2 1539.6 252.1 1532.8 252 1531.2 250 1528.4 250.1 1527.2 252 1518.4 251.9 1516 249.2 1518 247.2 1517.6 242.1 1512.4 242.1 1509.6 245.9 1506.8 246 1502.1 241.6 1501.2 238 1490.4 240.1 1485.2 248 1474.4 243.9 1471.2 240 1460.4 239.9 1457.2 236 1454.4 236.1 1449.6 241.9 1446.4 241.9 1441.6 236.1 1436.8 236 1434.1 233.6 1434 228.8 1432 227.2 1433.9 225.6 1434 222.8 1428 213.2 1429.9 204.4 1422.8 200 1420.1 202.4 1419.9 205.6 1416.4 207.9 1410.1 201.6 1410 194.8 1408.1 193.6 1407.9 190.4 1399.6 182.1 1394.8 182 1393.2 184 1384.4 183.9 1380.1 179.6 1380 174.8 1378.1 173.6 1377.9 170.4 1370.8 168 1369.9 173.6 1363.6 179.9 1354.8 180 1349.2 184 1345.6 180.1 1342.8 180 1339.6 183.9 1334.4 184.1 1330.8 188 1329.6 186.1 1326.1 185.6 1325.6 182.1 1322.4 181.9 1320.1 179.6 1320.1 176.4 1324.8 172 1331.2 172 1334.4 175.9 1337.2 176 1337.9 172.4 1333.6 168.1 1328.4 167.9 1325.6 164.1 1322.4 163.9 1320.1 161.6 1319.9 158.4;433.2 198 432 198.8 432 209.2 435.2 210 436 198.8;525.2 198 524 198.8 523.6 203.9 516 206.8 518.1 213.6 521.6 214.1 522.8 216 529.6 213.9 530.1 210.4 532 209.2 530 207.2 529.9 200.4;751.2 206 749.6 207.9 746.4 208.1 745.9 211.6 744.1 212.4 744 225.2 747.9 228.4 748.1 233.6 756.4 241.9 759.2 242 764 235.2 764 230.8 762 229.2 762 222.8 765.9 221.6 766.1 218.4 768 217.2 768 212.8 765.6 210.1 760.8 210 755.6 206.1;1940.8 208 1953.6 208.1 1954.4 209.9 1957.6 210.1 1958.1 213.6 1961.9 216.4 1962 221.2 1958.1 224.4 1958.1 229.6 1961.6 230.1 1962.8 232 1967.6 232.1 1972 236.8 1972 241.2 1968.1 246.4 1968 253.2 1965.6 255.9 1962.4 255.9 1960.1 253.6 1959.6 246.1 1954.8 246 1953.6 247.9 1950.8 248 1948.1 245.6 1947.9 236.4 1946.1 235.6 1945.9 232.4 1944 231.2 1943.9 226.4 1940.1 223.6 1940 218.8 1938 217.2 1938 210.8;507.2 212 505.6 213.9 502.1 214.4 501.6 217.9 498 218.8 498.1 223.6 502 224.8 499.9 235.6 492.8 236 491.2 238 488 235.2 489.9 233.6 489.9 230.4 483.2 224 476.8 224 471.2 228 465.2 224 458.4 224.1 455.2 228 446.8 228 445.2 226 440.4 226.1 438.1 229.6 445.9 234.4 446.4 239.9 453.2 240 454.4 238.1 459.2 238 460.1 241.6 462.8 244 482 240.8 481.6 245.9 478.4 246.1 477.6 247.9 474.4 248.1 469.6 251.9 456.8 252 452.8 248 448.1 252.4 448.1 255.6 477.2 256 478.4 254.1 483.2 254 485.2 256 490.4 250.1 495.6 249.9 502.4 242.1 505.9 241.6 506.1 238.4 516 229.2 515.9 220.4;425.2 230 424 230.8 424 235.2 426.4 237.9 435.9 237.6 435.6 234.1;439.2 252 431.2 260 420.4 258.1 418.1 260.4 418 265.2 416.1 267.6 419.2 270 424.4 264.1 433.2 264 436.4 260.1 441.6 259.9 443.9 257.6 444 254.8 440.4 253.9;1882.8 260 1887.9 260.4 1888 269.2 1890 270.8 1889.9 273.6 1888 274.8 1887.9 279.6 1886 281.2 1891.9 286.4 1892 291.2 1887.2 296 1885.6 294.1 1882.4 293.9 1876 287.2 1876.1 282.4 1884 277.2 1883.9 274.4 1880 269.2 1880 262.8;1167.2 264 1162.1 268.4 1162 277.2 1165.6 278.1 1166.1 281.6 1167.9 282.4 1168 287.2 1170 289.2 1166.1 292.4 1166 295.2 1167.2 296 1169.6 294.1 1171.9 296.4 1172 301.2 1168.1 306.4 1167.9 311.6 1160.1 316.4 1160 323.2 1162 324.8 1162.1 339.6 1169.6 342.1 1170.4 345.9 1177.2 348 1183.9 341.6 1184.1 338.4 1188 333.2 1188 322.8 1186 321.2 1188 319.2 1188 306.8 1186 305.2 1186 298.8 1188 297.2 1188 270.8 1181.2 264 1176.8 264 1175.2 266;1868.8 284 1872 286.8 1872 295.2 1866.8 300 1864 297.2 1864 288.8;341.2 306 337.6 309.9 334.1 310.4 334.4 313.9 339.6 313.9 343.9 309.6;1795.2 312 1792.1 314.4 1789.9 321.6 1786.1 322.4 1786 327.2 1793.6 330.1 1794.8 332 1801.2 332 1802.1 326.4 1807.6 325.9 1812 318.8 1809.6 316.1 1804.4 315.9 1801.6 312.1;1547.2 318 1546 318.8 1546.1 325.6 1551.6 325.9 1551.9 320.4;1267.2 328 1264.1 330.4 1264.1 333.6 1265.9 334.4 1266.4 337.9 1271.6 337.9 1271.9 330.4;1547.2 334 1544 338.8 1544.8 346 1549.6 345.9 1550.1 342.4 1552 341.2 1551.9 334.4;1854.8 344 1857.6 344.1 1859.9 346.4 1860 349.2 1852.1 354.4 1851.6 357.9 1844.4 355.9 1840.1 351.6 1842.4 348.1 1849.2 348;1832.8 352 1835.6 352.1 1838 354.8 1838 361.2 1836.1 362.4 1836 369.2 1834 370.8 1835.2 380 1830.8 380 1828.1 377.6 1828 368.8 1826 367.2 1826.1 364.4 1830 359.2 1830.1 354.4;981.2 422 979.2 424 970.8 424 969.6 425.9 966.1 426.4 966 433.2 964 434.8 964 443.2 960 446.8 960 453.2 961.9 454.4 962.1 457.6 965.9 460.4 966.1 463.6 976 472.8 976 477.2 972.1 482.4 971.9 485.6 964.4 486.1 964 491.2 975.2 492 979.9 496.4 980 505.2 981.9 506.4 982 511.2 984 512.8 984 521.2 986 522.8 986 531.2 992 536.8 992 541.2 990 542.8 990.1 549.6 993.6 550.1 1003.9 560.4 1002 562.8 1002 567.2 1005.2 568 1010.4 564.1 1017.6 563.9 1024 557.2 1023.9 554.4 1022 553.2 1022 546.8 1020 545.2 1020 536.8 1024 533.2 1024 510.8 1027.9 505.6 1028 498.8 1022.1 493.6 1021.9 486.4 1017.6 482.1 1014.4 481.9 1009.6 476.1 1006.4 475.9 1004.1 473.6 1006 471.2 1006.1 464.4 1008 462.8 1004 457.2 1003.9 446.4 1002.1 445.6 1001.6 442.1 996.8 442 994.1 439.6 993.9 436.4 992 435.2 991.9 430.4 983.6 422.1;447.2 424 445.2 426 440.4 426.1 434.1 432.4 435.6 437.9 428.8 438 427.2 440 420.8 440 419.2 438 410.4 438.1 408.1 440.4 407.9 443.6 402.1 448.4 401.9 453.6 399.6 455.9 396.4 456.1 389.6 463.9 384.4 463.9 381.2 460 364.8 460 360.8 456 360.1 465.6 367.6 466.1 366 469.2 368.8 472 381.2 472 382.8 470 387.6 470.1 389.9 472.4 390 475.2 386.4 476.1 382.1 480.4 382 487.2 388.4 493.9 395.2 494 396.8 492 411.2 492 414.4 495.9 421.6 496.1 422.1 499.6 426.8 504 445.2 504 446.4 502.1 449.2 502 450.8 504 463.2 504 464.8 506 471.6 505.9 471.9 502.4 468 499.2 468 486.8 469.9 485.6 470 478.8 471.9 477.6 472.1 474.4 474.8 472 481.6 471.9 482.8 470 487.2 470 492.4 473.9 495.6 473.9 499.9 469.6 500 462.8 498.1 461.6 497.6 458.1 494.1 457.6 489.9 446.4 482.1 441.6 481.9 438.4 480 437.2 479.9 432.4 477.6 430.1 472.4 430.1 469.2 434 462.8 434 461.6 432.1 456.8 432 454.1 429.6 453.6 424.1;1559.2 428 1556 430.8 1557.9 443.6 1552 448.8 1552.1 453.6 1554.8 456 1557.6 455.9 1559.9 453.6 1558.4 450.1 1563.6 449.9 1570 443.2 1570 436.8 1568.1 435.6 1567.9 432.4 1563.6 428.1;1836.8 444 1839.6 444.1 1842.4 447.9 1845.6 448.1 1849.9 452.4 1847.9 457.6 1843.6 461.9 1836.1 455.6;1549.2 462 1548 462.8 1548 473.2 1546 474.8 1546 481.2 1547.9 482.4 1548.1 485.6 1551.9 488.4 1552.1 491.6 1555.9 494.4 1556.1 497.6 1559.9 500.4 1560 507.2 1561.9 508.4 1562 511.2 1560.1 512.4 1559.9 515.6 1550.1 524.4 1547.9 531.6 1540.1 538.4 1539.6 541.9 1536.4 541.9 1535.6 538.1 1532.1 538.4 1532 551.2 1530 553.2 1533.2 556 1538.8 552 1540.4 553.9 1543.6 553.9 1544.8 550 1549.2 550 1550.8 552 1552.8 550 1557.2 550 1561.9 554.4 1562.1 557.6 1564.4 559.9 1567.2 560 1568.1 556.4 1575.9 549.6 1576.1 544.4 1579.9 541.6 1582.1 534.4 1585.9 531.6 1586.1 524.4 1593.6 523.9 1597.9 519.6 1598 496.8 1589.2 490 1576.4 489.9 1575.9 486.4 1574 485.2 1573.9 478.4 1562.4 477.9 1559.6 470.1 1556.4 470.1 1554.8 472 1552.1 469.6 1554 467.2 1553.9 462.4;1157.2 484 1154.1 486.4 1154 489.2 1158 492.8 1157.9 507.6 1155.6 509.9 1150.4 510.1 1146.1 514.4 1145.9 517.6 1144 518.8 1144.1 521.6 1146 522.8 1145.9 527.6 1139.6 535.9 1134.1 536.4 1134 541.2 1136 543.2 1132.1 546.4 1131.9 549.6 1130.1 550.4 1129.9 557.6 1127.6 559.9 1124.4 560.1 1120.1 564.4 1120 569.2 1118 570.8 1118.1 577.6 1119.9 578.4 1120.1 581.6 1124 584.8 1124 591.2 1120 596.8 1120 613.2 1118 614.8 1118 621.2 1121.9 626.4 1122.1 629.6 1123.9 630.4 1124.1 633.6 1126.4 635.9 1129.9 636.4 1130 641.2 1128.1 642.4 1128.1 645.6 1135.2 646 1137.9 648.4 1138 659.2 1136 660.8 1136 669.2 1140.8 674 1143.6 673.9 1144.8 672 1149.6 671.9 1151.9 669.6 1152.1 666.4 1154.4 664.1 1157.6 663.9 1161.9 659.6 1162 654.8 1160.1 653.6 1160.1 650.4 1161.9 649.6 1162.4 646.1 1165.9 645.6 1166.1 642.4 1168 641.2 1168.1 634.4 1174 631.2 1173.9 628.4 1171.6 626.1 1166.8 626 1160.1 630.4 1159.6 633.9 1154.4 633.9 1144.1 623.6 1143.9 618.4 1142.1 617.6 1141.9 614.4 1138.1 611.6 1137.9 608.4 1136 607.2 1135.9 602.4 1132 597.2 1132.1 594.4 1138.4 588.1 1145.9 585.6 1146.1 582.4 1147.9 581.6 1148.1 578.4 1150.4 576.1 1153.6 575.9 1157.9 571.6 1158 568.8 1156.1 566.4 1158.4 564.1 1163.6 563.9 1170 555.2 1169.9 552.4 1168 551.2 1168 536.8 1172 533.2 1172 508.8 1174 507.2 1174 500.8 1168.1 495.6 1167.9 490.4 1163.6 486.1;559.2 504 556.1 506.4 556 513.2 564.4 521.9 567.9 519.6 568 512.8 570.8 510 577.6 512.1 582 516.8 581.9 521.6 580.1 522.4 579.9 525.6 577.6 527.9 566.8 528 566.1 531.6 581.6 531.9 584 529.2 584.1 520.4 588 517.2 587.9 512.4 583.2 508 572.8 508 567.2 504;1511.2 532 1509.2 534 1502.4 534.1 1499.6 537.9 1496.4 538.1 1495.6 539.9 1490.8 540 1489.2 542 1482.4 542.1 1480.1 544.4 1480.1 547.6 1483.2 548 1484.4 546.1 1487.2 546 1489.2 548 1494.4 544.1 1501.2 544 1502.8 542 1505.6 542.1 1506.8 544 1511.6 543.9 1514 541.2 1512 539.2 1514 532.8;1075.2 568 1074 568.8 1074.1 573.6 1077.6 574.1 1080.4 577.9 1083.6 577.9 1083.9 574.4 1077.6 568.1;1095.2 584 1092.1 586.4 1092 589.2 1094.4 591.9 1097.2 592 1099.9 589.6 1100 586.8 1097.6 584.1;1015.2 588 1014 591.2 1017.9 594.4 1018.1 597.6 1025.6 599.9 1025.9 596.4 1021.6 592.1 1018.4 591.9 1017.6 588.1;1069.2 592 1066 594.8 1068 601.2 1065.6 603.9 1054.4 604.1 1047.2 612 1044.1 611.6 1043.6 604.1 1040.1 606.4 1040 621.2 1042.4 623.9 1047.6 623.9 1048.4 620.1 1055.6 619.9 1066.8 612 1071.6 612.1 1072.4 613.9 1075.6 614.1 1076.8 616 1081.6 616.1 1082.8 618 1087.9 617.6 1087.9 614.4 1084.1 611.6 1083.9 606.4 1081.6 604.1 1078.4 603.9 1076.1 601.6 1075.9 596.4;1105.2 596 1102.1 598.4 1102 605.2 1103.9 606.4 1104.1 609.6 1107.9 612.4 1108.1 615.6 1111.2 616 1112 612.8 1110.1 611.6 1110 608.8 1112 606.8 1110 605.2 1110 596.8;795.2 608 794 608.8 794 617.2 795.9 618.4 796.4 621.9 799.2 622 805.9 615.6 806 610.8 802.4 609.9 801.2 608;1491.2 612 1486.1 616.4 1483.9 627.6 1480.1 630.4 1477.9 637.6 1470.1 644.4 1469.9 649.6 1466.1 652.4 1466 657.2 1464 658.8 1464 665.2 1462 666.8 1462 673.2 1460 674.8 1459.9 683.6 1451.2 692 1426.8 692 1425.6 693.9 1422.1 694.4 1420.1 701.6 1428.4 709.9 1433.2 710 1434.8 708 1453.2 708 1456.4 704.1 1463.2 704 1465.9 701.6 1466.1 698.4 1468 697.2 1468 686.8 1469.9 685.6 1470 680.8 1473.9 675.6 1474.1 672.4 1475.9 671.6 1476.1 664.4 1491.9 649.6 1489.9 640.4 1488 638.8 1489.9 637.6 1490.1 634.4 1499.9 625.6 1500 620.8 1502 619.2 1501.9 616.4 1497.6 612.1;1902.8 618 1905.6 618.1 1909.9 622.4 1909.9 625.6 1907.6 627.9 1900.1 623.6 1900.1 620.4;809.2 634 804.1 638.4 804.4 643.9 813.2 644 815.9 641.6 815.9 634.4;1285.2 636 1276.1 644.4 1273.9 651.6 1270.1 654.4 1269.9 661.6 1265.6 665.9 1263.2 664 1258.8 664 1255.2 668 1244.8 668 1241.6 664.1 1238.4 663.9 1237.2 662 1232.8 662 1228.1 666.4 1227.2 670 1222.8 670 1221.2 668 1212.8 668 1209.2 664 1182.8 664 1177.2 668 1174.4 667.9 1173.2 666 1166.8 666 1165.2 668 1163.6 666.1 1160.8 666 1158 668.8 1158.1 671.6 1160 673.2 1158.1 674.4 1157.9 677.6 1150.4 680.1 1150.1 683.6 1158.4 691.9 1161.6 692.1 1162.8 694 1169.2 694 1170.8 692 1193.2 692 1194.4 693.9 1197.6 694.1 1198.1 697.6 1201.6 698.1 1202.8 700 1204.4 698.1 1207.6 697.9 1208.4 696.1 1213.2 696 1214.4 697.9 1217.6 698.1 1220.4 701.9 1223.2 702 1224.4 700.1 1229.6 699.9 1230 694.8 1231.2 694 1232.4 695.9 1237.2 696 1238.4 697.9 1241.6 698.1 1242.4 701.9 1255.2 700 1258.4 703.9 1263.6 704.1 1268.8 708 1273.2 708 1274.8 706 1281.2 706 1286.8 702 1293.6 702.1 1298.8 708 1313.6 707.9 1319.9 701.6 1320.1 696.4 1323.9 693.6 1324.1 688.4 1327.9 685.6 1328 680.8 1330 678.8 1325.6 674.1 1322.4 673.9 1321.2 672 1319.2 674 1306.8 674 1305.6 675.9 1302.4 676.1 1299.6 679.9 1294.4 680.1 1289.2 684 1287.6 682.1 1284.4 681.9 1283.6 680.1 1280.4 679.9 1279.6 678.1 1276.4 678.1 1274.8 680 1272.1 677.6 1274 675.2 1274.1 670.4 1279.9 665.6 1282.1 658.4 1286 657.2 1286 650.8 1288 649.2 1288 638.8;1936.8 678 1939.6 678.1 1942 680.8 1939.2 688 1936.4 687.9 1935.9 684.4 1934 683.2;1692.8 692 1697.6 692.1 1700 694.8 1699.9 697.6 1695.2 702 1692 699.2;387.2 700 383.2 704 381.2 702 376.4 702.1 370.1 708.4 368.1 713.6 370.8 716 372.8 714 377.2 714 382.8 718 387.2 718 388.8 716 399.2 716 400.4 717.9 403.6 717.9 401.9 708.4 392.4 707.9 388.1 703.6;1682.8 704 1685.6 704.1 1689.9 708.4 1690 711.2 1688.1 712.4 1687.9 715.6 1684.1 718.4 1683.6 721.9 1678.8 722 1677.6 720.1 1674.1 719.6 1674 716.8 1677.9 713.6 1680.1 706.4;1720.8 704 1731.2 704 1733.9 706.4 1730 729.2 1738 734.8 1736 736.8 1735.9 747.6 1733.6 749.9 1728.4 750.1 1727.2 752 1724.4 751.9 1721.6 748.1 1716.4 747.9 1715.9 744.4 1714 743.2 1714 734.8 1718 729.2 1718 724.8 1716 723.2 1716 708.8;1692.8 720 1705.6 720.1 1708 722.8 1707.9 727.6 1705.2 730 1702.4 729.9 1701.2 728 1696.4 727.9 1692.1 723.6;1285.2 728 1280 732.8 1284.4 737.9 1293.2 738 1294.4 739.9 1299.2 740 1303.9 735.6 1297.6 728.1 1294.4 728.1 1293.2 730 1286.8 730;1694.8 732 1701.6 732.1 1704 734.8 1704 741.2 1701.6 743.9 1692.8 744 1690.8 746 1692 734.8;1676.8 738 1681.6 738.1 1682.1 741.6 1683.9 742.4 1683.9 745.6 1681.6 747.9 1674.1 747.6 1674 742.8 1675.9 741.6;1581.2 738 1576.1 742.4 1575.9 745.6 1573.6 747.9 1566.8 748 1564.1 750.4 1564 757.2 1565.9 758.4 1566.1 761.6 1569.6 762.1 1570.1 765.6 1572 766.8 1572.1 785.6 1578.4 791.9 1589.2 796 1596 789.2 1596 774.8 1598 773.2 1598 764.8 1596.1 763.6 1595.9 758.4 1586.1 749.6 1585.9 740.4;457.2 750 450 756.8 450.1 763.6 456.8 770 460 767.2 456 761.2 460 757.2 459.9 750.4;1686.8 760 1693.6 760.1 1695.9 762.4 1695.9 765.6 1692.4 767.9 1689.6 764.1 1686.1 763.6;561.2 766 558.1 768.4 556.4 777.9 559.6 777.9 561.9 775.6 562.1 772.4 563.9 771.6 563.9 768.4;751.2 768 742 774.8 742 785.2 744 786.8 742 793.2 747.6 794.1 748.8 796 771.2 796 776.8 800 785.2 800 786.8 798 791.2 798 792.8 800 799.2 800 803.9 795.6 804 790.8 806.4 788.1 814 787.2 813.2 784 806.8 784 804.4 785.9 803.9 782.4 800.4 781.9 799.2 780 786.4 779.9 781.2 772 762.8 772 757.6 768.1;723.2 772 718.4 772.1 713.6 779.9 711.6 778.1 708.4 778.1 697.6 789.9 690.1 792.4 689.9 799.6 684.4 800.1 683.9 803.6 680.1 806.4 679.9 813.6 678.1 814.4 677.9 817.6 676 818.8 675.9 823.6 672 828.8 671.9 841.6 666 846.8 668 848.8 667.9 851.6 666 852.8 666.1 855.6 668 856.8 668 881.2 666 882.8 666 889.2 667.9 890.4 668 893.2 666.1 894.4 665.9 897.6 664.1 898.4 663.9 901.6 661.6 903.9 658.4 903.9 657.2 902 652.1 902.4 652 921.2 654 922.8 654 929.2 650 933.2 653.2 936 658.4 932.1 663.2 932 665.6 930.1 668 932.8 668.1 941.6 670.8 944 673.6 943.9 678.8 940 685.6 939.9 687.9 937.6 688 930.8 686.1 929.6 686 926.8 690 922.8 686.1 917.6 686 912.8 691.9 909.6 692 900.8 696 895.2 696 884.8 698 883.2 698 872.8 696 870.8 701.2 870 703.6 871.9 706 869.2 706.1 860.4 709.6 859.9 714 855.2 711.2 852 705.2 858 702.4 857.9 700 855.2 700 850.8 702 849.2 702 836.8 706 831.2 705.9 828.4 704 827.2 704.1 820.4 711.9 813.6 712.1 808.4 715.9 805.6 716.1 800.4 720.4 796.1 733.2 796 736 793.2 735.9 790.4 734 789.2 735.9 776.4 731.6 772.1 724.8 774;1083.2 788 1082 788.8 1082.4 791.9 1085.6 792.1 1088.4 795.9 1093.9 797.6 1094 792.8 1091.6 790.1;819.2 796 817.6 797.9 814.4 798.1 813.9 801.6 810.1 804.4 810 811.2 811.9 812.4 812.1 817.6 817.9 822.4 818.1 825.6 819.9 826.4 820.1 833.6 824 836.8 824.1 845.6 825.9 846.4 828.1 853.6 832 856.8 831.9 861.6 828 866.8 828 885.2 829.9 886.4 830.1 891.6 833.9 894.4 834.1 897.6 836.4 899.9 839.6 900.1 846.4 907.9 853.6 910.1 854.1 913.6 857.6 914.1 858.4 915.9 867.6 916.1 872.8 922 877.2 922 879.6 920.1 883.9 924.4 884.1 927.6 886.4 929.9 889.6 928.1 890.4 929.9 893.6 930.1 898.4 935.9 911.6 936.1 913.9 938.4 914.1 943.6 922.4 951.9 925.6 952.1 930.4 957.9 935.2 956 938.4 959.9 941.2 960 946.4 956.1 951.6 955.9 954 952.8 948 943.2 948 934.8 946 933.2 947.9 928.4 944.1 923.6 943.9 918.4 940 915.2 940 904.8 936 899.2 938 897.2 937.6 894.1 930.8 894 929.6 895.9 926.4 896.1 924.1 898.4 923.9 901.6 918 904.8 918.1 907.6 923.9 913.6 921.6 915.9 910.8 918 908 915.2 908.1 912.4 912 907.2 909.6 904.1 902.8 904 901.6 905.9 896.8 906 894.8 904 889.2 908 886.4 907.9 885.2 906 876.8 906 875.6 902.1 868.1 901.6 867.6 896.1 860.4 893.9 857.6 890.1 854.4 889.9 853.6 888.1 850.4 887.9 848.1 885.6 847.9 880.4 844.1 877.6 841.9 870.4 838 867.2 838 856.8 840 855.2 840 830.8 838 829.2 838 814.8 834.1 811.6 833.9 808.4 830.1 805.6 829.9 802.4 826.4 801.9 821.6 796.1;1139.2 800 1136 802.8 1138 804.8 1138.1 809.6 1140.4 811.9 1143.6 812.1 1146.4 815.9 1153.6 817.9 1156 815.2 1155.9 806.4 1144.4 803.9 1141.6 800.1;1207.2 800 1205.6 801.9 1202.1 802.4 1201.9 805.6 1200 806.8 1201.9 809.6 1197.6 813.9 1192 814.8 1192.1 819.6 1195.6 820.1 1203.9 828.4 1204.4 831.9 1207.9 831.6 1210.1 824.4 1214.4 820.1 1235.2 820 1237.9 817.6 1234.1 813.6 1233.9 810.4 1230.4 809.9 1221.6 800.1;1514.8 818 1519.2 818 1521.9 820.4 1521.9 823.6 1519.6 825.9 1514.8 826 1512.1 823.6 1512.1 820.4;1167.2 824 1164 826.8 1163.9 843.6 1161.2 846 1154.8 844 1152.1 846.4 1151.9 851.6 1148.1 854.4 1144 865.2 1151.2 866 1152.4 867.9 1157.2 868 1158.8 870 1167.2 870 1168.8 872 1170.8 870 1175.2 870 1176.1 873.6 1179.2 874 1185.9 867.6 1186.1 864.4 1189.9 861.6 1190.1 858.4 1191.9 857.6 1192 850.8 1196 845.2 1196 834.8 1185.6 824.1 1182.4 824.1 1179.2 828 1172.8 828 1169.6 824.1;617.2 842 616 842.8 616 849.2 617.9 850.4 618.4 853.9 629.2 854 631.9 851.6 631.9 848.4 627.6 844.1 625.2 846 620.8 846 619.9 842.4;639.2 844 636.1 846.4 636.1 849.6 642.4 855.9 645.6 855.9 648 853.2 647.9 846.4 640.8 846;627.2 860 624.1 862.4 624 867.2 626.4 869.9 629.2 870 631.9 867.6 632 862.8 629.6 860.1;639.2 864 636.1 866.4 636.1 869.6 638.4 871.9 643.6 872.1 646 874.8 645.9 877.6 640 882.8 643.2 886 651.9 877.6 652 866.8 649.2 864;1139.2 874 1133.2 880 1086.8 880 1085.2 882 1080.8 882 1078.8 880 1077.6 881.9 1074.4 882.1 1073.9 885.6 1070.4 886.1 1069.6 887.9 1062.8 888 1061.6 889.9 1058.4 890.1 1055.6 893.9 1052.4 893.9 1050.8 892 1045.6 895.9 1042.4 896.1 1040 898.8 1040 909.2 1042 910.8 1042 917.2 1040 919.2 1043.9 924.4 1044 933.2 1045.9 934.4 1046 939.2 1047.9 940.4 1048.1 943.6 1050.4 945.9 1055.2 946 1056.8 944 1079.2 944 1084.8 940 1093.2 940 1098.4 936.1 1105.6 935.9 1111.9 929.6 1112.1 924.4 1116.4 920.1 1119.6 919.9 1126.4 912.1 1137.6 911.9 1142.8 906 1147.2 906 1148.8 908 1151.6 907.9 1152.8 906 1155.6 906.1 1156.8 908 1158.8 906 1165.2 906 1167.2 908 1168.4 906.1 1171.9 905.6 1172.1 902.4 1174.4 900.1 1176.4 901.9 1179.6 901.9 1184 896.8 1180.1 891.6 1180 886.8 1178.1 885.6 1177.6 882.1 1162.8 880 1157.2 876 1146.8 876 1145.2 874;955.2 884 951.6 887.9 946.4 888.1 946 893.2 948 894.8 950.1 909.6 953.6 910.1 954.1 913.6 956 914.8 954 916.8 954.1 919.6 956 920.8 954 931.2 957.9 934.4 956 937.2 957.9 938.4 958.1 941.6 962 946.8 962.1 951.6 964.4 953.9 969.6 951.9 972.8 948 977.6 948.1 982.8 952 989.2 952 990.8 950 995.2 950 997.2 952 998.8 950 1009.2 950 1010.8 948 1023.2 948 1026.8 952 1033.2 952 1035.9 949.6 1036.1 946.4 1038 945.2 1038 940.8 1036 939.2 1036 932.8 1030.1 931.6 1030 926.8 1032 924.8 1030 923.2 1030 916.8 1026 915.2 1026 910.8 1027.9 909.6 1028 906.8 1021.6 900.1 996.8 900 985.6 892.1 980.4 891.9 978.1 889.6 977.6 884.1 968.8 886 967.2 884;1133.2 926 1126.1 932.4 1126.4 935.9 1131.2 936 1132.4 934.1 1135.9 933.6 1135.9 926.4;1509.2 938 1504 942.8 1504.1 945.6 1506.8 948 1512 943.2 1511.9 940.4;657.2 944 654 946.8 654 957.2 656.8 960 660 957.2 660 946.8;1584.8 948 1589.6 948.1 1592 951.2 1588.1 956.4 1587.9 959.6 1585.6 961.9 1582.8 962 1581.6 960.1 1578.1 959.6 1578 954.8;1534.8 950 1539.6 950.1 1540 955.2 1530.8 964 1526.1 959.6 1526 952.8 1533.2 952;679.2 950 677.2 952 670.4 952.1 668.1 954.4 668 969.2 670 970.8 669.6 975.9 664.4 975.9 662.1 973.6 661.9 970.4 658.4 969.9 657.6 968.1 650.8 968 649.9 975.6 646.4 976.1 644.1 978.4 644.1 981.6 648 986.8 647.9 989.6 646 990.8 646 995.2 649.9 998.4 650 1007.2 644 1013.2 652.4 1019.9 665.2 1018 666.8 1020 673.2 1020 678.4 1016.1 685.6 1015.9 689.9 1011.6 689.9 1008.4 688 1007.2 688 998.8 686 997.2 686 986.8 684 985.2 684 976.8 682 975.2 682 958.8 683.9 957.6 684 952.8 681.6 950.1;629.2 962 628.1 965.6 632 968.8 630 983.2 633.2 984 636 981.2 636 974.8 637.9 973.6 638 968.8 634.1 965.6 633.6 962.1;887.2 1016 881.2 1022 878.4 1021.9 877.2 1020 866.8 1020 860.1 1024.4 859.9 1029.6 858.1 1030.4 857.9 1033.6 854 1038.8 854 1047.2 860.4 1053.9 863.9 1054.4 864.1 1057.6 866.4 1059.9 869.6 1059.9 873.2 1056 874.4 1057.9 877.6 1058.1 878.4 1059.9 881.6 1060.1 882.4 1061.9 885.6 1062.1 887.2 1064 888.8 1062 895.6 1061.9 896.1 1058.4 903.9 1051.6 903.9 1034.4 901.6 1032.1 898.4 1031.9 897.6 1030.1 894.4 1029.9 890.1 1025.6 890 1020.8 892 1018.8 889.6 1016.1;693.2 1024 689.6 1027.9 682.8 1028 680 1030.8 680 1045.2 678 1047.2 681.9 1050.4 682.1 1057.6 683.9 1058.4 686.1 1065.6 694.4 1071.9 699.6 1072.1 705.9 1078.4 706.1 1081.6 709.6 1082.1 719.9 1092.4 722.1 1099.6 727.6 1103.9 731.9 1099.6 732.1 1096.4 733.9 1095.6 734.1 1092.4 737.9 1087.6 737.9 1080.4 734.1 1079.6 734 1074.8 731.6 1072.1 724.8 1072 721.6 1068.1 718.4 1067.9 716.1 1065.6 715.9 1062.4 712.1 1059.6 711.9 1054.4 709.6 1052.1 706.4 1051.9 705.6 1050.1 702.4 1049.9 696.1 1043.6 696 1026.8;455.2 1104 453.6 1105.9 450.1 1106.4 450 1111.2 453.9 1114.4 455.9 1121.6 454.1 1122.4 453.6 1125.9 450.4 1126.1 444 1132.8 451.9 1140.4 452.1 1145.6 456 1150.8 456 1163.2 460 1164.8 459.9 1167.6 456 1170.8 456 1191.2 458 1193.2 456.1 1194.4 456 1199.2 454.1 1200.4 452 1207.2 454.8 1210 457.6 1209.9 458.8 1208 463.6 1208.1 464.1 1221.6 471.9 1226.4 471.9 1229.6 468 1234.8 468 1249.2 471.9 1254.4 472.1 1257.6 480.8 1266 483.6 1265.9 488.8 1260 491.6 1260.1 494 1262.8 493.9 1267.6 490 1270.8 490 1277.2 488.1 1278.4 487.9 1283.6 480 1288.8 482.1 1309.6 484.4 1311.9 489.2 1312 491.9 1314.4 492 1319.2 495.9 1322.4 496.1 1327.6 498.4 1329.9 501.9 1330.4 504.1 1337.6 508.4 1341.9 511.6 1342.1 512.8 1344 521.6 1343.9 523.9 1341.6 524.8 1336 527.6 1336.1 532.4 1341.9 537.6 1341.9 538.4 1340.1 541.6 1339.9 555.9 1325.6 556.4 1320.1 561.2 1320 562.4 1318.1 565.9 1317.6 565.9 1310.4 558.1 1303.6 558 1298.8 562.4 1292.1 565.6 1291.9 575.9 1281.6 577.9 1272.4 575.2 1270 570.4 1270.1 569.9 1277.6 566.1 1280.4 565.6 1283.9 554.4 1288.1 549.6 1293.9 544.4 1294.1 543.9 1297.6 541.6 1299.9 534.1 1297.6 533.9 1294.4 532 1292.8 536 1287.2 536 1278.8 528.4 1277.9 528 1270.8 531.9 1265.6 532 1258.8 533.9 1257.6 536 1250.8 534.1 1249.6 533.9 1246.4 530.1 1243.6 530 1240.8 531.9 1239.6 532.1 1236.4 535.9 1233.6 536.1 1230.4 539.9 1227.6 540.1 1224.4 541.9 1223.6 542 1218.8 544 1217.2 544 1210.8 546 1209.2 545.9 1198.4 536.4 1197.9 533.9 1184.4 526.4 1181.9 525.6 1178.1 508.8 1180 500.1 1171.6 500 1162.8 498.1 1161.6 495.9 1150.4 492 1145.2 492 1138.8 490.1 1137.6 490 1130.8 488 1129.2 487.9 1120.4 480.4 1117.9 479.2 1116 466.4 1115.9 464.1 1113.6 463.9 1110.4 457.6 1104.1;723.2 1116 720.1 1118.4 719.9 1121.6 712.1 1128.4 711.9 1131.6 707.6 1135.9 702.8 1136 697.6 1139.9 694.4 1140.1 688 1146.8 688 1157.2 692 1162.8 690.1 1164.4 690.1 1167.6 704 1180.8 704 1193.2 700 1198.8 702 1200.8 702.1 1209.6 705.6 1210.1 706.4 1213.9 713.6 1216.1 718.4 1223.9 729.2 1224 730.4 1225.9 733.6 1226.1 734.1 1229.6 735.9 1230.4 736.1 1233.6 738.4 1235.9 745.2 1234 746.4 1235.9 751.6 1236.1 758.4 1243.9 761.6 1244.1 764.4 1247.9 769.2 1248 770.8 1250 777.6 1250.1 780.8 1254 791.2 1254 794.8 1258 801.2 1258 803.6 1256.1 809.9 1262.4 810.1 1267.6 814 1268.8 814 1273.2 812 1275.2 814 1276.8 814 1285.2 815.9 1286.4 816 1289.2 812.1 1294.4 812.1 1297.6 816.8 1302 819.6 1301.9 820.8 1300 829.2 1300 830.4 1298.1 835.6 1297.9 838 1278.8 834.1 1273.6 834 1266.8 832.1 1265.6 831.9 1262.4 826.1 1257.6 825.9 1254.4 824 1253.2 823.9 1248.4 821.6 1246.1 818.4 1245.9 817.2 1244 808.4 1243.9 802.1 1237.6 801.9 1234.4 798.4 1233.9 797.9 1230.4 794.4 1229.9 793.9 1226.4 790.1 1225.6 789.6 1222.1 778.4 1224.1 773.2 1228 758.8 1228 753.6 1220.1 744.4 1219.9 736.1 1211.6 736 1206.8 733.6 1204.1 730.4 1204.1 726.8 1208 721.6 1204.1 718.4 1203.9 714.1 1199.6 714.1 1196.4 716 1194.8 714.1 1193.6 712 1186.8 716.4 1182.1 719.6 1182.1 720.8 1184 735.6 1184.1 737.9 1187.6 734.4 1188.1 730 1192.8 732.4 1195.9 735.2 1196 738.4 1192.1 741.6 1191.9 752 1181.2 752 1174.8 749.2 1172 730.8 1172 729.6 1179.9 722.4 1179.9 720.1 1177.6 719.9 1174.4 712.1 1167.6 712 1160.8 715.9 1157.6 716.1 1154.4 718.8 1152 720.8 1154 725.2 1154 726.4 1152.1 729.6 1151.9 735.9 1145.6 736 1138.8 740 1133.2 737.9 1126.4 734.1 1125.6 731.9 1118.4 729.2 1116;1411.2 1140 1398.8 1140 1398 1143.2 1409.2 1144 1411.9 1141.6;1243.2 1140 1240.1 1144.4 1240 1147.2 1245.2 1152 1247.9 1149.6 1248 1144.8 1246.1 1143.6 1245.9 1140.4;1427.2 1210 1423.6 1213.9 1416.4 1214.1 1415.9 1217.6 1413.6 1219.9 1410.1 1220.4 1410 1225.2 1412 1227.2 1408 1230.8 1408 1249.2 1410.4 1251.9 1415.6 1252.1 1418.8 1256 1422.4 1250.1 1429.2 1250 1429.9 1251.6 1428 1253.2 1430.4 1255.9 1433.6 1256.1 1436.8 1260 1443.2 1260 1451.9 1253.6 1452 1246.8 1454 1245.2 1454 1236.8 1450.1 1233.6 1450 1228.8 1448 1227.2 1447.9 1218.4 1445.6 1216.1 1442.4 1215.9 1441.6 1214.1 1438.4 1213.9 1437.6 1212.1 1430.8 1212 1429.6 1210.1;1628.8 1266 1633.2 1266 1634.8 1268 1641.2 1268 1642.4 1266.1 1645.6 1266.1 1649.9 1270.4 1650.1 1273.6 1653.6 1274.1 1654.8 1276 1665.6 1271.9 1666.1 1268.4 1668.4 1266.1 1670.8 1268 1675.2 1268 1676.4 1266.1 1679.2 1266 1684.4 1271.9 1695.6 1272.1 1702.4 1279.9 1711.6 1280.1 1719.9 1290.4 1720 1299.2 1716 1303.2 1718.4 1305.9 1721.6 1306.1 1723.9 1308.4 1724 1311.2 1720 1314.8 1720.1 1317.6 1722 1318.8 1721.9 1325.6 1716 1330.8 1716 1357.2 1720 1360.8 1719.9 1365.6 1716.1 1368.4 1716 1371.2 1720.8 1376 1731.6 1376.1 1733.9 1378.4 1734 1381.2 1731.6 1383.9 1726.8 1384 1725.2 1386 1718.4 1386.1 1717.6 1387.9 1714.4 1388.1 1709.2 1392 1700.8 1392 1697.2 1388 1694.4 1388.1 1692.1 1390.4 1692.4 1401.9 1695.6 1401.9 1696.8 1400 1705.2 1400 1708 1402.8 1705.9 1409.6 1702.4 1410.1 1701.9 1413.6 1698.4 1414.1 1697.9 1417.6 1693.6 1421.9 1688.8 1422 1686.4 1423.9 1685.6 1422.1 1682.1 1421.6 1681.9 1418.4 1680 1417.2 1680.1 1414.4 1682.4 1412.1 1687.2 1412 1689.9 1409.6 1690 1404.8 1687.6 1402.1 1684.4 1401.9 1683.2 1400 1674.4 1399.9 1671.2 1396 1668.4 1396.1 1665.6 1399.9 1662.4 1399.9 1660 1397.2 1662 1395.2 1662 1388.8 1658.1 1385.6 1657.9 1382.4 1656.1 1381.6 1655.9 1376.4 1653.6 1374.1 1650.8 1374 1647.6 1377.9 1644.4 1377.9 1641.9 1370.4 1638.4 1369.9 1636.1 1367.6 1636.1 1364.4 1638.4 1362.1 1641.2 1362 1643.9 1364.4 1644.1 1369.6 1647.6 1369.9 1650.1 1360.4 1653.6 1359.9 1655.9 1357.6 1656 1354.8 1652.1 1351.6 1651.9 1346.4 1648.8 1346 1647.9 1353.6 1645.6 1355.9 1642.4 1355.9 1640.1 1353.6 1639.9 1350.4 1634.1 1345.6 1634.1 1342.4 1636.4 1340.1 1646 1339.2 1645.9 1336.4 1640 1331.2 1639.9 1314.4 1628.4 1311.9 1618 1301.2 1618 1290.8 1616 1289.2 1616 1280.8 1621.6 1279.9 1629.9 1271.6;1360.8 1272 1363.6 1272.1 1366.8 1276 1369.6 1275.9 1370.8 1274 1379.2 1274 1380.8 1272 1385.6 1272.1 1390 1276.8 1389.9 1287.6 1384.4 1285.9 1383.2 1284 1370.4 1283.9 1365.2 1278 1363.6 1279.9 1360.4 1279.9 1358 1276.8 1359.9 1275.6;949.2 1272 944 1276.8 948.8 1284 952 1281.2 952 1274.8;835.2 1308 833.2 1310 828.4 1310.1 827.2 1314 822.8 1314 820.4 1312.1 812.1 1318.4 812 1327.2 808.1 1330.4 807.9 1333.6 806.1 1334.4 805.9 1341.6 800.1 1346.4 797.9 1353.6 794.1 1354.4 793.9 1361.6 792.1 1362.4 789.9 1369.6 786.1 1370.4 786 1375.2 788 1377.2 784.1 1380.4 784 1383.2 786.4 1385.9 789.6 1386.1 790.1 1389.6 791.9 1390.4 792 1399.2 793.9 1400.4 794.1 1403.6 802.4 1411.9 805.9 1412.4 805.9 1415.6 802.4 1416.1 798.1 1420.4 798.1 1423.6 802.4 1427.9 807.6 1428.1 808.4 1429.9 811.6 1430.1 814.4 1433.9 817.6 1434.1 818.1 1437.6 820.8 1440 823.6 1439.9 826.4 1436.1 829.6 1435.9 832.4 1432.1 837.6 1431.9 840.4 1428.1 845.6 1427.9 846.1 1424.4 850.4 1420.1 853.2 1420 858.4 1423.9 861.6 1423.9 864 1420.8 859.6 1416.1 852.1 1415.6 852.1 1412.4 856.4 1408.1 867.2 1408 868.4 1406.1 873.2 1406 874.4 1407.9 879.2 1408 881.9 1410.4 882 1413.2 880.1 1415.6 886 1420.8 884 1422.8 883.9 1431.6 878.4 1432.1 873.6 1437.9 870.4 1438.1 870 1443.2 875.6 1444.1 876.8 1446 882.8 1442 885.6 1442.1 887.9 1444.4 888 1451.2 890 1452.8 890 1461.2 893.9 1464.4 894.1 1467.6 896 1468.8 896.1 1473.6 898 1474.8 898 1481.2 896 1482.8 896 1493.2 899.9 1496.4 900 1503.2 902 1504.8 902 1509.2 900 1510.8 900 1515.2 901.9 1517.6 899.2 1520 890.4 1520.1 888 1522.8 888 1529.2 891.6 1530.1 892.8 1532 901.2 1532 904 1529.2 904.1 1522.4 913.9 1513.6 912 1511.2 912.1 1502.4 914.4 1500.1 917.6 1500.1 920 1502.8 920.1 1509.6 923.6 1509.9 924.1 1504.4 932.4 1496.1 935.6 1495.9 939.9 1491.6 940 1486.8 937.6 1484.1 932.4 1484.1 930.1 1486.4 929.9 1489.6 928.1 1490.4 927.9 1493.6 922.8 1494 921.9 1490.4 918.4 1489.9 917.9 1486.4 916.1 1485.6 918 1483.2 916.1 1474.4 922 1468.8 914.1 1461.6 913.9 1458.4 912 1457.2 912 1448.8 916.4 1444.1 921.6 1443.9 923.9 1441.6 924 1438.8 922.1 1437.6 921.6 1434.1 916.8 1434 915.9 1439.6 912.4 1441.9 909.9 1434.4 906.1 1431.6 908 1418.8 905.6 1416.1 902.1 1415.6 902 1408.8 900 1407.2 900.1 1402.4 902.4 1400.1 905.9 1399.6 905.6 1396.1 900.4 1395.9 895.6 1390.1 890.8 1390 889.2 1388 870.8 1388 869.2 1386 856.8 1386 853.6 1389.9 846.4 1392.1 837.6 1403.9 830.4 1401.9 829.2 1398 824.8 1398 823.6 1399.9 822.1 1399.6 822 1392.8 820 1391.2 820 1370.8 824.4 1366.1 827.6 1365.9 829.9 1363.6 829.9 1360.4 828 1359.2 828.1 1346.4 830.8 1344 832.4 1345.9 835.2 1346 836.4 1344.1 841.2 1344 842.4 1342.1 846 1341.2 845.9 1336.4 842 1333.2 842.1 1330.4 845.9 1327.6 846 1324.8 840.1 1321.6 839.9 1312.4;1622.8 1316 1624.8 1318 1631.6 1318.1 1631.9 1321.6 1629.2 1324 1622.4 1321.9;1123.2 1320 1121.6 1321.9 1118.1 1322.4 1117.9 1325.6 1116 1326.8 1117.9 1328.4 1118 1331.2 1116 1333.2 1117.9 1334.4 1118.4 1337.9 1121.9 1338.4 1122.1 1341.6 1123.9 1342.4 1124.1 1345.6 1126.4 1347.9 1133.2 1348 1134.4 1349.9 1139.6 1351.9 1140.4 1350.1 1143.6 1349.9 1155.9 1337.6 1156 1330.8 1152.1 1327.6 1151.6 1324.1 1146.4 1324.1 1143.2 1328 1130.8 1328;171.2 1324 167.6 1327.9 160.8 1328 159.2 1330 146.4 1328.1 144 1330.8 144.1 1343.6 153.2 1344 155.2 1342 158.4 1345.9 161.6 1346.1 162.4 1347.9 164.8 1346 171.2 1346 173.2 1348 180.4 1340.1 185.6 1339.9 188 1337.2 187.9 1330.4 185.6 1328.1 180.4 1327.9 177.6 1324.1;1626.8 1332 1629.6 1332.1 1631.9 1334.4 1631.9 1337.6 1629.6 1339.9 1626.4 1339.9 1624.1 1337.6 1624.1 1334.4;1293.2 1358 1292 1358.8 1292 1371.2 1295.2 1372 1296 1358.8;715.2 1364 713.6 1365.9 710.1 1366.4 708.1 1373.6 710.8 1376 723.6 1375.9 725.9 1368.4 721.6 1364.1;1241.2 1372 1234 1379.2 1235.9 1380.4 1236.4 1383.9 1239.6 1384.1 1240.8 1386 1245.2 1386 1246 1380.8 1244.1 1379.6 1243.9 1374.4;1648.8 1380 1651.9 1382.4 1652.1 1387.6 1656 1392.8 1655.9 1395.6 1653.2 1398 1651.6 1396.1 1648.4 1395.9 1647.9 1392.4 1644 1389.2 1646 1387.2 1646.1 1382.4;1177.2 1380 1175.6 1381.9 1172.4 1382.1 1168.1 1386.4 1167.9 1389.6 1165.6 1391.9 1162.4 1392.1 1159.6 1395.9 1146.4 1396.1 1144.1 1398.4 1143.9 1401.6 1142.1 1402.4 1141.9 1405.6 1138.4 1406.1 1137.9 1409.6 1136.1 1410.4 1136.1 1419.6 1139.9 1417.6 1140 1412.8 1142.4 1410.1 1149.6 1409.9 1154.4 1402.1 1159.2 1402 1161.6 1400.1 1162.1 1407.6 1165.6 1407.9 1175.9 1397.6 1176.1 1392.4 1183.9 1385.6 1183.9 1382.4 1181.6 1380.1;1105.2 1390 1104 1393.2 1105.9 1394.4 1106 1397.2 1104.1 1398.4 1104 1401.2 1108.4 1405.9 1113.6 1405.9 1121.9 1399.6 1121.6 1396.1 1112.4 1395.9 1107.6 1390.1;1269.2 1394 1268.1 1397.6 1273.6 1398.1 1275.9 1400.4 1276.1 1405.6 1282.4 1411.9 1285.6 1411.9 1287.9 1409.6 1287.9 1406.4 1277.6 1396.1;1097.2 1396 1092 1400.8 1092.1 1405.6 1094.8 1408 1097.6 1407.9 1100 1405.2 1100 1398.8;1155.2 1412 1154 1412.8 1154 1419.2 1157.2 1422 1159.9 1419.6 1160 1414.8 1157.6 1412.1;1173.2 1416 1166 1424.8 1172 1428.8 1172 1435.2 1169.6 1437.9 1162.8 1440 1156.1 1435.6 1155.6 1430.1 1150.1 1432.4 1148.1 1437.6 1150.4 1439.9 1153.6 1440.1 1155.9 1442.4 1156.4 1445.9 1161.2 1446 1163.2 1444 1165.2 1446 1166.4 1444.1 1169.6 1443.9 1187.9 1425.6 1185.2 1422 1176.4 1421.9;1055.2 1424 1050.1 1428.4 1052.4 1431.9 1055.6 1431.9 1056.4 1430.1 1059.6 1429.9 1061.9 1427.6 1061.6 1426.1;1251.2 1428 1248.1 1430.4 1248.1 1433.6 1252.4 1437.9 1255.6 1438.1 1258.4 1441.9 1263.6 1443.9 1266 1441.2 1264.1 1439.6 1263.9 1436.4 1261.6 1434.1 1258.4 1433.9 1253.6 1428.1;1219.2 1430 1217.9 1433.6 1214.4 1434.1 1211.6 1437.9 1206.8 1438 1204.8 1436 1199.2 1440 1190.4 1440.1 1190.1 1443.6 1207.2 1444 1209.2 1442 1210.4 1443.9 1215.2 1444 1216.4 1442.1 1219.2 1442 1220.8 1444 1233.6 1443.9 1236 1441.2 1235.9 1438.4 1233.6 1436.1 1230.4 1436.1 1227.6 1439.9 1224.4 1439.9 1222 1437.2 1223.9 1430.4;1568 1434.8 1568 1439.2 1570.4 1441.9 1573.6 1441.9 1575.9 1439.6 1575.9 1436.4 1573.6 1434.1;1057.2 1436 1054.1 1438.4 1054.4 1443.9 1057.6 1443.9 1058.4 1442.1 1061.6 1441.9 1063.9 1439.6 1061.6 1436.1;1165.2 1448 1164 1449.2 1166 1450.8 1165.6 1455.9 1152.8 1456 1151.9 1459.6 1150 1460.8 1150.1 1471.6 1157.6 1474.1 1157.9 1475.6 1156 1476.8 1156.8 1478 1159.6 1477.9 1160.8 1474 1163.6 1475.9 1165.9 1473.6 1166.1 1468.4 1168 1467.2 1167.9 1464.4 1166 1462.8 1169.9 1459.6 1170 1454.8 1168.1 1453.6 1167.9 1448.4;1440.8 1450 1443.6 1450.1 1444.4 1451.9 1447.6 1452.1 1449.9 1454.4 1447.6 1457.9 1442.4 1458.1 1437.2 1464 1430.8 1464 1429.6 1462.1 1426.1 1461.6 1425.9 1458.4 1424 1457.2 1424.4 1452.1 1426.8 1454 1437.2 1454;1215.2 1452 1213.6 1453.9 1210.4 1454.1 1209.6 1455.9 1206.4 1456.1 1204.1 1458.4 1203.9 1461.6 1196.1 1466.4 1196.1 1469.6 1198.4 1471.9 1205.6 1471.9 1207.9 1469.6 1208.1 1466.4 1209.9 1465.6 1210.4 1462.1 1215.6 1462.1 1216.1 1465.6 1219.2 1466 1224.4 1460.1 1229.9 1459.6 1229.6 1456.1 1222.8 1456 1221.6 1454.1;1085.2 1456 1072.1 1464.4 1076.4 1469.9 1079.6 1469.9 1080.1 1466.4 1084.8 1462 1087.6 1462.1 1088.8 1464 1095.2 1464 1096.8 1466 1101.2 1466 1103.9 1463.6 1101.6 1460.1 1092.8 1460 1091.6 1458.1;1490.8 1460 1493.6 1460.1 1494.4 1461.9 1497.6 1462.1 1499.9 1464.4 1500 1469.2 1497.6 1471.9 1492.8 1472 1490.1 1469.6 1490 1464.8 1488 1462.8;1051.2 1460 1050 1460.8 1050 1465.2 1052 1466.8 1052 1475.2 1055.2 1478 1059.9 1473.6 1060.1 1470.4 1062 1469.2 1062 1464.8 1059.6 1462.1 1054.8 1462 1053.6 1460.1;1586.8 1468 1589.9 1470.4 1590 1473.2 1584.8 1478 1582.1 1475.6 1582 1472.8;1113.2 1470 1112 1473.2 1113.9 1474.4 1114.1 1477.6 1119.6 1479.9 1119.9 1474.4 1115.6 1470.1;1095.2 1474 1094 1474.8 1094 1483.2 1097.2 1484 1099.9 1481.6 1100 1478.8 1098.1 1477.6 1097.9 1474.4;1079.2 1480 1077.6 1481.9 1074.1 1482.4 1074.1 1487.6 1077.6 1488.1 1078.8 1490 1085.6 1489.9 1085.9 1486.4;1163.2 1482 1161.6 1485.9 1158.1 1486.4 1158 1493.2 1156 1494.8 1158.1 1501.6 1161.6 1502.1 1162.8 1504 1164.4 1502.1 1167.6 1501.9 1172 1497.2 1171.9 1494.4 1166 1491.2 1167.9 1482.4;1039.2 1486 1038 1486.8 1038.1 1493.6 1043.6 1495.9 1043.9 1490.4;1139.2 1508 1138 1508.8 1138.4 1511.9 1143.2 1512 1144.8 1514 1151.6 1514.1 1155.9 1518.4 1156.1 1521.6 1157.9 1522.4 1158.1 1525.6 1160.4 1527.9 1165.9 1527.6 1165.9 1516.4 1162.4 1515.9 1157.6 1508.1 1155.2 1510 1150.8 1510 1149.2 1508;1061.2 1510 1060.1 1513.6 1064.4 1517.9 1067.6 1517.9 1067.9 1514.4 1063.6 1510.1;1079.2 1510 1076 1514.8 1076.1 1525.6 1085.6 1525.9 1083.9 1514.4 1082.1 1513.6 1081.6 1510.1;1199.2 1510 1197.6 1513.9 1188.1 1514.4 1188 1521.2 1190.4 1523.9 1192.8 1522 1199.2 1522 1200.4 1520.1 1205.6 1519.9 1207.9 1517.6 1207.9 1514.4 1203.6 1510.1;935.2 1512 932.1 1514.4 932.4 1519.9 937.2 1520 939.9 1517.6 939.9 1514.4;1093.2 1514 1092 1514.8 1092 1519.2 1094 1521.2 1092.1 1522.4 1092 1527.2 1093.9 1528.4 1094 1531.2 1092.1 1532.4 1092 1535.2 1097.2 1540 1100 1537.2 1100 1522.8 1096.1 1519.6 1095.9 1514.4;1003.2 1516 1002 1516.8 1002.1 1521.6 1004.4 1523.9 1007.6 1524.1 1011.9 1528.4 1011.9 1535.6 1007.6 1539.9 1002.8 1540 1000.1 1542.4 1000.1 1545.6 1003.9 1548.4 1004 1553.2 999.6 1557.9 994.1 1553.6 993.9 1550.4 992 1549.2 993.9 1547.6 994 1544.8 991.6 1542.1 988 1542.8 988 1553.2 989.9 1554.4 990.1 1559.6 994.4 1563.9 997.6 1564.1 1000.4 1567.9 1005.2 1568 1007.2 1566 1008.8 1568 1017.2 1568 1020 1564.8 1012.1 1559.6 1012 1550.8 1010 1549.2 1010.1 1544.4 1015.6 1543.9 1016.1 1538.4 1018.4 1536.1 1027.2 1536 1028.4 1537.9 1031.2 1538 1033.9 1535.6 1034 1530.8 1036 1529.2 1036 1516.8 1030.4 1516.1 1029.6 1517.9 1026.1 1518.4 1025.6 1521.9 1022.4 1522.1 1019.6 1525.9 1016.8 1526 1011.6 1518.1 1006.8 1518 1005.6 1516.1;1557.2 1516 1556 1516.8 1556.1 1521.6 1557.9 1522.4 1558.4 1525.9 1561.6 1525.9 1562.1 1522.4 1565.9 1521.6 1565.9 1518.4 1562.4 1517.9 1561.2 1516;1485.2 1518 1482 1522.8 1482 1529.2 1486.4 1535.9 1489.2 1536 1490 1530.8 1488 1528.8 1491.9 1525.6 1492 1522.8 1487.6 1518.1;1563.2 1530 1562 1530.8 1562.1 1535.6 1564.4 1537.9 1567.6 1537.9 1567.9 1530.4;1201.2 1534 1200 1534.8 1200 1541.2 1201.9 1542.4 1202 1545.2 1200 1546.8 1200 1555.2 1198 1556.8 1198 1563.2 1205.9 1568.4 1206 1573.2 1204.1 1574.4 1204 1577.2 1206.4 1579.9 1209.2 1580 1212 1577.2 1212 1566.8 1204 1559.2 1204.1 1554.4 1208 1551.2 1208 1544.8 1206 1543.2 1205.9 1536.4;1113.2 1536 1112 1536.8 1111.9 1547.6 1106 1553.2 1110.4 1557.9 1113.6 1558.1 1117.9 1562.4 1118 1577.2 1120.4 1579.9 1123.9 1577.6 1124.1 1574.4 1126.4 1572.1 1129.2 1574 1131.9 1571.6 1132.1 1568.4 1135.9 1565.6 1136.4 1562.1 1141.2 1562 1142.4 1563.9 1147.6 1564.1 1150.4 1567.9 1153.9 1567.6 1153.9 1564.4 1149.6 1560.1 1142.1 1557.6 1141.9 1554.4 1140 1553.2 1140 1546.8 1137.6 1544.1 1132.8 1546 1129.6 1542.1 1126.4 1541.9 1125.2 1540 1118.4 1539.9 1115.6 1536.1;1171.2 1540 1169.6 1541.9 1166.1 1542.4 1165.6 1545.9 1162.1 1546.4 1162.1 1557.6 1165.6 1558.1 1167.2 1560 1173.2 1556 1174.4 1557.9 1177.9 1558.4 1178.4 1561.9 1183.6 1561.9 1183.9 1548.4 1179.6 1544.1 1176.4 1543.9 1173.6 1540.1;1525.2 1540 1522.1 1542.4 1521.9 1545.6 1518.1 1548.4 1518.4 1551.9 1525.2 1552 1527.9 1549.6 1528 1542.8;893.2 1542 889.6 1547.9 880.4 1548.1 878.1 1550.4 877.9 1553.6 876.1 1554.4 875.9 1557.6 869.6 1563.9 866.4 1564.1 863.2 1568 854.1 1568.4 852.1 1573.6 854.4 1575.9 857.6 1576.1 864 1583.2 860.1 1588.4 859.9 1591.6 852 1598.8 852 1615.2 854 1616.8 852 1623.2 856.8 1628 861.6 1624.1 864 1626.8 864.1 1635.6 868.4 1639.9 875.2 1640 878.4 1643.9 881.2 1644 881.9 1642.4 880.1 1641.6 877.9 1634.4 874.4 1633.9 873.9 1630.4 870.1 1629.6 869.9 1626.4 868 1625.2 868 1620.8 872.8 1616 881.2 1616 882.4 1617.9 885.9 1618.4 886.1 1621.6 888 1622.8 888.1 1627.6 890 1628.8 888.1 1630.4 887.9 1633.6 886.1 1634.4 886 1637.2 890 1643.2 886.4 1644.1 885.2 1646 882.4 1644.1 881.9 1647.6 880 1648.8 880 1653.2 888 1664.8 888 1671.2 890 1672.8 890 1679.2 888.1 1681.6 890.8 1684 897.6 1682.1 903.9 1690.4 904 1709.2 896.1 1714.4 893.6 1721.9 890.1 1722.4 889.9 1725.6 888 1726.8 889.9 1728.4 890 1731.2 887.6 1733.9 864.8 1734 863.6 1735.9 858.4 1736.1 856.1 1738.4 855.9 1741.6 854.1 1742.4 853.6 1745.9 850.4 1746.1 849.2 1748 842.4 1748.1 840 1750.8 846.4 1757.9 849.6 1758.1 850.8 1760 853.6 1759.9 854.8 1758 857.6 1758.1 858.8 1760 873.2 1760 874.4 1758.1 877.2 1758 878.4 1759.9 883.6 1760.1 887.9 1764.4 888 1769.2 890 1770.8 890 1777.2 888 1778.8 888 1795.2 886 1796.8 886.1 1799.6 888 1800.8 888 1805.2 884 1810.8 884 1819.2 886 1820.8 886 1829.2 884 1830.8 886 1837.2 884 1838.8 884 1845.2 888 1848.8 886 1850.8 886.1 1855.6 888.4 1857.9 891.6 1858.1 892.4 1859.9 895.6 1860.1 898.4 1863.9 905.2 1864 907.9 1861.6 910.1 1854.4 916.4 1848.1 923.6 1848.1 928.4 1853.9 933.2 1854 938.4 1848.1 943.6 1847.9 944.1 1844.4 947.9 1841.6 947.9 1836.4 946.1 1835.6 945.9 1832.4 942 1829.2 942.1 1826.4 946 1823.2 943.9 1812.4 941.6 1810.1 938.4 1809.9 937.6 1808.1 934.4 1807.9 932 1805.2 932.1 1802.4 935.9 1799.6 936 1794.8 932.1 1791.6 931.9 1788.4 930 1786.8 937.2 1788 939.9 1785.6 939.9 1774.4 934.1 1769.6 933.9 1764.4 930.4 1763.9 929.2 1762 924.4 1762.1 923.6 1763.9 920.4 1764.1 915.2 1768 912 1765.2 912 1740.8 919.9 1733.6 920.1 1726.4 922.8 1724 925.6 1724.1 926.8 1726 939.6 1724.1 949.9 1734.4 950.4 1737.9 953.6 1738.1 956.4 1741.9 963.6 1744.1 966.4 1747.9 971.6 1748.1 972.4 1749.9 975.6 1750.1 977.9 1752.4 976 1761.2 979.9 1764.4 980 1769.2 978.1 1770.4 978 1777.2 976.1 1778.4 976 1781.2 986.4 1791.9 989.6 1792.1 992 1794.8 991.9 1803.6 984.1 1810.4 983.9 1813.6 981.6 1815.9 978 1816.8 978.4 1819.9 985.2 1820 988 1822.8 986 1824.8 985.9 1831.6 984 1832.8 984 1839.2 982 1840.8 981.9 1847.6 973.6 1855.9 964.4 1856.1 962.1 1858.4 961.9 1861.6 960.1 1862.4 960.1 1865.6 962.8 1868 965.6 1867.9 966.8 1866 973.6 1866.1 974.4 1867.9 981.6 1870.1 986.4 1875.9 989.2 1876 989.9 1870.4 986 1867.2 986.1 1864.4 988 1863.2 988.1 1850.4 993.2 1850 994.4 1851.9 997.2 1852 998.4 1850.1 1003.2 1850 1004.8 1852 1011.6 1852.1 1019.9 1860.4 1020 1867.2 1023.9 1870.4 1024.1 1877.6 1031.9 1884.4 1032 1897.2 1033.9 1898.4 1034 1903.2 1030.1 1904.4 1030.1 1907.6 1042.4 1919.9 1047.6 1920.1 1051.9 1924.4 1052 1929.2 1050 1930.8 1050.1 1937.6 1052.4 1939.9 1058 1940.8 1057.9 1949.6 1050.1 1956.4 1049.9 1961.6 1045.6 1965.9 1034.4 1970.1 1031.2 1974 1018.4 1972.1 1015.6 1975.9 1012.4 1976.1 1008.1 1980.4 1010.1 1985.6 1012 1986.8 1012.1 1997.6 1016.8 2002 1019.6 2001.9 1020.8 2000 1025.6 1999.9 1034.4 1990.1 1039.6 1989.9 1042.4 1986.1 1045.6 1985.9 1046.4 1984.1 1055.2 1984 1056.4 1985.9 1059.2 1986 1060.4 1984.1 1065.2 1984 1066.4 1982.1 1069.6 1981.9 1070.1 1978.4 1076.8 1972 1079.6 1972.1 1086.4 1979.9 1095.2 1980 1098.8 1984 1109.2 1984 1114.8 1988 1117.6 1987.9 1118.8 1986 1123.2 1986 1124.8 1988 1131.2 1988 1132.4 1989.9 1135.6 1990.1 1138.4 1993.9 1141.6 1994.1 1149.9 2002.4 1150 2007.2 1148 2009.2 1150.4 2011.9 1152.8 2010 1157.2 2010 1161.9 2014.4 1162 2021.2 1165.9 2026.4 1166 2031.2 1160.1 2036.4 1160 2045.2 1162.8 2048 1171.6 2047.9 1176 2041.2 1176 2018.8 1172.1 2015.6 1171.9 2010.4 1165.6 2004.1 1158.4 2001.9 1151.6 1994.1 1144.4 1991.9 1141.6 1988.1 1138.4 1987.9 1133.6 1984.1 1128.4 1983.9 1123.2 1980 1114.8 1980 1109.2 1976 1107.2 1978 1104.4 1977.9 1103.2 1976 1096.8 1976 1091.6 1972.1 1088.4 1971.9 1082.1 1965.6 1082.1 1962.4 1084.8 1960 1093.6 1959.9 1097.9 1956.4 1095.2 1954 1090.8 1954 1088.4 1955.9 1086.1 1953.6 1085.9 1950.4 1081.6 1946.1 1078.4 1945.9 1077.9 1942.4 1074.4 1941.9 1073.9 1938.4 1070.4 1937.9 1069.9 1934.4 1066.4 1933.9 1060.1 1927.6 1059.9 1914.4 1057.6 1912.1 1052.4 1911.9 1046.1 1905.6 1043.9 1898.4 1040.1 1895.6 1040 1888.8 1043.9 1885.6 1044 1880.8 1042.1 1879.6 1042 1876.8 1046.4 1872.1 1069.2 1872 1070.8 1870 1075.2 1870 1076.8 1872 1087.2 1872 1088.4 1873.9 1093.2 1874 1094.8 1876 1111.2 1876 1114.8 1872 1125.2 1872 1130.4 1875.9 1133.6 1876.1 1134.4 1877.9 1137.6 1878.1 1138.4 1879.9 1143.2 1878 1145.2 1880 1150.4 1876.1 1153.6 1875.9 1154.4 1874.1 1157.6 1873.9 1158.1 1870.4 1161.6 1869.9 1164.4 1866.1 1167.6 1865.9 1171.9 1858.4 1154.8 1860 1151.6 1863.9 1144.8 1864 1143.2 1866 1130.8 1866 1129.2 1864 1122.8 1864 1119.6 1867.9 1106.8 1868 1105.6 1869.9 1098.8 1872 1097.6 1870.1 1090.8 1870 1089.6 1868.1 1086.4 1867.9 1083.2 1864 1056.4 1861.9 1055.6 1860.1 1052.4 1859.9 1047.6 1854.1 1044.4 1853.9 1043.2 1852 1036.4 1851.9 1033.6 1848.1 1026.8 1848 1024.1 1845.6 1026 1840.8 1022 1837.2 1022 1832.8 1023.9 1831.6 1024.1 1828.4 1039.6 1829.9 1042.4 1826.1 1045.9 1825.6 1046 1820.8 1041.2 1816 1028.4 1817.9 1027.9 1814.4 1025.6 1812.1 1020.8 1812 1017.6 1808.1 1012.4 1807.9 1004 1799.2 1004 1786.8 1008 1781.2 1008 1762.8 1004 1758.8 1007.9 1753.6 1008.1 1746.4 1010.4 1744.1 1015.6 1743.9 1018 1741.2 1017.9 1736.4 1010 1731.2 1012 1729.2 1011.9 1714.4 1009.2 1712 996.8 1712 995.2 1710 992.4 1710.1 991.2 1712 980.8 1712 979.6 1713.9 974.8 1714 973.6 1712.1 968.4 1711.9 957.6 1700.1 954.4 1699.9 949.2 1696 942.8 1696 940.1 1698.4 940 1707.2 937.6 1709.9 935.2 1708 930.4 1707.9 920 1697.2 920 1684.8 923.9 1681.6 924.1 1678.4 927.9 1673.6 926 1671.2 927.9 1662.4 917.6 1652.1 910.1 1649.6 907.9 1642.4 900.1 1637.6 897.9 1630.4 894 1627.2 894 1622.8 896.4 1620.1 899.6 1620.1 906.8 1628 908 1627.2 907.9 1622.4 901.6 1616.1 888.8 1616 882.1 1609.6 881.9 1602.4 878.4 1601.9 874 1597.2 874.1 1588.4 877.6 1587.9 879.9 1585.6 879.6 1582.1 876.4 1582.1 873.2 1586 868.8 1586 866.1 1583.6 866 1578.8 868 1577.2 866 1575.2 866.4 1572.1 881.6 1566.1 882 1573.2 880.1 1574.4 880 1577.2 883.2 1578 893.2 1568 896 1570.8 896 1579.2 892 1584.8 892 1593.2 897.9 1593.6 898.1 1590.4 902 1585.2 902.1 1574.4 907.9 1569.6 908 1566.8 902.8 1566 900.4 1567.9 892.1 1559.6 892.1 1554.4 893.9 1553.6 894.1 1550.4 898 1547.2 897.9 1544.4;1093.2 1542 1090.1 1544.4 1090.1 1549.6 1092.4 1551.9 1095.6 1552.1 1096.4 1553.9 1101.6 1553.9 1101.9 1552.4 1096.1 1547.6 1095.9 1542.4;1489.2 1542 1485.9 1551.6 1481.6 1555.9 1475.6 1550.1 1472 1550.8 1474.1 1557.6 1477.6 1558.1 1482.8 1564 1489.6 1563.9 1491.9 1561.6 1492.1 1556.4 1496 1553.2 1491.9 1542.4;917.2 1544 906.1 1552.4 906.4 1555.9 911.6 1553.9 912.8 1552 921.6 1551.9 925.9 1547.6 921.6 1544.1;1057.2 1544 1052 1546.8 1052.1 1553.6 1056.8 1558 1061.9 1553.6 1062.1 1550.4 1064 1549.2 1063.9 1546.4 1061.6 1544.1;1445.2 1546 1441.6 1549.9 1438.4 1550.1 1437.9 1553.6 1432 1558.8 1432 1567.2 1435.9 1570.4 1436.8 1574 1439.9 1571.6 1440.4 1568.1 1446 1567.2 1445.9 1564.4 1440 1559.2 1440.1 1556.4 1447.9 1549.6 1447.9 1546.4;935.2 1552 934.1 1555.6 941.9 1562.4 942.1 1569.6 945.6 1569.9 946 1562.8 942.1 1557.6 941.9 1554.4;1051.2 1562 1050 1562.8 1050 1569.2 1052 1570.8 1051.9 1575.6 1042.8 1576 1041.6 1577.9 1036.4 1578.1 1032.1 1582.4 1032.1 1589.6 1038.8 1594 1041.6 1593.9 1044.8 1588 1047.6 1588.1 1050.4 1591.9 1053.2 1592 1054.1 1586.4 1057.2 1584 1062.4 1591.9 1069.6 1591.9 1072 1589.2 1073.9 1576.4 1068.4 1577.9 1066.1 1575.6 1065.9 1572.4 1055.6 1562.1;1031.2 1564 1030 1564.8 1030.1 1569.6 1032.4 1571.9 1035.6 1571.9 1035.9 1566.4;1163.2 1564 1162 1567.2 1163.9 1568.4 1164 1571.2 1162 1572.8 1162 1579.2 1164.4 1581.9 1167.2 1582 1170 1579.2 1169.9 1576.4 1168 1575.2 1168 1566.8 1165.6 1564.1;1403.2 1566 1402 1566.8 1402 1579.2 1405.2 1580 1406 1576.8 1404.1 1575.6 1404 1572.8 1407.9 1569.6 1408 1566.8;1355.2 1570 1352.1 1574.4 1352.1 1577.6 1356.4 1581.9 1359.6 1581.9 1362 1579.2 1361.9 1570.4;1269.2 1572 1268 1572.8 1268 1577.2 1269.9 1578.4 1270.1 1581.6 1277.6 1582.1 1282.4 1587.9 1289.2 1588 1294.8 1584 1297.6 1584.1 1302.8 1588 1305.6 1587.9 1307.9 1585.6 1307.9 1582.4 1301.6 1576.1 1294.8 1576 1291.6 1579.9 1286.8 1580 1285.6 1578.1 1282.4 1577.9 1277.6 1572.1;1087.2 1576 1082 1580.8 1082.1 1583.6 1084 1584.8 1083.9 1591.6 1079.6 1595.9 1074.4 1596.1 1069.6 1603.9 1066.4 1603.9 1058.8 1596 1052.1 1600.4 1054 1609.2 1051.6 1611.9 1046.4 1609.9 1045.6 1608.1 1042.8 1608 1041.6 1609.9 1038.4 1610.1 1036 1613.2 1038.4 1615.9 1043.6 1616.1 1050.4 1623.9 1053.6 1624.1 1056 1626.8 1056.1 1633.6 1060.8 1638 1065.2 1638 1067.9 1635.6 1068 1628.8 1066.1 1626.4 1069.9 1623.6 1070.1 1618.4 1078.4 1610.1 1081.6 1609.9 1082.8 1608 1089.2 1608 1097.9 1614.4 1098.1 1617.6 1100 1619.2 1095.6 1623.9 1082.8 1624 1081.6 1625.9 1078.4 1626.1 1077.9 1629.6 1076 1630.8 1076 1635.2 1077.9 1637.6 1075.2 1640 1068.1 1640.4 1068.4 1643.9 1073.2 1644 1075.9 1646.4 1076 1659.2 1077.9 1660.4 1078 1665.2 1075.2 1668 1064.4 1668.1 1064 1673.2 1065.9 1674.4 1066 1679.2 1068.4 1681.9 1073.2 1682 1075.9 1679.6 1078.1 1672.4 1081.9 1669.6 1082.4 1666.1 1085.6 1665.9 1086.8 1664 1093.2 1664 1094.8 1662 1099.6 1662.1 1103.9 1666.4 1104.1 1673.6 1112 1678.8 1111.9 1681.6 1109.6 1683.9 1106.4 1684.1 1104.1 1686.4 1104.1 1689.6 1106.4 1691.9 1111.2 1692 1116.4 1686.1 1119.6 1685.9 1122 1683.2 1121.9 1674.4 1114.4 1671.9 1112.1 1669.6 1112.1 1666.4 1114.8 1664 1121.6 1663.9 1123.9 1661.6 1123.9 1658.4 1121.2 1656 1112.4 1655.9 1110.1 1653.6 1109.2 1648 1106.4 1648.1 1104.1 1650.4 1106 1652.8 1106 1657.2 1103.2 1660 1097.2 1656 1090.4 1655.9 1088.1 1653.6 1088 1650.8 1090.8 1648 1095.2 1648 1097.2 1650 1099.9 1647.6 1100 1638.8 1102.4 1636.1 1105.6 1636.1 1107.9 1638.4 1108.4 1641.9 1111.9 1641.6 1111.9 1628.4 1106.8 1628 1105.6 1626.1 1102.1 1625.6 1102.1 1618.4 1117.2 1618 1118.4 1619.9 1121.6 1619.9 1122.1 1614.4 1124 1613.2 1124 1606.8 1118.4 1606.1 1115.2 1610 1112.4 1609.9 1111.2 1608 1100.4 1609.9 1099.9 1606.4 1088.1 1595.6 1088.1 1590.4 1092 1585.2 1092 1578.8 1089.6 1576.1;1181.2 1576 1177.6 1581.9 1172.4 1582.1 1170.1 1584.4 1169.9 1587.6 1167.6 1589.9 1164.1 1590.4 1164.1 1593.6 1166.4 1595.9 1169.9 1596.4 1170 1601.2 1166.1 1602.4 1165.9 1605.6 1162.1 1608.4 1162 1611.2 1164.8 1614 1166.8 1612 1171.6 1612.1 1179.9 1620.4 1180.1 1623.6 1184 1628.8 1182 1630.8 1182.4 1635.9 1189.6 1636.1 1192.8 1642 1195.6 1641.9 1198.4 1638.1 1199.9 1638.4 1200.4 1649.9 1203.9 1649.6 1204 1642.8 1207.9 1637.6 1208 1630.8 1210.4 1628.1 1216.4 1633.9 1219.6 1633.9 1220 1630.8 1218.1 1629.6 1218 1626.8 1220.4 1624.1 1231.6 1623.9 1232.1 1620.4 1235.6 1619.9 1236.8 1618 1244.8 1624 1249.6 1623.9 1252.8 1620 1257.6 1620.1 1259.9 1622.4 1260 1629.2 1262.4 1631.9 1269.9 1629.6 1269.9 1624.4 1264.1 1619.6 1263.9 1614.4 1259.6 1610.1 1254.4 1610.1 1253.9 1613.6 1249.6 1617.9 1244.8 1618 1242 1615.2 1242 1610.8 1244 1609.2 1243.6 1604.1 1238.8 1604 1236.8 1606 1235.6 1604.1 1232.8 1604 1231.6 1605.9 1228.8 1606 1227.6 1604.1 1222.8 1604 1217.6 1607.9 1210.8 1608 1205.6 1600.1 1194.4 1599.9 1192.1 1597.6 1191.9 1594.4 1184.1 1589.6 1184 1576.8;1239.2 1576 1234 1580.8 1234.1 1583.6 1237.9 1586.4 1238.1 1589.6 1241.6 1590.1 1242.8 1592 1245.6 1591.9 1246.8 1590 1251.6 1589.9 1251.9 1586.4 1241.6 1576.1;1331.2 1578 1328.1 1582.4 1328.1 1585.6 1330.4 1587.9 1333.6 1588.1 1334.4 1589.9 1337.6 1589.9 1340 1587.2 1339.9 1582.4 1335.6 1578.1;1011.2 1582 1010 1582.8 1010 1587.2 1011.9 1588.4 1012.1 1593.6 1017.6 1593.9 1020 1591.2 1019.9 1586.4 1015.6 1582.1;1357.2 1588 1354.1 1590.4 1354.1 1595.6 1361.6 1595.9 1363.9 1593.6 1363.9 1590.4 1361.6 1588.1;1143.2 1594 1142 1594.8 1142.1 1599.6 1143.9 1600.4 1144.1 1603.6 1147.6 1605.9 1150 1603.2 1149.9 1598.4 1146.4 1597.9;933.2 1596 932 1596.8 932 1617.2 935.2 1618 936.1 1612.4 939.9 1609.6 942.1 1602.4 946 1598.8 943.2 1596 941.2 1598 936.8 1598 935.6 1596.1;1190.8 1602 1197.9 1606.4 1196 1609.2 1198.4 1611.9 1200.4 1610.1 1203.6 1610.1 1209.9 1616.4 1210 1621.2 1207.6 1623.9 1196.8 1624 1195.2 1622 1188.1 1621.6 1190 1619.2 1190 1612.8 1188 1611.2 1188 1604.8;1031.2 1604 1028.1 1606.4 1028.1 1609.6 1030.8 1612 1035.6 1611.9 1035.9 1606.4;1220.8 1612 1229.6 1612.1 1231.9 1614.4 1231.9 1617.6 1226.8 1618 1224.8 1616 1223.6 1617.9 1220.4 1617.9 1218 1614.8;1327.2 1610 1325.2 1612 1296.8 1612 1292 1617.2 1297.2 1618 1298.8 1616 1307.6 1616.1 1307.9 1619.6 1304.1 1622.4 1304 1625.2 1309.6 1626.1 1310.8 1628 1313.6 1627.9 1318.4 1622.1 1325.6 1621.9 1326.8 1618 1331.6 1618.1 1332.1 1621.6 1334.4 1623.9 1337.2 1624 1339.9 1621.6 1339.9 1616.4;1431.2 1612 1428.1 1617.6 1434.4 1623.9 1437.6 1623.9 1437.9 1620.4 1434 1617.2 1433.9 1612.4;1365.2 1616 1362.1 1618.4 1362 1621.2 1367.9 1624.4 1368 1635.2 1365.6 1637.9 1360.4 1638.1 1360 1643.2 1367.9 1650.4 1368.1 1657.6 1370.4 1659.9 1375.2 1660 1380 1655.2 1380 1630.8 1376 1625.2 1378 1623.2 1378 1618.8 1375.2 1616;908 1628.8 908 1633.2 910.4 1635.9 917.9 1635.6 917.6 1632.1 914.4 1631.9 909.6 1628.1;1145.2 1626 1144.1 1629.6 1149.9 1634.4 1150 1637.2 1144.1 1642.4 1144 1647.2 1146.4 1649.9 1149.2 1650 1151.9 1647.6 1152.1 1642.4 1155.6 1641.9 1162 1634.8 1159.2 1632 1157.2 1634 1152.4 1633.9 1149.9 1626.4;1457.2 1626 1454 1630.8 1454 1637.2 1456.8 1640 1462 1635.2 1461.9 1632.4 1460 1631.2 1459.9 1626.4;1088.8 1632 1093.6 1632.1 1095.9 1635.6 1087.6 1643.9 1084.4 1643.9 1082.1 1641.6 1082.1 1638.4;1337.2 1630 1331.6 1635.9 1320.4 1636.1 1320.1 1641.6 1322.8 1644 1331.6 1644.1 1332.8 1646 1335.6 1645.9 1336.8 1644 1341.6 1643.9 1343.9 1641.6 1344 1638.8;1546.8 1632 1549.6 1632.1 1551.9 1634.4 1552.1 1641.6 1557.9 1646.4 1557.9 1649.6 1555.6 1651.9 1550.4 1651.9 1548.1 1649.6 1547.9 1646.4 1540.1 1641.6 1542.1 1636.4;1021.2 1634 1018.1 1636.4 1018.1 1639.6 1020.4 1641.9 1029.6 1643.9 1029.9 1640.4 1023.6 1634.1;937.2 1638 934.1 1641.6 936.8 1644 941.6 1643.9 941.9 1638.4;1177.2 1638 1174 1640.8 1176 1642.8 1174.1 1645.6 1176.8 1648 1180 1645.2 1179.9 1640.4;1241.2 1640 1238.1 1642.4 1236 1649.2 1237.9 1650.4 1238.4 1653.9 1245.2 1656 1248 1653.2 1248 1646.8 1246.1 1645.6 1245.9 1642.4;1399.2 1640 1397.6 1641.9 1394.1 1642.4 1392 1649.2 1396.4 1653.9 1399.6 1654.1 1405.2 1660 1408 1657.2 1408 1650.8 1406 1649.2 1406 1640.8;1305.2 1642 1300.1 1646.4 1300.4 1647.9 1309.2 1648 1311.9 1645.6 1309.6 1642.1;1428 1646.8 1427.9 1651.6 1424.1 1654.4 1424.1 1657.6 1431.2 1658 1432.4 1659.9 1435.6 1659.9 1439.9 1655.6 1439.9 1652.4 1437.6 1650.1 1434.4 1649.9 1433.6 1648.1 1430.4 1647.9 1429.6 1646.1;1303.2 1654 1300.1 1656.4 1300.4 1661.9 1305.9 1661.6 1305.9 1656.4;1523.2 1656 1520.1 1658.4 1520 1661.2 1522.4 1663.9 1525.2 1664 1529.9 1659.6 1530 1656.8;1269.2 1658 1266 1660.8 1266 1665.2 1268 1666.8 1267.9 1675.6 1264.1 1678.4 1261.9 1685.6 1258 1686.8 1258.1 1691.6 1265.6 1694.1 1266.8 1696 1268 1695.2 1268 1682.8 1272 1677.2 1270.1 1674.4 1275.9 1669.6 1276.1 1666.4 1278 1665.2 1277.6 1660.1 1272.8 1660 1271.6 1658.1;967.2 1662 966 1662.8 965.9 1669.6 964 1670.8 964 1677.2 966.8 1680 974 1673.2 973.9 1666.4 969.6 1662.1;1287.2 1664 1284.1 1666.4 1283.9 1669.6 1282 1670.8 1282.1 1675.6 1284.8 1678 1287.9 1673.6 1288.1 1670.4 1290 1669.2 1289.9 1666.4;1415.2 1666 1413.2 1668 1402.8 1668 1400 1670.8 1400.1 1673.6 1405.9 1678.4 1406.1 1681.6 1409.6 1682.1 1410.8 1684 1413.9 1681.6 1414.1 1678.4 1422 1671.2 1421.6 1668.1;1043.2 1668 1040.1 1670.4 1040 1677.2 1041.9 1678.4 1042.4 1681.9 1047.2 1682 1048 1668.8;1431.2 1668 1428 1671.2 1430.8 1674 1433.6 1672.1 1434 1677.2 1432.1 1678.4 1431.9 1683.6 1424.1 1688.4 1424.8 1692 1431.6 1689.9 1437.9 1683.6 1438.1 1680.4 1442 1675.2 1442 1670.8 1439.6 1668.1;1459.2 1672 1454.1 1678.4 1454.4 1683.9 1463.6 1681.9 1465.9 1679.6 1465.9 1676.4 1461.6 1672.1;1095.2 1674 1092.1 1678.4 1092 1683.2 1097.2 1686 1100 1683.2 1100 1674.8;1201.2 1676 1200 1677.2 1201.9 1678.4 1202.4 1681.9 1205.6 1682.1 1207.2 1684 1209.9 1681.6 1205.6 1676.1;1239.2 1676 1236.1 1678.4 1235.9 1683.6 1232 1686.8 1232.1 1689.6 1234 1690.8 1234.8 1700 1245.6 1697.9 1246.1 1694.4 1248 1693.2 1248 1686.8 1244.1 1683.6 1243.9 1678.4;989.2 1692 988 1695.2 990.4 1697.9 995.9 1697.6 995.9 1694.4 993.6 1692.1;1125.2 1692 1122.1 1694.4 1121.9 1699.6 1117.6 1703.9 1114.4 1703.9 1113.2 1702 1108.1 1702.4 1108 1711.2 1106.1 1712.4 1106.1 1715.6 1127.6 1716.1 1135.9 1726.4 1136 1737.2 1140.4 1741.9 1143.6 1741.9 1144.8 1740 1149.2 1740 1150.8 1742 1161.2 1740 1164.4 1743.9 1169.6 1743.9 1169.9 1740.4 1163.6 1734.1 1144 1733.2 1144 1724.8 1145.9 1723.6 1146.1 1718.4 1153.6 1715.9 1160.4 1708.1 1165.6 1707.9 1167.9 1705.6 1167.9 1702.4 1165.6 1700.1 1162.4 1700.1 1161.9 1703.6 1155.2 1708 1128.8 1708 1128.1 1706.4 1132 1701.2 1132 1696.8 1127.6 1692.1;1283.2 1696 1276.1 1702.4 1276.1 1705.6 1278.4 1707.9 1283.2 1708 1284.4 1709.9 1287.2 1710 1288.8 1708 1297.9 1707.6 1297.6 1704.1 1290.4 1701.9 1289.6 1698.1;1055.2 1700 1052.1 1702.4 1052.1 1705.6 1053.9 1706.4 1056.1 1713.6 1061.6 1717.9 1064 1715.2 1063.9 1710.4 1062.1 1709.6 1061.9 1706.4;1179.2 1700 1176 1703.2 1182.4 1709.9 1185.6 1710.1 1186.8 1712 1195.6 1712.1 1198.8 1716 1201.6 1715.9 1204.8 1712 1217.2 1712 1220 1709.2 1219.2 1704 1198.8 1704 1197.6 1705.9 1194.8 1706 1193.6 1704.1 1188.4 1703.9 1185.6 1700.1;1337.2 1704 1332.1 1708.4 1332.4 1709.9 1335.6 1710.1 1338.8 1714 1349.9 1713.6 1349.9 1710.4 1348.1 1709.6 1347.9 1706.4 1345.6 1704.1;1379.2 1704 1374.1 1708.4 1374.4 1713.9 1377.6 1714.1 1380.4 1717.9 1387.2 1718 1388.8 1720 1390.4 1718.1 1393.9 1717.6 1396 1710.8 1389.6 1704.1;1235.2 1710 1234.1 1713.6 1237.9 1714.4 1237.9 1717.6 1235.6 1719.9 1232.4 1720.1 1228.1 1724.4 1225.6 1731.9 1223.2 1730 1222 1730.8 1222.1 1735.6 1226.4 1739.9 1229.6 1740.1 1232.4 1743.9 1241.2 1744 1242.4 1745.9 1251.2 1746 1253.2 1748 1258.8 1744 1273.2 1744 1274.8 1742 1283.9 1741.6 1283.9 1738.4 1280 1735.2 1280 1728.8 1281.9 1727.6 1282 1722.8 1280 1721.2 1279.6 1712.1 1276.1 1712.4 1275.9 1717.6 1272 1722.8 1272 1731.2 1269.6 1733.9 1246.8 1734 1244 1731.2 1244 1718.8 1242.1 1717.6 1241.9 1712.4 1239.6 1710.1;1089.2 1712 1088 1712.8 1088 1719.2 1091.9 1722.4 1092 1725.2 1088.1 1726.4 1088 1731.2 1091.9 1735.6 1088.8 1738 1085.6 1734.1 1082.4 1733.9 1081.6 1732.1 1068.8 1730 1064.1 1734.4 1064 1737.2 1066.8 1740 1081.6 1742.1 1090.4 1751.9 1097.2 1752 1097.9 1748.4 1094.4 1747.9 1092 1744.8 1095.9 1741.6 1096 1736.8 1098 1735.2 1098 1730.8 1096 1729.2 1096 1722.8 1097.9 1721.6 1098 1716.8 1094.4 1715.9 1093.2 1714 1090.4 1715.9;980.8 1726 985.2 1726 987.9 1728.4 987.9 1731.6 985.6 1733.9 980.8 1734 978.1 1731.6 978.1 1728.4;1511.2 1734 1508.1 1737.6 1512.4 1741.9 1515.6 1741.9 1517.9 1738.4 1513.6 1734.1;878.8 1742 889.2 1742 891.9 1744.4 891.9 1751.6 887.6 1755.9 880.8 1756 878.1 1753.6 880 1751.2 879.9 1748.4 878 1747.2;927.2 1744 924.1 1746.4 924 1753.2 926.4 1755.9 929.2 1756 931.9 1753.6 932 1748.8 933.9 1747.6 934 1744.8;1215.2 1760 1212.1 1763.6 1213.9 1764.4 1214.4 1767.9 1217.6 1768.1 1218.8 1770 1226 1763.2 1225.2 1760;961.2 1762 958.1 1764.4 958.1 1769.6 959.9 1770.4 962.1 1777.6 966.4 1781.9 969.6 1781.9 970 1774.8 968 1773.2 967.9 1766.4 963.6 1762.1;1043.2 1764 1041.6 1765.9 1038.1 1766.4 1038.1 1771.6 1047.6 1774.1 1050.4 1777.9 1053.9 1778.4 1054.1 1781.6 1056 1782.8 1056 1797.2 1054.1 1798.4 1053.9 1801.6 1052 1802.8 1051.9 1807.6 1050 1808.8 1052.4 1811.9 1055.2 1812 1064 1805.2 1063.9 1802.4 1062 1801.2 1062 1794.8 1060 1793.2 1060.1 1790.4 1062 1789.2 1062 1776.8 1058.1 1773.6 1057.9 1770.4 1056.1 1769.6 1055.9 1766.4 1053.6 1764.1;1131.2 1768 1130 1768.8 1130.4 1771.9 1137.2 1772 1142.8 1776 1145.6 1775.9 1148 1773.2 1147.9 1770.4 1145.2 1768;1107.2 1992 1101.2 1996 1099.6 1994.1 1096.4 1994.1 1096.1 1997.6 1098.4 1999.9 1117.9 1999.6 1117.6 1994.1 1114.4 1993.9 1113.2 1992;1057.2 1994 1055.2 1996 1048.4 1996.1 1043.2 2000 1038.4 2000.1 1032.1 2006.4 1032.1 2009.6 1034 2010.8 1033.9 2013.6 1032 2014.8 1032.4 2019.9 1037.2 2020 1038.4 2018.1 1041.6 2017.9 1042.1 2014.4 1045.6 2013.9 1046.4 2010.1 1049.6 2009.9 1058.4 2000.1 1061.9 1999.6 1061.9 1996.4;1131.2 2000 1126 2004.8 1129.9 2008.4 1130.1 2015.6 1137.6 2015.9 1141.9 2011.6 1141.9 2004.4 1137.6 2000.1";
      // ---- end of water
      // ---- roads: generated by tools/map/worldmap.py, do not edit
      private static const ROADS:String = "1596.5 52.5 1591.5 56.5 1590.5 59.5 1581.5 69.5 1580.5 72.5 1574.5 75.5 1573.5 81.5 1566.5 91.5 1563.5 114.5 1562.5 115.5 1562.5 122.5 1561.5 123.5 1559.5 162.5 1555.5 165.5 1555.5 172.5;1509.5 141.5 1516.5 138.5 1529.5 139.5 1540.5 145.5 1548.5 155.5 1549.5 159.5 1549.5 184.5 1550.5 187.5 1552.5 188.5 1558.5 197.5 1558.5 218.5 1559.5 219.5 1561.5 250.5 1562.5 251.5 1563.5 266.5 1565.5 274.5 1565.5 285.5 1566.5 286.5 1567.5 334.5 1564.5 346.5 1563.5 361.5 1561.5 365.5 1560.5 382.5 1558.5 387.5 1558.5 393.5 1557.5 394.5 1557.5 400.5 1555.5 405.5 1554.5 415.5 1552.5 419.5 1545.5 450.5 1538.5 470.5 1538.5 475.5 1535.5 478.5 1535.5 482.5 1531.5 493.5 1527.5 510.5 1525.5 531.5 1524.5 532.5 1525.5 583.5 1524.5 584.5 1524.5 592.5 1522.5 596.5 1522.5 602.5 1516.5 620.5 1508.5 634.5 1496.5 650.5 1486.5 661.5 1479.5 671.5 1472.5 685.5 1471.5 697.5 1470.5 698.5 1470.5 714.5 1472.5 721.5 1473.5 743.5 1475.5 745.5 1477.5 760.5 1480.5 764.5 1480.5 772.5 1479.5 773.5 1478.5 783.5 1474.5 787.5 1474.5 793.5 1471.5 804.5 1467.5 808.5 1463.5 815.5 1460.5 834.5 1455.5 845.5 1454.5 861.5 1459.5 865.5;1019.5 157.5 1019.5 159.5 1021.5 161.5 1021.5 165.5 1023.5 165.5 1025.5 167.5 1027.5 177.5;1565.5 189.5 1563.5 193.5 1557.5 195.5;1029.5 211.5 1030.5 222.5 1028.5 225.5;1024.5 232.5 1029.5 232.5 1029.5 227.5 1030.5 226.5 1029.5 224.5;878.5 413.5 885.5 413.5 891.5 415.5 907.5 415.5 911.5 413.5 915.5 413.5 917.5 415.5 921.5 415.5 928.5 424.5 932.5 432.5 933.5 445.5 934.5 446.5 934.5 488.5 935.5 489.5 935.5 495.5 940.5 497.5 942.5 500.5 943.5 514.5 950.5 530.5 954.5 534.5 955.5 538.5 959.5 542.5 963.5 550.5 974.5 562.5 976.5 562.5 985.5 567.5 999.5 569.5 1004.5 575.5 1026.5 575.5 1027.5 576.5 1037.5 576.5 1038.5 577.5 1052.5 577.5 1065.5 580.5 1079.5 588.5 1088.5 596.5 1097.5 609.5 1101.5 619.5 1102.5 634.5 1104.5 639.5 1104.5 668.5 1109.5 679.5 1123.5 694.5 1124.5 698.5 1115.5 707.5 1096.5 722.5 1082.5 721.5 1063.5 715.5 1056.5 715.5 1052.5 717.5 1040.5 716.5 1022.5 705.5 1013.5 702.5 1009.5 702.5;930.5 501.5 930.5 497.5 934.5 495.5 933.5 496.5 933.5 504.5 935.5 506.5;933.5 522.5 933.5 529.5 935.5 531.5 934.5 534.5 934.5 561.5 935.5 562.5 934.5 577.5 935.5 578.5 935.5 585.5 931.5 602.5 926.5 607.5 925.5 612.5 921.5 615.5;849.5 547.5 839.5 538.5 833.5 538.5 821.5 546.5 818.5 550.5 813.5 550.5 811.5 553.5 811.5 573.5 793.5 574.5 791.5 572.5 773.5 571.5 772.5 570.5 755.5 569.5 754.5 568.5 753.5 569.5;852.5 550.5 861.5 559.5 863.5 559.5;991.5 572.5 1001.5 572.5;633.5 575.5 628.5 576.5 628.5 568.5 562.5 568.5 561.5 569.5 539.5 570.5 538.5 571.5 527.5 572.5 514.5 576.5 504.5 581.5 491.5 590.5 481.5 599.5 478.5 600.5;859.5 582.5 848.5 578.5 845.5 574.5 842.5 573.5 840.5 574.5 811.5 573.5;977.5 582.5 981.5 582.5 984.5 578.5 999.5 578.5 1001.5 579.5 1004.5 576.5 1003.5 578.5;907.5 594.5 907.5 596.5 905.5 597.5 899.5 591.5;448.5 637.5 441.5 638.5 439.5 641.5 436.5 641.5 431.5 645.5 428.5 645.5 424.5 648.5 417.5 649.5 415.5 651.5 412.5 651.5 391.5 658.5 379.5 659.5 376.5 661.5 370.5 661.5 369.5 662.5 353.5 663.5 352.5 665.5 346.5 665.5 344.5 663.5 332.5 663.5 321.5 667.5;882.5 648.5 878.5 653.5 877.5 658.5 875.5 660.5 876.5 665.5 880.5 665.5 880.5 661.5 878.5 661.5 876.5 659.5;1145.5 712.5 1140.5 711.5 1127.5 697.5 1124.5 697.5;1148.5 715.5 1145.5 718.5 1146.5 721.5 1150.5 722.5 1150.5 726.5 1152.5 728.5 1158.5 728.5 1199.5 769.5 1205.5 772.5 1205.5 774.5 1214.5 783.5 1216.5 787.5 1226.5 794.5 1230.5 794.5 1235.5 791.5 1240.5 791.5 1241.5 790.5 1244.5 791.5 1244.5 796.5 1247.5 803.5 1245.5 811.5 1253.5 821.5 1253.5 825.5 1250.5 827.5 1248.5 826.5 1238.5 826.5 1237.5 825.5 1225.5 826.5 1214.5 833.5 1205.5 841.5 1198.5 849.5 1195.5 862.5 1195.5 867.5 1193.5 872.5 1192.5 882.5 1195.5 885.5 1202.5 885.5 1221.5 890.5 1225.5 893.5 1227.5 893.5 1230.5 897.5 1232.5 897.5 1235.5 901.5 1237.5 916.5 1248.5 927.5 1256.5 929.5 1258.5 928.5 1279.5 929.5 1282.5 932.5 1276.5 949.5 1273.5 949.5 1270.5 951.5 1269.5 958.5 1265.5 962.5 1262.5 971.5 1258.5 974.5 1258.5 979.5 1257.5 980.5 1258.5 986.5 1256.5 992.5 1257.5 1006.5 1256.5 1007.5 1256.5 1029.5 1255.5 1030.5 1256.5 1032.5 1255.5 1067.5 1257.5 1069.5 1256.5 1147.5 1255.5 1148.5 1255.5 1155.5 1252.5 1158.5 1247.5 1159.5 1238.5 1169.5 1234.5 1169.5 1224.5 1177.5 1218.5 1176.5 1214.5 1172.5 1212.5 1166.5;727.5 728.5 728.5 731.5 727.5 737.5 702.5 738.5 699.5 740.5 675.5 745.5 665.5 749.5 660.5 749.5 650.5 753.5 647.5 756.5 640.5 756.5 626.5 744.5 621.5 733.5 615.5 725.5 615.5 723.5 612.5 720.5 612.5 721.5 613.5 722.5 613.5 721.5;730.5 743.5 730.5 736.5 787.5 734.5 803.5 730.5 806.5 727.5;630.5 769.5 627.5 769.5 611.5 785.5 608.5 790.5 594.5 805.5 577.5 827.5 577.5 835.5 573.5 838.5 573.5 842.5 571.5 845.5 569.5 853.5 568.5 868.5 567.5 869.5 566.5 915.5 565.5 916.5 565.5 922.5 567.5 927.5 567.5 939.5;1201.5 788.5 1214.5 789.5 1215.5 787.5 1214.5 789.5;526.5 915.5 526.5 918.5 529.5 923.5 537.5 931.5 542.5 931.5;1290.5 950.5 1291.5 935.5 1290.5 932.5 1287.5 932.5 1284.5 929.5 1285.5 921.5 1287.5 918.5 1286.5 911.5 1290.5 905.5 1290.5 880.5 1289.5 879.5 1288.5 869.5 1285.5 864.5 1285.5 859.5 1281.5 850.5 1276.5 843.5 1276.5 839.5 1281.5 836.5 1293.5 835.5 1294.5 834.5 1304.5 834.5 1328.5 842.5 1331.5 842.5 1341.5 846.5 1347.5 851.5 1348.5 849.5 1346.5 850.5;569.5 983.5 569.5 994.5 571.5 1002.5 569.5 1006.5 569.5 1012.5 572.5 1016.5 575.5 1016.5;662.5 1022.5 664.5 1024.5 666.5 1029.5 665.5 1030.5 666.5 1030.5;574.5 1023.5 566.5 1023.5 567.5 1017.5 570.5 1014.5;314.5 1041.5 321.5 1038.5 346.5 1039.5 348.5 1037.5 351.5 1037.5 353.5 1041.5 375.5 1045.5 398.5 1054.5 406.5 1059.5 410.5 1060.5 418.5 1066.5 420.5 1066.5 427.5 1071.5 432.5 1077.5 434.5 1077.5;562.5 1045.5 563.5 1029.5 565.5 1028.5 566.5 1023.5;577.5 1069.5 576.5 1081.5 573.5 1084.5 573.5 1091.5;562.5 1073.5 555.5 1089.5 549.5 1095.5 542.5 1098.5 531.5 1099.5 531.5 1102.5 527.5 1106.5 522.5 1107.5 491.5 1107.5 478.5 1104.5 470.5 1104.5 468.5 1101.5 464.5 1100.5 443.5 1084.5 441.5 1079.5 438.5 1078.5 437.5 1076.5;926.5 1088.5 917.5 1093.5 905.5 1097.5 901.5 1104.5 861.5 1105.5 860.5 1106.5 847.5 1107.5 826.5 1113.5 818.5 1113.5 817.5 1114.5 785.5 1114.5 784.5 1113.5 772.5 1113.5 771.5 1112.5 764.5 1112.5 755.5 1110.5 747.5 1110.5 738.5 1108.5 726.5 1108.5 725.5 1107.5 714.5 1107.5 713.5 1106.5 689.5 1106.5 688.5 1107.5 668.5 1107.5 667.5 1108.5 627.5 1108.5 625.5 1110.5 621.5 1111.5 611.5 1110.5 609.5 1108.5 604.5 1108.5 602.5 1106.5 596.5 1106.5 594.5 1109.5 587.5 1109.5;979.5 1095.5 972.5 1097.5 969.5 1100.5 969.5 1105.5 958.5 1105.5 957.5 1104.5 902.5 1104.5 902.5 1103.5;571.5 1100.5 571.5 1102.5 573.5 1103.5 573.5 1110.5 579.5 1109.5;557.5 1109.5 553.5 1109.5 551.5 1107.5 528.5 1107.5 530.5 1103.5;1216.5 1109.5 1211.5 1109.5 1210.5 1110.5 1212.5 1112.5 1224.5 1115.5 1235.5 1122.5 1237.5 1124.5 1237.5 1126.5 1244.5 1132.5 1249.5 1143.5 1252.5 1146.5 1256.5 1147.5;604.5 1114.5 608.5 1114.5 610.5 1111.5 608.5 1113.5 609.5 1113.5;542.5 1116.5 547.5 1116.5 557.5 1126.5 561.5 1132.5 576.5 1147.5 585.5 1154.5 591.5 1155.5 596.5 1160.5 604.5 1160.5 620.5 1177.5 621.5 1182.5 628.5 1190.5 628.5 1193.5 631.5 1199.5 634.5 1212.5 635.5 1251.5 636.5 1252.5 638.5 1286.5 641.5 1290.5 640.5 1302.5 642.5 1304.5 642.5 1316.5 644.5 1322.5 645.5 1333.5 648.5 1343.5 650.5 1357.5 652.5 1361.5 652.5 1365.5 658.5 1385.5 659.5 1395.5 661.5 1397.5 663.5 1406.5 666.5 1409.5 666.5 1416.5 668.5 1419.5 668.5 1422.5 673.5 1435.5 673.5 1441.5 675.5 1446.5 674.5 1449.5 666.5 1451.5 664.5 1453.5 661.5 1453.5 654.5 1459.5 652.5 1459.5;578.5 1127.5 581.5 1133.5 588.5 1137.5;1262.5 1142.5 1262.5 1153.5 1258.5 1156.5 1256.5 1165.5 1256.5 1167.5 1258.5 1169.5 1258.5 1177.5 1256.5 1180.5 1256.5 1195.5 1258.5 1197.5 1257.5 1204.5 1254.5 1207.5 1249.5 1218.5 1242.5 1226.5 1240.5 1231.5 1237.5 1233.5 1236.5 1237.5 1229.5 1247.5 1225.5 1258.5 1226.5 1261.5 1225.5 1269.5 1222.5 1271.5 1222.5 1310.5 1224.5 1312.5 1224.5 1321.5 1225.5 1322.5 1226.5 1335.5 1230.5 1355.5 1230.5 1374.5 1228.5 1381.5 1226.5 1410.5 1224.5 1412.5 1224.5 1416.5 1211.5 1419.5 1169.5 1420.5 1168.5 1421.5 1159.5 1421.5 1158.5 1422.5 1142.5 1423.5 1134.5 1425.5 1104.5 1425.5 1094.5 1423.5 1084.5 1416.5 1080.5 1415.5 1078.5 1412.5 1076.5 1412.5 1074.5 1410.5 1044.5 1411.5 1043.5 1412.5 1019.5 1411.5;595.5 1149.5 591.5 1149.5 591.5 1154.5 590.5 1153.5 589.5 1155.5;1222.5 1206.5 1223.5 1196.5 1224.5 1195.5 1224.5 1187.5 1226.5 1182.5 1226.5 1177.5 1227.5 1176.5 1227.5 1177.5 1226.5 1178.5;1405.5 1408.5 1414.5 1407.5 1418.5 1401.5 1419.5 1397.5 1418.5 1391.5 1414.5 1385.5 1407.5 1383.5 1390.5 1383.5 1378.5 1386.5 1375.5 1389.5 1374.5 1397.5 1357.5 1410.5 1340.5 1428.5 1333.5 1438.5 1327.5 1450.5 1327.5 1453.5 1325.5 1457.5 1325.5 1469.5 1326.5 1472.5 1332.5 1477.5 1338.5 1477.5 1349.5 1483.5 1354.5 1488.5 1356.5 1492.5 1356.5 1501.5 1354.5 1506.5 1361.5 1513.5 1374.5 1531.5 1374.5 1535.5 1379.5 1545.5 1382.5 1556.5 1382.5 1577.5 1381.5 1578.5 1381.5 1590.5 1380.5 1591.5 1381.5 1592.5 1381.5 1598.5 1389.5 1619.5 1389.5 1634.5 1388.5 1635.5 1388.5 1646.5 1387.5 1647.5 1388.5 1662.5 1390.5 1668.5 1415.5 1697.5 1423.5 1710.5;1302.5 1520.5 1318.5 1534.5 1321.5 1535.5 1321.5 1537.5 1337.5 1553.5 1336.5 1556.5;1294.5 1547.5 1310.5 1530.5;1357.5 1557.5 1346.5 1547.5 1344.5 1549.5 1344.5 1548.5;338.5 1686.5 357.5 1685.5 358.5 1686.5 374.5 1688.5 379.5 1690.5 385.5 1695.5 395.5 1706.5 399.5 1706.5;332.5 1696.5 329.5 1699.5 323.5 1701.5;332.5 1743.5 335.5 1749.5 347.5 1755.5 352.5 1755.5 355.5 1757.5 359.5 1757.5 364.5 1763.5;716.5 567.5 752.5 567.5;667.5 573.5 676.5 573.5 677.5 572.5;906.5 575.5 917.5 576.5;948.5 576.5 973.5 576.5 974.5 577.5 982.5 577.5 983.5 578.5 982.5 579.5 983.5 579.5;936.5 577.5 945.5 578.5 948.5 576.5;874.5 665.5 854.5 686.5 851.5 691.5 848.5 691.5 830.5 710.5 819.5 720.5 816.5 721.5 813.5 724.5 814.5 724.5;872.5 669.5 855.5 685.5;1115.5 687.5 1122.5 693.5;841.5 698.5 831.5 709.5;1141.5 712.5 1143.5 717.5 1147.5 716.5;1530.5 724.5 1536.5 724.5 1538.5 726.5 1541.5 726.5 1545.5 731.5 1545.5 738.5 1544.5 739.5 1544.5 748.5 1546.5 757.5 1545.5 779.5 1528.5 787.5 1513.5 787.5 1507.5 785.5 1498.5 785.5 1482.5 772.5;719.5 738.5 719.5 745.5 714.5 753.5 713.5 758.5;640.5 757.5 632.5 765.5 629.5 765.5 627.5 767.5 627.5 769.5;1229.5 795.5 1230.5 799.5 1239.5 807.5 1244.5 809.5 1246.5 808.5;1267.5 836.5 1269.5 836.5 1276.5 840.5;1289.5 908.5 1291.5 910.5 1291.5 914.5 1288.5 916.5 1291.5 914.5;915.5 963.5 918.5 970.5 918.5 978.5 920.5 988.5;1258.5 1086.5 1271.5 1086.5;619.5 1102.5 624.5 1102.5 628.5 1108.5;1242.5 1117.5 1239.5 1121.5;586.5 1137.5 586.5 1144.5 589.5 1145.5 592.5 1148.5 591.5 1146.5 591.5 1147.5;1325.5 1496.5 1327.5 1509.5 1321.5 1517.5 1321.5 1520.5 1319.5 1522.5 1317.5 1522.5 1314.5 1526.5";
      private static const ROADS_MINOR:String = "699.5 48.5 702.5 54.5 703.5 76.5 706.5 86.5 706.5 92.5 709.5 100.5 712.5 103.5 717.5 114.5 723.5 122.5 723.5 124.5 739.5 140.5 742.5 145.5 752.5 155.5 759.5 160.5;1638.5 51.5 1638.5 56.5 1636.5 61.5 1630.5 91.5 1630.5 107.5 1631.5 108.5 1632.5 118.5 1639.5 139.5 1645.5 148.5 1649.5 151.5 1650.5 154.5 1658.5 162.5 1660.5 162.5 1662.5 164.5 1663.5 175.5;1592.5 73.5 1584.5 81.5 1581.5 86.5 1578.5 95.5 1576.5 97.5 1575.5 105.5;1234.5 79.5 1244.5 75.5 1250.5 75.5 1251.5 74.5 1271.5 76.5 1272.5 78.5 1264.5 118.5 1252.5 146.5 1250.5 180.5 1247.5 192.5 1242.5 200.5 1239.5 201.5 1227.5 213.5 1225.5 213.5 1213.5 222.5 1210.5 226.5 1207.5 235.5 1205.5 255.5 1203.5 261.5 1202.5 304.5 1204.5 313.5 1210.5 323.5 1224.5 339.5 1229.5 343.5 1234.5 352.5 1237.5 355.5 1247.5 357.5 1251.5 356.5 1277.5 356.5 1288.5 352.5 1291.5 352.5 1299.5 345.5 1301.5 341.5 1304.5 326.5 1305.5 273.5 1303.5 263.5 1303.5 242.5 1306.5 228.5 1310.5 223.5 1312.5 223.5 1336.5 248.5 1341.5 274.5 1348.5 282.5 1354.5 285.5 1360.5 285.5 1361.5 288.5 1367.5 288.5 1371.5 290.5 1378.5 290.5 1379.5 291.5 1402.5 290.5 1407.5 291.5 1429.5 299.5 1444.5 308.5 1454.5 318.5 1463.5 333.5 1475.5 346.5 1488.5 348.5;1017.5 83.5 1026.5 93.5 1030.5 96.5 1032.5 96.5 1035.5 100.5 1039.5 100.5 1045.5 106.5 1046.5 111.5 1052.5 121.5 1057.5 136.5 1061.5 143.5 1068.5 153.5 1075.5 160.5 1077.5 160.5;1123.5 91.5 1123.5 86.5 1126.5 83.5 1138.5 82.5 1142.5 81.5 1146.5 78.5 1154.5 78.5 1158.5 80.5 1169.5 80.5 1180.5 83.5 1186.5 89.5 1192.5 119.5 1198.5 134.5 1201.5 137.5 1202.5 140.5 1217.5 155.5 1223.5 159.5 1227.5 160.5;1757.5 108.5 1753.5 119.5 1748.5 125.5 1738.5 129.5 1731.5 133.5 1724.5 139.5 1715.5 143.5 1704.5 144.5 1703.5 143.5 1694.5 143.5 1693.5 142.5 1685.5 142.5 1684.5 143.5 1667.5 142.5 1653.5 146.5 1651.5 148.5;1573.5 113.5 1571.5 121.5 1571.5 127.5 1568.5 134.5 1569.5 143.5 1568.5 144.5 1567.5 181.5 1566.5 182.5;1478.5 128.5 1483.5 123.5 1484.5 119.5 1488.5 117.5 1497.5 108.5 1505.5 105.5 1523.5 101.5 1527.5 96.5 1527.5 93.5 1532.5 83.5 1533.5 76.5 1550.5 59.5 1583.5 51.5 1590.5 51.5 1593.5 54.5;1475.5 131.5 1466.5 144.5 1466.5 174.5 1465.5 175.5 1466.5 191.5 1475.5 203.5 1485.5 207.5 1493.5 215.5 1494.5 222.5 1496.5 225.5 1507.5 225.5 1511.5 221.5 1511.5 216.5 1509.5 212.5 1501.5 212.5 1493.5 214.5 1493.5 215.5;1566.5 133.5 1566.5 142.5 1569.5 143.5;1565.5 156.5 1565.5 143.5 1560.5 142.5;1426.5 159.5 1424.5 153.5 1424.5 143.5 1426.5 135.5 1440.5 126.5 1452.5 114.5 1459.5 110.5 1470.5 110.5 1475.5 114.5 1478.5 114.5 1485.5 118.5;1079.5 163.5 1081.5 163.5 1085.5 167.5 1088.5 181.5 1098.5 198.5 1099.5 203.5;1229.5 163.5 1251.5 165.5;763.5 164.5 765.5 164.5 773.5 172.5 780.5 176.5;1666.5 176.5 1667.5 195.5 1670.5 203.5 1674.5 209.5 1674.5 212.5 1680.5 223.5 1681.5 228.5 1686.5 236.5 1698.5 248.5 1740.5 279.5 1745.5 280.5 1756.5 275.5 1781.5 273.5 1800.5 267.5 1813.5 266.5 1815.5 263.5 1818.5 262.5 1821.5 257.5 1822.5 252.5 1826.5 246.5 1826.5 243.5 1819.5 237.5 1812.5 235.5 1808.5 232.5 1795.5 231.5 1788.5 233.5 1782.5 243.5;789.5 186.5 798.5 195.5 809.5 209.5 811.5 213.5 811.5 216.5 814.5 216.5 823.5 228.5 829.5 239.5 832.5 248.5 832.5 263.5 830.5 266.5 830.5 270.5 818.5 271.5 794.5 282.5 790.5 282.5 789.5 281.5 789.5 274.5 793.5 263.5 792.5 238.5 794.5 232.5 798.5 226.5;1102.5 204.5 1102.5 207.5 1104.5 211.5 1104.5 216.5 1107.5 219.5 1114.5 221.5 1116.5 223.5 1119.5 223.5 1120.5 225.5 1141.5 239.5 1152.5 243.5 1165.5 245.5 1171.5 247.5 1181.5 253.5 1190.5 255.5 1192.5 257.5 1200.5 260.5 1204.5 260.5;580.5 222.5 570.5 222.5 566.5 225.5 560.5 225.5 547.5 229.5 536.5 230.5 526.5 225.5 500.5 199.5 493.5 197.5 488.5 197.5 484.5 195.5 478.5 189.5 477.5 179.5 496.5 159.5 509.5 150.5 516.5 150.5 519.5 153.5 520.5 156.5 519.5 163.5 521.5 165.5 523.5 166.5 529.5 165.5 530.5 164.5 529.5 156.5 520.5 156.5;801.5 222.5 811.5 216.5;582.5 225.5 587.5 225.5 594.5 232.5 597.5 241.5 595.5 260.5 597.5 264.5 611.5 277.5 614.5 285.5;1379.5 231.5 1377.5 239.5 1370.5 255.5 1370.5 263.5 1372.5 267.5 1371.5 270.5 1362.5 281.5;921.5 237.5 921.5 241.5 924.5 245.5 930.5 259.5;1249.5 250.5 1249.5 241.5 1258.5 227.5 1258.5 218.5 1256.5 211.5 1243.5 199.5;645.5 257.5 645.5 253.5 647.5 252.5 658.5 251.5 660.5 252.5 661.5 255.5 661.5 263.5;893.5 259.5 884.5 268.5;664.5 267.5 664.5 270.5 667.5 273.5 671.5 275.5 675.5 275.5 681.5 278.5 688.5 284.5 691.5 284.5 699.5 280.5 710.5 280.5 721.5 285.5 744.5 285.5 745.5 284.5 751.5 285.5;646.5 269.5 645.5 281.5 643.5 281.5 640.5 285.5 638.5 285.5;972.5 271.5 962.5 271.5 961.5 272.5;868.5 282.5 862.5 276.5 853.5 271.5 849.5 271.5 845.5 269.5 830.5 270.5;654.5 285.5 652.5 285.5 649.5 282.5 645.5 281.5;1074.5 285.5 1080.5 283.5 1089.5 276.5 1098.5 267.5 1098.5 265.5 1102.5 262.5 1109.5 250.5 1109.5 247.5 1112.5 241.5 1114.5 233.5 1115.5 225.5 1116.5 224.5 1119.5 225.5 1119.5 224.5;656.5 288.5 670.5 299.5;752.5 288.5 756.5 288.5 764.5 292.5 773.5 292.5 781.5 288.5 785.5 288.5;1072.5 288.5 1066.5 288.5 1046.5 292.5 1037.5 292.5;629.5 289.5 636.5 288.5 638.5 291.5 656.5 305.5;940.5 290.5 949.5 314.5 953.5 317.5 953.5 320.5 959.5 327.5 963.5 334.5 966.5 346.5 966.5 356.5 964.5 363.5 964.5 369.5 970.5 374.5 971.5 379.5 970.5 380.5 970.5 386.5 973.5 388.5;1030.5 293.5 1018.5 294.5 1017.5 295.5 996.5 296.5 970.5 305.5 952.5 316.5;1533.5 297.5 1533.5 308.5 1530.5 318.5 1521.5 334.5 1513.5 344.5 1511.5 348.5 1511.5 351.5 1509.5 353.5 1509.5 364.5 1507.5 372.5 1507.5 386.5 1504.5 393.5 1493.5 399.5 1479.5 402.5 1470.5 402.5 1470.5 419.5 1474.5 434.5 1474.5 451.5 1472.5 457.5 1470.5 477.5 1466.5 491.5 1464.5 518.5 1458.5 529.5 1443.5 549.5 1441.5 555.5 1438.5 559.5 1438.5 563.5 1420.5 582.5 1399.5 597.5 1396.5 601.5 1380.5 614.5 1376.5 619.5 1372.5 619.5 1366.5 612.5 1363.5 604.5 1361.5 577.5 1359.5 570.5 1353.5 560.5;877.5 299.5 877.5 307.5 875.5 307.5;673.5 300.5 675.5 301.5 680.5 296.5 688.5 287.5 688.5 284.5;628.5 305.5 632.5 307.5 651.5 323.5 655.5 325.5 659.5 321.5;1805.5 308.5 1813.5 294.5 1817.5 284.5 1817.5 279.5 1813.5 270.5 1813.5 266.5;618.5 312.5 616.5 318.5 616.5 332.5 618.5 337.5 622.5 341.5 628.5 344.5 637.5 345.5 642.5 347.5 654.5 329.5 655.5 325.5;675.5 314.5 683.5 322.5 684.5 324.5 683.5 326.5 680.5 329.5 676.5 329.5 670.5 323.5 668.5 323.5;1788.5 334.5 1788.5 339.5 1779.5 348.5 1774.5 360.5 1770.5 365.5 1762.5 367.5 1760.5 369.5 1752.5 370.5 1746.5 375.5 1737.5 377.5 1728.5 375.5 1719.5 375.5 1710.5 381.5 1708.5 381.5 1695.5 394.5 1690.5 401.5 1689.5 408.5 1686.5 409.5 1680.5 424.5 1671.5 437.5 1671.5 442.5 1666.5 451.5 1666.5 454.5 1665.5 455.5 1655.5 456.5 1650.5 462.5 1649.5 467.5 1647.5 470.5 1629.5 470.5 1615.5 467.5 1587.5 467.5 1582.5 469.5 1575.5 469.5 1577.5 472.5 1580.5 472.5 1581.5 469.5;890.5 351.5 889.5 361.5 892.5 364.5 895.5 365.5 895.5 374.5 897.5 377.5 897.5 383.5 906.5 397.5 914.5 406.5 923.5 406.5 930.5 400.5 937.5 396.5 942.5 395.5 944.5 393.5 947.5 393.5 953.5 390.5 963.5 389.5 967.5 386.5 970.5 386.5;1491.5 351.5 1500.5 351.5 1509.5 353.5;1353.5 357.5 1353.5 355.5 1356.5 351.5 1357.5 321.5 1362.5 308.5 1364.5 306.5 1364.5 303.5 1368.5 297.5 1370.5 289.5;1350.5 360.5 1347.5 365.5 1345.5 372.5 1346.5 399.5 1344.5 407.5 1343.5 428.5 1342.5 429.5 1340.5 449.5;1002.5 371.5 996.5 380.5 995.5 384.5 991.5 389.5 989.5 395.5 985.5 395.5 979.5 391.5 977.5 391.5;660.5 382.5 656.5 380.5 645.5 369.5 642.5 364.5 637.5 363.5 630.5 366.5 621.5 375.5 618.5 381.5 611.5 388.5 602.5 393.5;1780.5 383.5 1775.5 384.5 1772.5 386.5 1768.5 402.5 1765.5 406.5 1757.5 404.5 1756.5 403.5 1756.5 392.5 1759.5 387.5 1761.5 377.5 1761.5 368.5;665.5 386.5 679.5 399.5 684.5 407.5 688.5 410.5 688.5 414.5 694.5 424.5 702.5 448.5 705.5 452.5 716.5 483.5 721.5 492.5 722.5 497.5 726.5 501.5 729.5 508.5 734.5 514.5 749.5 527.5 750.5 535.5 753.5 540.5 753.5 545.5 755.5 549.5 755.5 556.5 752.5 562.5 753.5 578.5 761.5 591.5 761.5 604.5 768.5 611.5 769.5 623.5 780.5 636.5 779.5 659.5 785.5 668.5 786.5 685.5;843.5 395.5 838.5 394.5 835.5 392.5 835.5 388.5 838.5 379.5 837.5 371.5 819.5 353.5 811.5 338.5 796.5 323.5 795.5 313.5 790.5 292.5 790.5 285.5;597.5 397.5 575.5 408.5 573.5 410.5 571.5 410.5;848.5 398.5 852.5 399.5 870.5 409.5 876.5 410.5;844.5 400.5 839.5 409.5 839.5 413.5 836.5 415.5 829.5 432.5 825.5 438.5 817.5 446.5 803.5 454.5 793.5 457.5 791.5 452.5 791.5 441.5 789.5 437.5;1600.5 408.5 1600.5 406.5 1596.5 400.5 1583.5 387.5 1568.5 374.5 1561.5 372.5;1603.5 409.5 1603.5 413.5 1609.5 431.5 1610.5 444.5 1611.5 445.5 1610.5 467.5;1162.5 410.5 1173.5 410.5 1176.5 411.5 1177.5 413.5 1196.5 413.5 1202.5 415.5 1207.5 415.5 1211.5 417.5 1241.5 418.5 1243.5 422.5 1252.5 431.5 1270.5 461.5 1274.5 465.5 1281.5 468.5 1290.5 469.5 1295.5 466.5 1307.5 463.5 1322.5 463.5;1389.5 410.5 1365.5 401.5 1352.5 398.5 1346.5 398.5;570.5 413.5 566.5 414.5 558.5 421.5 553.5 427.5 550.5 436.5;1158.5 413.5 1151.5 413.5 1145.5 419.5 1144.5 422.5 1130.5 434.5 1128.5 439.5 1118.5 448.5 1112.5 448.5 1104.5 452.5 1094.5 454.5 1080.5 454.5 1079.5 453.5 1070.5 453.5 1064.5 451.5 1052.5 451.5 1051.5 452.5 1051.5 457.5 1039.5 473.5 1039.5 477.5 1037.5 479.5 1036.5 483.5 1036.5 485.5 1039.5 487.5 1038.5 495.5 1039.5 496.5 1039.5 505.5 1042.5 521.5 1045.5 528.5 1050.5 534.5 1067.5 542.5 1088.5 541.5 1096.5 545.5 1101.5 546.5 1109.5 554.5 1111.5 581.5 1113.5 588.5 1113.5 603.5 1114.5 604.5 1116.5 641.5 1115.5 642.5 1115.5 652.5 1114.5 654.5 1111.5 658.5 1104.5 659.5;1394.5 414.5 1399.5 420.5 1405.5 432.5 1412.5 452.5 1419.5 461.5 1424.5 461.5 1435.5 464.5 1443.5 464.5 1460.5 457.5 1472.5 457.5;415.5 417.5 427.5 413.5 451.5 388.5 457.5 385.5 480.5 382.5 481.5 381.5 493.5 381.5 504.5 384.5 534.5 385.5 536.5 387.5 540.5 387.5 547.5 395.5 551.5 413.5 554.5 416.5 560.5 419.5;786.5 433.5 777.5 430.5 775.5 428.5 756.5 423.5 743.5 413.5 735.5 404.5 726.5 398.5 711.5 397.5 703.5 399.5 696.5 402.5 690.5 408.5;664.5 454.5 671.5 443.5 679.5 424.5 683.5 418.5 688.5 414.5;661.5 456.5 661.5 458.5 646.5 473.5;1349.5 466.5 1353.5 467.5 1355.5 466.5 1370.5 467.5 1387.5 473.5;789.5 470.5 796.5 467.5 799.5 477.5 793.5 500.5 772.5 523.5 769.5 529.5 764.5 534.5 753.5 539.5 753.5 540.5;619.5 473.5 617.5 473.5 601.5 464.5 598.5 464.5 594.5 461.5 587.5 459.5 583.5 456.5 580.5 456.5 578.5 454.5 567.5 450.5 560.5 446.5 554.5 440.5 551.5 433.5;909.5 473.5 911.5 471.5 912.5 466.5 914.5 465.5 914.5 459.5 915.5 458.5 914.5 419.5 917.5 416.5 915.5 417.5;1404.5 473.5 1406.5 473.5 1417.5 462.5;620.5 476.5 623.5 476.5 637.5 485.5 638.5 485.5 640.5 479.5;780.5 476.5 778.5 476.5 772.5 480.5 763.5 488.5 742.5 509.5 737.5 516.5;906.5 476.5 904.5 476.5 898.5 483.5 897.5 496.5 898.5 497.5 899.5 511.5 898.5 512.5 898.5 517.5 893.5 524.5 894.5 525.5 893.5 527.5 893.5 551.5 896.5 556.5 896.5 560.5 899.5 562.5 902.5 569.5 902.5 572.5 905.5 575.5 901.5 579.5 899.5 591.5 894.5 598.5 894.5 610.5 895.5 611.5 894.5 612.5 894.5 619.5 896.5 627.5 885.5 639.5 875.5 647.5 834.5 648.5 830.5 646.5 829.5 641.5;1390.5 476.5 1401.5 476.5;1338.5 481.5 1339.5 499.5 1340.5 500.5 1341.5 510.5;1147.5 487.5 1137.5 487.5 1136.5 481.5 1133.5 477.5 1132.5 473.5 1126.5 466.5 1119.5 451.5 1119.5 447.5;476.5 505.5 476.5 501.5 481.5 493.5 497.5 475.5 512.5 464.5 538.5 449.5 549.5 434.5 548.5 434.5;927.5 509.5 928.5 498.5 930.5 498.5;1663.5 510.5 1663.5 489.5 1660.5 476.5 1654.5 470.5 1649.5 470.5 1648.5 469.5;1665.5 513.5 1665.5 520.5 1668.5 534.5 1668.5 551.5 1669.5 555.5 1685.5 571.5 1692.5 576.5 1695.5 576.5 1696.5 572.5 1699.5 571.5 1702.5 568.5 1700.5 563.5 1697.5 562.5 1693.5 563.5 1693.5 567.5 1697.5 571.5;925.5 517.5 921.5 525.5 910.5 537.5 906.5 545.5 908.5 556.5 910.5 560.5 920.5 571.5 920.5 574.5 916.5 577.5 915.5 583.5 912.5 586.5 909.5 596.5 907.5 597.5 906.5 610.5 895.5 611.5;1341.5 521.5 1340.5 522.5 1340.5 540.5 1342.5 546.5 1348.5 553.5 1350.5 558.5;716.5 556.5 715.5 579.5 716.5 580.5 718.5 610.5 719.5 611.5 719.5 634.5 718.5 635.5 718.5 644.5 717.5 645.5 717.5 684.5 718.5 685.5 718.5 694.5 721.5 704.5 721.5 711.5 723.5 712.5 724.5 722.5;874.5 561.5 870.5 544.5 865.5 536.5 857.5 531.5 856.5 524.5 865.5 518.5 874.5 518.5 893.5 524.5;865.5 583.5 885.5 584.5;854.5 589.5 805.5 588.5 801.5 585.5 800.5 574.5;905.5 616.5 902.5 621.5 897.5 625.5 899.5 624.5;928.5 624.5 928.5 621.5 933.5 617.5 933.5 615.5 935.5 613.5 942.5 612.5 943.5 613.5 955.5 614.5 962.5 612.5 967.5 607.5 976.5 607.5 993.5 621.5 999.5 624.5 1002.5 624.5 1016.5 629.5 1020.5 633.5 1026.5 634.5 1036.5 640.5 1039.5 640.5 1044.5 644.5 1066.5 655.5 1069.5 658.5 1082.5 661.5 1082.5 663.5 1093.5 672.5 1093.5 674.5 1098.5 680.5 1099.5 683.5 1102.5 685.5 1111.5 699.5 1116.5 704.5 1119.5 703.5;664.5 636.5 669.5 612.5 669.5 591.5 666.5 580.5 666.5 572.5 660.5 572.5 657.5 569.5 636.5 570.5 634.5 568.5 628.5 568.5;1740.5 637.5 1741.5 638.5 1741.5 645.5 1740.5 646.5 1733.5 646.5 1728.5 644.5 1728.5 639.5 1734.5 633.5 1736.5 627.5 1736.5 602.5 1739.5 603.5 1779.5 603.5 1780.5 602.5 1795.5 602.5 1796.5 601.5 1810.5 602.5 1811.5 601.5 1818.5 601.5 1819.5 598.5 1822.5 598.5 1826.5 596.5 1834.5 596.5 1850.5 605.5 1853.5 605.5 1863.5 612.5 1872.5 625.5 1877.5 635.5 1891.5 650.5 1892.5 663.5 1900.5 666.5;661.5 640.5 652.5 654.5 646.5 661.5;914.5 649.5 914.5 652.5 912.5 653.5 910.5 658.5 896.5 661.5;1065.5 658.5 1068.5 658.5 1065.5 661.5 1065.5 664.5 1060.5 668.5 1058.5 672.5 1054.5 690.5 1048.5 701.5 1047.5 717.5;893.5 664.5 884.5 679.5 877.5 687.5 875.5 693.5 876.5 709.5 875.5 710.5 874.5 732.5 866.5 740.5 859.5 744.5 830.5 744.5 824.5 746.5 822.5 745.5 812.5 731.5 812.5 724.5 808.5 724.5 806.5 722.5 801.5 712.5 798.5 709.5 793.5 700.5 790.5 698.5 789.5 690.5;643.5 665.5 640.5 668.5 640.5 671.5 635.5 674.5 626.5 686.5 618.5 705.5 618.5 711.5 616.5 711.5 612.5 715.5 612.5 718.5 610.5 720.5 608.5 720.5 597.5 728.5 562.5 746.5 551.5 750.5 548.5 750.5 545.5 752.5 534.5 751.5 518.5 742.5 509.5 733.5 506.5 728.5 501.5 712.5 500.5 701.5 499.5 700.5 499.5 689.5 498.5 688.5 498.5 658.5 501.5 644.5 506.5 635.5 517.5 624.5 526.5 617.5 537.5 612.5 549.5 612.5 579.5 618.5 593.5 619.5 603.5 622.5 611.5 630.5 613.5 635.5 621.5 644.5 622.5 648.5 625.5 652.5 639.5 667.5 642.5 666.5;682.5 669.5 672.5 679.5 666.5 682.5 656.5 682.5 648.5 678.5 640.5 671.5;957.5 688.5 969.5 688.5 973.5 689.5 974.5 691.5 983.5 693.5 983.5 695.5 990.5 700.5 991.5 702.5 990.5 705.5 940.5 746.5 937.5 750.5 913.5 749.5;946.5 689.5 936.5 690.5 921.5 694.5 917.5 694.5 915.5 696.5 906.5 696.5 905.5 697.5;899.5 698.5 891.5 700.5 882.5 705.5 876.5 706.5;902.5 701.5 902.5 716.5 904.5 723.5 904.5 732.5 908.5 746.5;784.5 704.5 774.5 708.5 758.5 710.5 757.5 711.5 750.5 711.5 749.5 712.5 723.5 711.5 723.5 712.5;1000.5 705.5 1000.5 720.5 1001.5 721.5 1000.5 722.5 1000.5 739.5;949.5 717.5 955.5 718.5 962.5 721.5 964.5 724.5 963.5 726.5 964.5 726.5;937.5 718.5 929.5 718.5 909.5 723.5 904.5 723.5;1021.5 720.5 1027.5 720.5 1031.5 723.5 1033.5 723.5;1416.5 725.5 1416.5 697.5 1417.5 696.5 1418.5 669.5 1416.5 665.5 1415.5 657.5 1413.5 656.5 1410.5 647.5 1399.5 634.5 1399.5 632.5 1390.5 625.5 1378.5 621.5 1377.5 618.5;1143.5 726.5 1136.5 730.5 1133.5 731.5 1131.5 730.5 1128.5 726.5 1127.5 717.5 1116.5 706.5;974.5 732.5 967.5 725.5 968.5 723.5;1039.5 733.5 1041.5 732.5 1045.5 736.5 1054.5 741.5 1069.5 745.5 1070.5 749.5 1070.5 775.5 1078.5 780.5 1083.5 781.5;1037.5 734.5 1035.5 736.5 1035.5 739.5 1030.5 743.5 1024.5 751.5 1018.5 751.5 1007.5 746.5;977.5 735.5 990.5 747.5;731.5 747.5 732.5 757.5 734.5 761.5 734.5 768.5 737.5 768.5;897.5 750.5 891.5 750.5 889.5 755.5 889.5 770.5 891.5 774.5 891.5 777.5 894.5 782.5 894.5 785.5 901.5 803.5 907.5 814.5 911.5 818.5 912.5 822.5 919.5 832.5 926.5 840.5 928.5 847.5 931.5 849.5 935.5 865.5 935.5 870.5 937.5 875.5 937.5 881.5 939.5 883.5 939.5 889.5 943.5 901.5 946.5 917.5 951.5 931.5 951.5 936.5 953.5 939.5 957.5 957.5 960.5 962.5 960.5 968.5 962.5 971.5 962.5 977.5 964.5 981.5 965.5 991.5 967.5 995.5 967.5 1009.5 969.5 1014.5 969.5 1027.5 970.5 1028.5 970.5 1040.5 971.5 1041.5 972.5 1063.5 973.5 1064.5 973.5 1074.5 974.5 1075.5 974.5 1088.5;1324.5 751.5 1323.5 757.5 1316.5 761.5 1311.5 761.5 1310.5 762.5 1305.5 761.5 1279.5 761.5 1259.5 782.5 1248.5 786.5;1020.5 756.5 1016.5 761.5 1015.5 766.5 997.5 766.5;1486.5 762.5 1485.5 711.5 1490.5 705.5 1515.5 700.5 1527.5 686.5 1530.5 680.5 1533.5 669.5 1533.5 657.5 1531.5 647.5 1525.5 630.5 1525.5 622.5 1536.5 614.5 1537.5 605.5 1541.5 601.5 1541.5 599.5 1544.5 595.5 1545.5 587.5 1575.5 564.5 1586.5 553.5 1599.5 536.5 1600.5 530.5 1603.5 525.5 1603.5 489.5 1606.5 482.5 1609.5 467.5;990.5 766.5 957.5 768.5 955.5 769.5 954.5 772.5 940.5 787.5 939.5 791.5 949.5 811.5 950.5 817.5 953.5 818.5 955.5 832.5;661.5 770.5 651.5 761.5 651.5 759.5 648.5 756.5 649.5 754.5;736.5 772.5 736.5 777.5 739.5 790.5 739.5 797.5 740.5 798.5 742.5 825.5 743.5 826.5 742.5 876.5 743.5 877.5 743.5 892.5 744.5 893.5 743.5 950.5 741.5 957.5 741.5 963.5 739.5 968.5 739.5 974.5;1285.5 780.5 1284.5 781.5 1278.5 780.5 1270.5 773.5 1268.5 774.5 1268.5 773.5;672.5 781.5 677.5 788.5 679.5 789.5 692.5 771.5 702.5 762.5 711.5 758.5 732.5 757.5;1199.5 786.5 1187.5 786.5 1180.5 789.5 1162.5 807.5 1151.5 825.5 1148.5 834.5 1146.5 835.5 1146.5 839.5 1142.5 847.5 1137.5 854.5 1129.5 862.5 1130.5 865.5 1133.5 866.5 1144.5 868.5 1150.5 871.5 1178.5 878.5 1188.5 882.5 1192.5 882.5;768.5 829.5 774.5 831.5 784.5 831.5 785.5 830.5 790.5 830.5 796.5 827.5 796.5 814.5 797.5 811.5 820.5 783.5 828.5 771.5 825.5 761.5 824.5 746.5;396.5 844.5 406.5 833.5 412.5 833.5 443.5 859.5 445.5 874.5;656.5 846.5 656.5 841.5 658.5 835.5 660.5 833.5 660.5 831.5 664.5 828.5 664.5 812.5 665.5 809.5 676.5 794.5 677.5 788.5;1229.5 851.5 1227.5 851.5 1224.5 854.5 1224.5 860.5 1233.5 874.5 1235.5 880.5 1234.5 887.5 1229.5 895.5;517.5 871.5 514.5 871.5 504.5 860.5 502.5 853.5 504.5 845.5 510.5 838.5 514.5 836.5 523.5 836.5 528.5 840.5 532.5 850.5 532.5 867.5 530.5 872.5 526.5 877.5 528.5 889.5;648.5 885.5 652.5 886.5 651.5 891.5 641.5 891.5 625.5 897.5 620.5 897.5 619.5 898.5 612.5 897.5 608.5 893.5 601.5 881.5 601.5 879.5 594.5 875.5 593.5 858.5 591.5 853.5 586.5 851.5 579.5 845.5 576.5 845.5 573.5 842.5;462.5 887.5 466.5 885.5 476.5 887.5;525.5 893.5 523.5 910.5;464.5 894.5 471.5 894.5 474.5 892.5 477.5 892.5 481.5 888.5 490.5 886.5 498.5 886.5 510.5 894.5;534.5 914.5 536.5 919.5 539.5 920.5 542.5 928.5 541.5 932.5 543.5 935.5 542.5 955.5 547.5 979.5 546.5 1006.5 545.5 1007.5 545.5 1032.5 534.5 1036.5 516.5 1049.5 511.5 1051.5 494.5 1062.5 485.5 1063.5 467.5 1058.5 458.5 1058.5 457.5 1059.5 452.5 1059.5 443.5 1065.5 439.5 1071.5 438.5 1075.5 433.5 1078.5 432.5 1083.5 426.5 1092.5 426.5 1097.5 430.5 1099.5 433.5 1099.5 433.5 1101.5 436.5 1104.5 435.5 1112.5 431.5 1120.5 428.5 1135.5 428.5 1154.5 433.5 1162.5 433.5 1165.5 435.5 1167.5 435.5 1171.5 433.5 1173.5 421.5 1175.5 418.5 1173.5 415.5 1161.5 415.5 1157.5 417.5 1155.5 421.5 1153.5 428.5 1153.5;577.5 942.5 588.5 932.5 593.5 932.5 596.5 935.5 596.5 944.5 594.5 949.5 585.5 961.5 583.5 965.5 583.5 968.5;554.5 943.5 550.5 939.5 543.5 937.5;1367.5 944.5 1348.5 950.5 1344.5 950.5 1342.5 948.5 1341.5 940.5 1338.5 936.5 1337.5 930.5 1331.5 915.5 1331.5 911.5 1325.5 896.5 1325.5 885.5 1326.5 883.5 1333.5 877.5 1339.5 876.5 1342.5 874.5 1344.5 864.5 1348.5 855.5 1348.5 851.5 1352.5 844.5 1352.5 833.5 1350.5 831.5 1349.5 826.5 1345.5 820.5 1338.5 813.5 1332.5 810.5 1312.5 809.5 1294.5 816.5 1287.5 817.5 1281.5 820.5 1268.5 823.5 1263.5 827.5 1253.5 824.5;1126.5 951.5 1103.5 957.5;601.5 952.5 612.5 942.5 623.5 941.5 632.5 949.5 634.5 953.5 634.5 956.5;1287.5 953.5 1269.5 974.5 1269.5 976.5 1265.5 982.5 1264.5 991.5 1257.5 991.5;598.5 954.5 598.5 956.5 589.5 968.5 583.5 983.5 583.5 1017.5 582.5 1018.5 582.5 1028.5 580.5 1028.5;1020.5 959.5 1024.5 957.5 1026.5 960.5 1027.5 959.5 1038.5 960.5 1043.5 959.5 1051.5 955.5 1096.5 956.5 1100.5 954.5 1119.5 951.5 1121.5 949.5 1128.5 947.5 1130.5 945.5 1143.5 939.5 1159.5 934.5 1162.5 931.5 1165.5 931.5 1171.5 926.5 1172.5 922.5 1180.5 911.5 1195.5 901.5 1196.5 893.5 1194.5 884.5;1027.5 962.5 1023.5 963.5 1015.5 961.5 1008.5 961.5 1007.5 962.5 999.5 962.5 996.5 964.5 974.5 964.5 965.5 968.5 961.5 968.5 961.5 969.5;1096.5 966.5 1083.5 967.5;406.5 972.5 407.5 978.5 410.5 981.5 413.5 981.5;785.5 974.5 794.5 974.5 795.5 973.5 808.5 973.5 809.5 974.5 846.5 973.5 847.5 971.5 852.5 971.5 856.5 969.5 863.5 969.5 864.5 968.5 897.5 967.5 908.5 963.5 916.5 962.5 917.5 960.5 928.5 960.5 931.5 963.5 936.5 965.5 942.5 965.5 951.5 962.5 959.5 961.5;738.5 977.5 738.5 992.5 739.5 993.5;783.5 977.5 777.5 977.5 759.5 983.5 756.5 985.5 750.5 986.5 742.5 990.5 738.5 990.5;1118.5 977.5 1109.5 977.5 1103.5 979.5 1088.5 979.5 1079.5 977.5 1057.5 977.5 1051.5 979.5 1049.5 978.5 1045.5 958.5;1264.5 980.5 1262.5 991.5;429.5 982.5 437.5 985.5 440.5 988.5 441.5 998.5;615.5 985.5 614.5 990.5 612.5 992.5 613.5 1002.5 622.5 1012.5 627.5 1014.5 633.5 1014.5 632.5 1039.5 634.5 1039.5 641.5 1043.5 645.5 1043.5 652.5 1036.5 654.5 1036.5 662.5 1031.5 665.5 1031.5 668.5 1028.5 677.5 1025.5 723.5 998.5 729.5 996.5 735.5 992.5 738.5 992.5;849.5 988.5 849.5 985.5 846.5 978.5 846.5 973.5;852.5 989.5 852.5 993.5 863.5 1004.5 873.5 1005.5 874.5 1006.5 897.5 1004.5 900.5 1002.5 910.5 1000.5 918.5 992.5 918.5 990.5 920.5 988.5 923.5 988.5 929.5 985.5 935.5 985.5 937.5 991.5 939.5 993.5 950.5 990.5 952.5 986.5 950.5 978.5 950.5 972.5 961.5 970.5;740.5 997.5 743.5 1012.5 744.5 1027.5 746.5 1032.5 746.5 1036.5 748.5 1037.5 749.5 1043.5 766.5 1060.5 767.5 1063.5 773.5 1069.5 773.5 1071.5 778.5 1075.5 779.5 1078.5 785.5 1084.5 785.5 1086.5;441.5 1005.5 447.5 1023.5 449.5 1026.5 452.5 1040.5 454.5 1042.5 461.5 1058.5;1040.5 1015.5 1040.5 1036.5 1041.5 1037.5 1040.5 1038.5;1121.5 1028.5 1170.5 1028.5 1171.5 1029.5 1176.5 1029.5 1179.5 1038.5 1186.5 1044.5 1194.5 1048.5 1204.5 1051.5 1214.5 1051.5 1215.5 1052.5 1255.5 1051.5;1114.5 1029.5 1107.5 1032.5 1103.5 1032.5 1101.5 1034.5 1080.5 1035.5 1079.5 1036.5 1075.5 1035.5 1057.5 1036.5 1056.5 1037.5 1056.5 1052.5 1057.5 1054.5;1118.5 1037.5 1118.5 1050.5 1119.5 1051.5 1118.5 1052.5 1118.5 1058.5;1041.5 1045.5 1042.5 1046.5 1042.5 1063.5 1040.5 1070.5 1038.5 1070.5 1035.5 1073.5 1032.5 1073.5 1025.5 1077.5 1015.5 1080.5;1102.5 1046.5 1102.5 1034.5 1103.5 1032.5;1099.5 1048.5 1099.5 1050.5 1094.5 1057.5 1083.5 1068.5 1075.5 1075.5 1066.5 1077.5 1065.5 1080.5;582.5 1050.5 584.5 1077.5;1058.5 1061.5 1059.5 1067.5 1066.5 1077.5;1108.5 1063.5 1110.5 1065.5 1110.5 1069.5 1102.5 1081.5 1102.5 1085.5;1123.5 1072.5 1129.5 1075.5 1135.5 1075.5 1139.5 1071.5 1150.5 1066.5 1172.5 1066.5 1173.5 1067.5 1196.5 1070.5 1216.5 1076.5 1235.5 1079.5 1242.5 1082.5 1243.5 1087.5 1238.5 1094.5 1234.5 1098.5 1232.5 1098.5 1229.5 1102.5 1224.5 1104.5 1221.5 1104.5 1217.5 1106.5 1212.5 1106.5 1210.5 1109.5 1194.5 1109.5 1193.5 1108.5 1173.5 1109.5 1168.5 1111.5 1165.5 1114.5 1158.5 1115.5;1133.5 1081.5 1132.5 1091.5;586.5 1085.5 588.5 1091.5 594.5 1096.5;1037.5 1088.5 1036.5 1072.5;790.5 1091.5 797.5 1097.5 799.5 1097.5 800.5 1098.5 799.5 1099.5;602.5 1098.5 615.5 1099.5 615.5 1102.5 617.5 1104.5 617.5 1106.5 614.5 1109.5 616.5 1108.5;1166.5 1098.5 1192.5 1099.5 1193.5 1098.5 1205.5 1098.5 1221.5 1095.5 1231.5 1091.5 1234.5 1088.5 1237.5 1080.5;822.5 1122.5 822.5 1124.5 826.5 1128.5 826.5 1130.5 844.5 1148.5 848.5 1148.5 848.5 1151.5 852.5 1154.5 855.5 1159.5 860.5 1163.5 872.5 1178.5 883.5 1188.5 885.5 1193.5 888.5 1195.5 890.5 1201.5 894.5 1204.5 899.5 1211.5 900.5 1216.5 904.5 1219.5 908.5 1225.5 911.5 1232.5 910.5 1236.5 903.5 1242.5 900.5 1253.5 894.5 1263.5 892.5 1286.5 876.5 1285.5 866.5 1287.5;978.5 1125.5 969.5 1125.5 961.5 1123.5 957.5 1120.5 952.5 1120.5 949.5 1125.5 938.5 1136.5 933.5 1138.5 924.5 1147.5 922.5 1160.5 923.5 1161.5 923.5 1168.5 926.5 1182.5 926.5 1192.5 927.5 1193.5 927.5 1202.5 928.5 1203.5 929.5 1215.5 927.5 1223.5 924.5 1227.5 911.5 1232.5;592.5 1129.5 599.5 1120.5 601.5 1120.5 606.5 1116.5 606.5 1114.5;1037.5 1132.5 1036.5 1137.5 1031.5 1146.5 1029.5 1148.5 1024.5 1149.5 1024.5 1160.5 1023.5 1161.5 1024.5 1173.5 1026.5 1175.5 1026.5 1180.5 1032.5 1194.5 1036.5 1208.5 1036.5 1252.5 1028.5 1283.5 1028.5 1294.5 1026.5 1304.5 1027.5 1360.5 1018.5 1400.5 1019.5 1421.5 1020.5 1422.5 1020.5 1460.5 1018.5 1470.5 1018.5 1481.5 1019.5 1483.5 1031.5 1496.5 1037.5 1500.5 1042.5 1501.5 1055.5 1501.5 1068.5 1496.5 1089.5 1495.5 1096.5 1502.5 1099.5 1509.5 1108.5 1521.5 1120.5 1533.5 1128.5 1537.5 1136.5 1538.5 1137.5 1540.5 1148.5 1541.5 1152.5 1540.5 1160.5 1533.5 1168.5 1529.5 1174.5 1529.5 1175.5 1528.5 1207.5 1529.5 1217.5 1527.5 1221.5 1525.5 1249.5 1502.5 1251.5 1498.5 1258.5 1491.5 1259.5 1488.5 1258.5 1484.5 1249.5 1475.5 1241.5 1470.5;993.5 1138.5 978.5 1139.5 970.5 1141.5 961.5 1141.5 952.5 1138.5 943.5 1131.5;1083.5 1138.5 1102.5 1138.5;866.5 1153.5 865.5 1155.5 867.5 1156.5 895.5 1158.5 896.5 1159.5 922.5 1160.5;929.5 1158.5 929.5 1161.5 962.5 1161.5 963.5 1160.5 969.5 1160.5;785.5 1161.5 779.5 1156.5 780.5 1144.5 783.5 1143.5 783.5 1147.5 781.5 1148.5 782.5 1147.5 781.5 1143.5;1209.5 1162.5 1194.5 1147.5 1188.5 1145.5 1176.5 1145.5 1172.5 1150.5 1172.5 1157.5 1170.5 1161.5 1169.5 1170.5 1165.5 1180.5 1165.5 1189.5;760.5 1164.5 760.5 1162.5 778.5 1145.5 779.5 1145.5 778.5 1148.5 780.5 1149.5;790.5 1165.5 794.5 1167.5 799.5 1167.5 808.5 1170.5 823.5 1185.5 831.5 1200.5 848.5 1216.5 849.5 1220.5;1036.5 1169.5 1031.5 1173.5 1026.5 1175.5;348.5 1172.5 346.5 1174.5 337.5 1194.5 332.5 1200.5 332.5 1204.5 341.5 1214.5 343.5 1218.5 353.5 1225.5 357.5 1236.5 357.5 1240.5 366.5 1252.5 377.5 1252.5 378.5 1253.5 386.5 1252.5 392.5 1249.5 409.5 1231.5 413.5 1229.5 427.5 1228.5 428.5 1229.5 446.5 1230.5 443.5 1254.5 442.5 1255.5 442.5 1273.5 449.5 1285.5 448.5 1307.5 450.5 1313.5 453.5 1314.5;1250.5 1173.5 1241.5 1169.5 1240.5 1167.5;1285.5 1177.5 1285.5 1180.5 1283.5 1181.5 1282.5 1186.5 1276.5 1195.5 1276.5 1198.5 1265.5 1198.5;1395.5 1183.5 1396.5 1202.5 1394.5 1210.5 1394.5 1228.5 1392.5 1231.5 1393.5 1234.5 1389.5 1236.5 1381.5 1237.5 1374.5 1246.5 1369.5 1249.5 1355.5 1249.5 1354.5 1248.5 1352.5 1249.5 1340.5 1249.5 1334.5 1247.5 1329.5 1243.5 1327.5 1239.5 1327.5 1235.5 1325.5 1233.5 1314.5 1230.5 1303.5 1219.5 1286.5 1219.5 1286.5 1212.5 1287.5 1211.5 1295.5 1211.5 1298.5 1207.5 1300.5 1184.5 1290.5 1178.5 1285.5 1179.5;1359.5 1192.5 1358.5 1191.5 1343.5 1191.5 1340.5 1190.5 1328.5 1180.5 1320.5 1178.5 1314.5 1178.5 1300.5 1184.5;1162.5 1195.5 1162.5 1205.5 1159.5 1216.5 1159.5 1223.5 1157.5 1223.5 1155.5 1225.5 1145.5 1249.5 1133.5 1266.5 1111.5 1287.5;1220.5 1212.5 1216.5 1241.5 1210.5 1265.5 1210.5 1277.5 1211.5 1278.5 1211.5 1290.5 1212.5 1291.5 1212.5 1313.5 1213.5 1314.5 1213.5 1364.5 1211.5 1370.5 1209.5 1372.5 1197.5 1379.5 1192.5 1379.5 1191.5 1380.5 1181.5 1379.5 1167.5 1375.5 1165.5 1373.5 1162.5 1373.5 1160.5 1371.5 1148.5 1366.5 1145.5 1363.5 1141.5 1363.5 1116.5 1354.5 1114.5 1352.5 1111.5 1352.5 1109.5 1350.5 1107.5 1344.5 1105.5 1334.5 1105.5 1325.5 1104.5 1324.5 1104.5 1296.5 1108.5 1290.5;1264.5 1212.5 1286.5 1212.5;317.5 1213.5 319.5 1226.5;852.5 1221.5 853.5 1227.5 860.5 1235.5 866.5 1246.5 867.5 1250.5 867.5 1280.5 869.5 1286.5;1466.5 1222.5 1471.5 1222.5 1474.5 1221.5 1475.5 1219.5 1478.5 1219.5 1483.5 1209.5 1481.5 1201.5 1469.5 1191.5 1463.5 1191.5 1458.5 1196.5 1454.5 1195.5 1450.5 1192.5 1396.5 1193.5;1166.5 1227.5 1195.5 1227.5 1202.5 1229.5 1218.5 1230.5;1249.5 1230.5 1259.5 1231.5 1265.5 1236.5 1273.5 1236.5 1278.5 1230.5;655.5 1251.5 656.5 1252.5 678.5 1252.5 679.5 1255.5 678.5 1276.5 676.5 1284.5 673.5 1288.5 671.5 1295.5 671.5 1307.5 679.5 1321.5 689.5 1331.5 695.5 1334.5 710.5 1338.5 731.5 1339.5 740.5 1337.5 755.5 1331.5 761.5 1330.5 769.5 1324.5 782.5 1322.5 786.5 1319.5 789.5 1319.5 791.5 1316.5 794.5 1316.5 797.5 1314.5 800.5 1314.5 826.5 1305.5 828.5 1303.5 837.5 1301.5 847.5 1297.5 849.5 1295.5 853.5 1295.5 861.5 1290.5 865.5 1290.5;929.5 1264.5 925.5 1264.5 924.5 1256.5 922.5 1255.5 922.5 1252.5 917.5 1243.5 917.5 1241.5 913.5 1236.5 910.5 1236.5;563.5 1265.5 566.5 1258.5 571.5 1254.5 585.5 1254.5 587.5 1255.5 598.5 1263.5 600.5 1263.5 615.5 1280.5 624.5 1293.5 626.5 1298.5 626.5 1303.5 614.5 1314.5 601.5 1332.5 600.5 1335.5 594.5 1335.5 587.5 1339.5 560.5 1366.5;925.5 1287.5 916.5 1285.5 892.5 1286.5;1196.5 1301.5 1169.5 1307.5 1159.5 1307.5 1154.5 1305.5 1138.5 1305.5 1137.5 1306.5 1118.5 1307.5 1110.5 1310.5 1104.5 1310.5;872.5 1334.5 872.5 1340.5 882.5 1341.5 884.5 1333.5 886.5 1330.5 886.5 1325.5 883.5 1318.5 883.5 1296.5 884.5 1292.5 886.5 1290.5 886.5 1286.5;937.5 1351.5 939.5 1353.5 939.5 1361.5 941.5 1363.5 941.5 1370.5 943.5 1372.5 943.5 1379.5 945.5 1382.5 945.5 1388.5 947.5 1393.5 947.5 1397.5 952.5 1416.5 952.5 1422.5 954.5 1425.5 954.5 1432.5 956.5 1437.5 957.5 1477.5 958.5 1478.5 958.5 1512.5 959.5 1513.5 959.5 1548.5 960.5 1549.5 962.5 1574.5 964.5 1577.5 964.5 1582.5 966.5 1584.5 966.5 1591.5 969.5 1596.5 969.5 1599.5 971.5 1603.5 971.5 1609.5 974.5 1619.5;642.5 1363.5 638.5 1361.5 634.5 1361.5 614.5 1352.5 611.5 1352.5 611.5 1350.5 606.5 1344.5 601.5 1334.5;1187.5 1363.5 1187.5 1341.5 1188.5 1340.5 1188.5 1334.5 1187.5 1333.5 1187.5 1303.5;1537.5 1424.5 1534.5 1421.5 1534.5 1417.5 1536.5 1415.5 1544.5 1415.5 1547.5 1419.5 1547.5 1425.5 1542.5 1434.5 1542.5 1447.5 1540.5 1454.5 1537.5 1457.5 1537.5 1460.5 1530.5 1468.5 1524.5 1471.5 1521.5 1474.5 1519.5 1474.5 1508.5 1483.5 1489.5 1503.5 1470.5 1507.5 1426.5 1506.5 1413.5 1512.5 1401.5 1522.5 1393.5 1526.5 1390.5 1529.5 1383.5 1529.5 1382.5 1528.5 1374.5 1528.5 1373.5 1529.5;786.5 1449.5 786.5 1452.5 783.5 1455.5 775.5 1458.5 771.5 1461.5 766.5 1462.5 763.5 1461.5 751.5 1449.5 742.5 1444.5 733.5 1444.5 728.5 1446.5 710.5 1447.5 709.5 1448.5 682.5 1448.5 679.5 1450.5 677.5 1450.5 676.5 1447.5 677.5 1447.5;726.5 1465.5 731.5 1470.5 733.5 1474.5 733.5 1483.5 730.5 1490.5 722.5 1498.5 718.5 1500.5 707.5 1501.5;849.5 1482.5 845.5 1470.5 833.5 1454.5 813.5 1453.5 796.5 1448.5 794.5 1446.5 790.5 1446.5 789.5 1443.5 783.5 1438.5 779.5 1431.5 776.5 1415.5 776.5 1402.5 774.5 1397.5 770.5 1392.5 768.5 1386.5 768.5 1369.5 769.5 1368.5 770.5 1350.5 771.5 1349.5 772.5 1324.5;879.5 1483.5 880.5 1496.5 878.5 1498.5 870.5 1497.5 865.5 1489.5 853.5 1486.5;1350.5 1512.5 1350.5 1514.5 1348.5 1516.5 1348.5 1523.5 1350.5 1526.5;1353.5 1529.5 1354.5 1536.5 1352.5 1538.5 1352.5 1540.5 1350.5 1540.5 1346.5 1546.5 1341.5 1551.5 1337.5 1552.5 1337.5 1553.5;1411.5 1546.5 1408.5 1549.5 1402.5 1551.5 1394.5 1549.5 1390.5 1544.5 1390.5 1529.5;1247.5 1558.5 1249.5 1559.5 1260.5 1559.5 1265.5 1557.5 1269.5 1552.5 1270.5 1549.5 1269.5 1542.5 1267.5 1537.5 1261.5 1530.5 1261.5 1522.5 1267.5 1514.5 1267.5 1502.5 1277.5 1502.5 1278.5 1501.5 1296.5 1502.5 1299.5 1500.5 1300.5 1496.5 1302.5 1494.5 1319.5 1494.5 1320.5 1495.5 1336.5 1496.5 1347.5 1501.5 1349.5 1504.5 1355.5 1503.5;978.5 1626.5 977.5 1627.5 978.5 1634.5 981.5 1636.5 983.5 1640.5 983.5 1643.5 986.5 1646.5 986.5 1650.5 991.5 1655.5 991.5 1657.5 996.5 1663.5 996.5 1666.5 1000.5 1669.5 1000.5 1672.5 1003.5 1674.5 1005.5 1679.5 1008.5 1681.5 1010.5 1687.5 1013.5 1689.5 1026.5 1707.5 1026.5 1709.5 1030.5 1713.5;1048.5 1737.5 1051.5 1739.5 1053.5 1743.5 1058.5 1748.5 1079.5 1765.5 1095.5 1781.5 1098.5 1782.5 1103.5 1787.5 1105.5 1787.5 1110.5 1792.5 1113.5 1792.5 1115.5 1795.5 1127.5 1798.5 1159.5 1800.5;1172.5 1804.5 1172.5 1801.5 1164.5 1801.5;1185.5 1804.5 1189.5 1804.5 1192.5 1806.5 1197.5 1806.5 1198.5 1808.5 1203.5 1810.5 1204.5 1809.5;1204.5 143.5 1213.5 151.5;1252.5 167.5 1258.5 168.5 1263.5 171.5 1287.5 199.5 1309.5 221.5 1309.5 223.5 1311.5 225.5 1312.5 224.5;1824.5 200.5 1835.5 200.5 1846.5 206.5 1849.5 209.5 1849.5 219.5 1847.5 225.5 1844.5 228.5 1842.5 228.5 1828.5 243.5 1826.5 243.5;1814.5 201.5 1823.5 201.5 1822.5 202.5 1822.5 207.5 1823.5 208.5 1822.5 217.5 1814.5 224.5 1810.5 229.5 1809.5 233.5;1811.5 203.5 1792.5 223.5 1791.5 231.5 1792.5 230.5 1793.5 232.5;507.5 206.5 523.5 221.5;1808.5 207.5 1801.5 213.5;1295.5 208.5 1302.5 214.5;1823.5 217.5 1827.5 218.5 1832.5 222.5 1834.5 222.5 1841.5 229.5;1320.5 230.5 1333.5 244.5;1840.5 232.5 1830.5 241.5;1686.5 237.5 1694.5 244.5;598.5 245.5 619.5 246.5 645.5 253.5;1742.5 281.5 1739.5 289.5 1739.5 297.5 1735.5 308.5 1728.5 319.5 1728.5 322.5 1726.5 323.5 1720.5 333.5 1712.5 348.5 1712.5 351.5 1709.5 354.5 1706.5 360.5 1706.5 363.5 1703.5 370.5 1703.5 379.5 1706.5 383.5;1046.5 293.5 1051.5 324.5 1055.5 336.5 1055.5 358.5 1056.5 359.5 1056.5 369.5 1057.5 370.5 1057.5 387.5 1052.5 407.5 1052.5 419.5 1053.5 420.5 1052.5 450.5 1037.5 447.5 1029.5 438.5 1024.5 430.5 1011.5 417.5 1007.5 411.5 993.5 398.5 990.5 396.5 990.5 397.5;1474.5 346.5 1473.5 352.5 1471.5 354.5 1468.5 365.5 1468.5 390.5 1469.5 391.5 1470.5 402.5;1510.5 353.5 1510.5 354.5 1516.5 354.5 1522.5 356.5 1541.5 358.5 1551.5 361.5 1556.5 364.5 1562.5 364.5;1235.5 354.5 1232.5 361.5 1232.5 366.5 1230.5 370.5 1228.5 384.5 1225.5 383.5 1217.5 384.5 1209.5 392.5 1208.5 396.5 1209.5 416.5;1510.5 363.5 1513.5 364.5 1517.5 368.5 1518.5 374.5 1516.5 379.5 1513.5 382.5 1507.5 383.5;954.5 370.5 951.5 372.5 948.5 378.5 948.5 383.5 950.5 386.5 951.5 391.5;1229.5 384.5 1235.5 387.5 1241.5 395.5 1242.5 400.5 1241.5 418.5;1589.5 392.5 1596.5 400.5;445.5 393.5 432.5 407.5;1690.5 408.5 1701.5 408.5 1702.5 420.5 1703.5 421.5 1703.5 432.5 1701.5 434.5 1697.5 435.5 1689.5 443.5 1671.5 442.5;1211.5 418.5 1212.5 439.5 1217.5 448.5 1219.5 455.5 1218.5 475.5 1220.5 479.5 1220.5 487.5 1218.5 492.5 1213.5 497.5 1207.5 507.5 1205.5 517.5 1205.5 526.5 1206.5 527.5 1206.5 532.5 1212.5 546.5 1213.5 555.5 1219.5 562.5 1221.5 568.5 1228.5 575.5 1231.5 581.5 1232.5 591.5 1233.5 592.5 1232.5 622.5 1237.5 623.5 1257.5 619.5 1268.5 609.5 1285.5 603.5 1308.5 604.5 1312.5 607.5 1314.5 612.5 1318.5 613.5 1321.5 616.5 1327.5 628.5 1338.5 640.5 1347.5 647.5 1353.5 648.5 1354.5 643.5 1364.5 629.5 1371.5 622.5 1372.5 619.5;794.5 458.5 795.5 467.5 796.5 467.5;658.5 462.5 648.5 471.5;771.5 480.5 765.5 487.5;1137.5 488.5 1136.5 514.5 1133.5 522.5 1132.5 529.5 1119.5 542.5 1117.5 548.5 1109.5 554.5;639.5 489.5 646.5 497.5 653.5 512.5 656.5 523.5 656.5 538.5 653.5 547.5 651.5 549.5 651.5 553.5 645.5 559.5 639.5 561.5 635.5 566.5 635.5 569.5;635.5 490.5 633.5 500.5 634.5 525.5 639.5 534.5 648.5 546.5 651.5 548.5 653.5 547.5;787.5 506.5 779.5 515.5;735.5 516.5 734.5 519.5 728.5 525.5 726.5 532.5 722.5 538.5 722.5 541.5 720.5 542.5 718.5 550.5;777.5 519.5 787.5 528.5 791.5 528.5 794.5 530.5 800.5 531.5 806.5 537.5 812.5 546.5 813.5 550.5;820.5 520.5 826.5 520.5 835.5 534.5 839.5 536.5 839.5 538.5;811.5 524.5 799.5 535.5 796.5 543.5 797.5 562.5 798.5 566.5 803.5 573.5;849.5 528.5 838.5 535.5;819.5 550.5 824.5 552.5 848.5 556.5 855.5 559.5 859.5 559.5 859.5 557.5;652.5 553.5 655.5 555.5 660.5 564.5 660.5 572.5;1438.5 565.5 1462.5 573.5 1465.5 576.5 1484.5 584.5 1502.5 584.5 1503.5 585.5 1524.5 586.5;1796.5 568.5 1802.5 568.5 1805.5 571.5 1804.5 578.5 1800.5 580.5 1793.5 578.5 1783.5 583.5 1775.5 591.5 1773.5 596.5 1773.5 603.5;1795.5 569.5 1796.5 569.5 1794.5 571.5 1793.5 578.5;631.5 576.5 631.5 577.5 639.5 581.5 648.5 590.5 652.5 598.5 652.5 602.5 655.5 611.5 655.5 620.5 656.5 621.5 655.5 630.5 652.5 637.5 647.5 642.5 643.5 644.5 640.5 645.5 621.5 644.5;1695.5 577.5 1707.5 589.5 1722.5 597.5 1728.5 598.5 1730.5 601.5 1735.5 602.5 1733.5 601.5;979.5 583.5 979.5 585.5 976.5 587.5 974.5 587.5 961.5 595.5 953.5 598.5 942.5 609.5 942.5 612.5;1525.5 587.5 1545.5 587.5;907.5 610.5 909.5 611.5 910.5 610.5 921.5 610.5 924.5 613.5;1313.5 612.5 1311.5 625.5 1307.5 630.5 1302.5 641.5 1294.5 651.5 1290.5 658.5 1290.5 661.5 1287.5 662.5 1286.5 666.5 1287.5 669.5 1289.5 669.5 1291.5 672.5 1294.5 672.5 1306.5 665.5 1313.5 663.5 1318.5 662.5 1335.5 663.5 1336.5 661.5 1340.5 660.5 1343.5 661.5 1347.5 658.5 1349.5 654.5 1349.5 648.5;1202.5 622.5 1232.5 622.5;1197.5 624.5 1174.5 650.5 1151.5 671.5 1140.5 684.5 1137.5 690.5 1132.5 692.5 1128.5 697.5 1130.5 694.5;1019.5 633.5 1018.5 638.5 1015.5 641.5 1004.5 660.5 1004.5 664.5 983.5 693.5;1183.5 641.5 1175.5 648.5;1342.5 662.5 1341.5 666.5 1334.5 677.5 1334.5 680.5 1332.5 682.5 1331.5 687.5 1329.5 689.5 1329.5 692.5 1327.5 694.5 1325.5 702.5 1322.5 706.5 1320.5 714.5 1317.5 718.5 1317.5 721.5 1310.5 739.5 1306.5 744.5 1300.5 747.5 1292.5 749.5 1287.5 749.5 1286.5 750.5 1284.5 749.5 1266.5 749.5 1263.5 753.5 1263.5 761.5 1267.5 768.5 1269.5 770.5 1271.5 769.5;1137.5 691.5 1145.5 699.5 1161.5 711.5 1163.5 714.5 1170.5 713.5 1201.5 722.5 1211.5 723.5 1215.5 726.5 1219.5 726.5 1219.5 760.5 1231.5 761.5 1232.5 762.5 1245.5 762.5 1249.5 760.5 1263.5 758.5;695.5 710.5 721.5 710.5;1158.5 710.5 1157.5 713.5 1149.5 721.5;619.5 711.5 629.5 717.5 632.5 717.5 636.5 719.5 645.5 719.5 646.5 720.5 658.5 721.5 659.5 720.5 667.5 720.5 676.5 715.5 695.5 710.5;1162.5 714.5 1162.5 716.5 1157.5 722.5 1157.5 728.5;1224.5 717.5 1318.5 717.5;1260.5 718.5 1259.5 742.5 1258.5 743.5 1253.5 743.5 1252.5 742.5 1241.5 742.5 1240.5 743.5 1240.5 762.5;1271.5 718.5 1271.5 749.5;1096.5 723.5 1096.5 726.5 1101.5 728.5 1109.5 736.5 1120.5 743.5 1128.5 750.5 1130.5 750.5 1139.5 760.5 1141.5 765.5 1141.5 768.5 1121.5 783.5 1116.5 789.5 1108.5 791.5 1100.5 780.5 1114.5 766.5 1115.5 762.5 1119.5 760.5 1126.5 752.5;1207.5 723.5 1207.5 769.5 1205.5 771.5 1207.5 769.5;1487.5 725.5 1495.5 725.5 1503.5 727.5 1522.5 727.5 1525.5 725.5 1530.5 724.5;1151.5 728.5 1130.5 750.5;875.5 732.5 877.5 733.5 883.5 743.5 891.5 750.5;1034.5 741.5 1040.5 743.5 1046.5 748.5 1046.5 752.5 1041.5 764.5 1041.5 769.5 1042.5 770.5 1047.5 770.5 1050.5 772.5 1057.5 772.5 1070.5 775.5;859.5 745.5 861.5 785.5 866.5 793.5 871.5 798.5 874.5 798.5 877.5 801.5 878.5 806.5 873.5 819.5 864.5 831.5 864.5 833.5 861.5 836.5 859.5 836.5 852.5 843.5 851.5 845.5 851.5 855.5 852.5 857.5 867.5 875.5 869.5 875.5 873.5 880.5 883.5 884.5 891.5 886.5 909.5 886.5 911.5 884.5 923.5 884.5 937.5 881.5;938.5 750.5 938.5 752.5 942.5 756.5 943.5 763.5 952.5 766.5 955.5 769.5;546.5 752.5 546.5 800.5 545.5 801.5 545.5 809.5 554.5 818.5 555.5 821.5 567.5 835.5 569.5 835.5 572.5 838.5 574.5 830.5 577.5 830.5;1095.5 754.5 1103.5 754.5 1116.5 761.5;753.5 755.5 767.5 755.5 779.5 759.5 791.5 759.5 799.5 761.5 801.5 763.5 812.5 768.5 818.5 768.5 819.5 769.5 820.5 768.5 827.5 768.5;733.5 756.5 752.5 756.5 753.5 755.5;1071.5 759.5 1080.5 759.5 1081.5 758.5;1240.5 763.5 1240.5 782.5 1242.5 790.5;1016.5 766.5 1041.5 769.5;1003.5 767.5 1003.5 770.5 1007.5 781.5 1007.5 785.5 1009.5 786.5 1011.5 827.5 1014.5 835.5 1018.5 855.5 1022.5 864.5 1022.5 871.5 1024.5 875.5 1026.5 886.5 1029.5 891.5 1029.5 898.5 1035.5 919.5 1036.5 928.5 1037.5 931.5 1039.5 932.5 1039.5 939.5 1043.5 950.5 1044.5 957.5 1046.5 957.5;1142.5 767.5 1146.5 770.5 1161.5 792.5 1169.5 799.5 1178.5 791.5;1028.5 769.5 1028.5 789.5 1042.5 789.5 1043.5 790.5 1047.5 789.5 1047.5 784.5 1050.5 772.5;829.5 771.5 846.5 782.5 861.5 785.5;1067.5 776.5 1064.5 792.5 1064.5 798.5 1063.5 799.5 1063.5 811.5 1060.5 819.5 1060.5 829.5 1059.5 830.5 1059.5 837.5 1063.5 847.5 1063.5 853.5 1065.5 854.5 1066.5 859.5 1067.5 874.5 1046.5 883.5 1038.5 885.5 1033.5 888.5 1028.5 888.5 1028.5 889.5;1546.5 777.5 1551.5 778.5 1578.5 798.5 1596.5 809.5 1600.5 813.5 1602.5 813.5 1612.5 823.5 1613.5 833.5 1615.5 837.5 1651.5 870.5 1655.5 878.5 1655.5 884.5 1644.5 930.5 1657.5 944.5 1659.5 944.5 1662.5 947.5 1662.5 949.5 1670.5 958.5 1685.5 958.5 1686.5 957.5 1686.5 947.5 1685.5 943.5 1666.5 943.5 1661.5 944.5 1661.5 946.5;1002.5 786.5 1003.5 786.5 1002.5 789.5 998.5 792.5 984.5 811.5 974.5 811.5 968.5 814.5 953.5 816.5 953.5 818.5;1118.5 788.5 1121.5 791.5 1123.5 799.5 1123.5 826.5 1122.5 829.5 1123.5 830.5 1123.5 843.5 1124.5 844.5 1125.5 862.5 1128.5 862.5 1132.5 859.5;1108.5 792.5 1107.5 797.5 1088.5 820.5 1084.5 819.5 1079.5 814.5 1071.5 809.5 1063.5 810.5;1169.5 801.5 1207.5 838.5 1213.5 834.5;985.5 811.5 1003.5 815.5 1010.5 815.5;1011.5 815.5 1026.5 816.5 1039.5 821.5 1045.5 825.5 1060.5 828.5;1603.5 815.5 1611.5 822.5;1185.5 817.5 1192.5 823.5;912.5 818.5 930.5 819.5 931.5 818.5 943.5 818.5 944.5 817.5;1266.5 825.5 1263.5 828.5 1266.5 834.5 1266.5 836.5 1264.5 838.5 1246.5 838.5 1237.5 841.5 1227.5 850.5 1233.5 844.5;1124.5 826.5 1130.5 827.5 1143.5 834.5 1147.5 834.5;1061.5 829.5 1076.5 832.5 1089.5 837.5 1099.5 843.5 1106.5 844.5 1109.5 850.5 1119.5 860.5 1122.5 862.5 1125.5 862.5;1116.5 831.5 1106.5 842.5 1106.5 844.5;863.5 835.5 869.5 843.5 877.5 851.5 880.5 852.5 882.5 855.5 889.5 855.5 892.5 857.5 908.5 857.5 912.5 854.5 917.5 853.5 919.5 851.5 922.5 851.5 923.5 849.5 928.5 847.5;1209.5 840.5 1220.5 851.5 1226.5 852.5;1227.5 852.5 1227.5 853.5 1231.5 854.5 1234.5 853.5 1251.5 853.5 1259.5 856.5 1267.5 862.5 1268.5 870.5 1260.5 887.5 1260.5 892.5 1262.5 893.5 1275.5 893.5 1276.5 894.5 1290.5 894.5;881.5 855.5 880.5 858.5 872.5 867.5 870.5 876.5;910.5 857.5 912.5 866.5 911.5 883.5 910.5 884.5 911.5 884.5;1121.5 863.5 1122.5 863.5 1120.5 866.5 1113.5 870.5 1089.5 869.5 1078.5 872.5 1067.5 873.5;593.5 876.5 594.5 876.5 592.5 879.5 592.5 893.5 588.5 908.5 586.5 910.5 585.5 914.5 579.5 920.5 571.5 924.5 568.5 927.5 571.5 924.5;956.5 876.5 974.5 876.5 977.5 877.5 994.5 889.5 1002.5 892.5 1015.5 892.5 1016.5 891.5 1028.5 890.5;1342.5 876.5 1349.5 909.5 1354.5 911.5 1368.5 910.5 1371.5 915.5 1373.5 927.5 1368.5 931.5 1356.5 933.5 1340.5 938.5;1228.5 896.5 1227.5 900.5 1225.5 901.5 1211.5 924.5 1211.5 933.5 1210.5 934.5 1199.5 936.5 1195.5 938.5 1188.5 938.5 1179.5 933.5 1175.5 934.5 1176.5 1029.5;1182.5 911.5 1182.5 914.5 1188.5 915.5 1191.5 918.5 1198.5 921.5 1203.5 925.5 1211.5 927.5;1313.5 922.5 1313.5 927.5 1317.5 939.5 1320.5 954.5 1322.5 958.5 1329.5 988.5 1327.5 990.5 1325.5 990.5 1313.5 1005.5 1303.5 1014.5 1303.5 1016.5 1291.5 1032.5 1290.5 1037.5 1286.5 1040.5 1279.5 1053.5 1272.5 1076.5 1270.5 1098.5 1269.5 1099.5 1269.5 1111.5 1267.5 1118.5 1268.5 1121.5 1266.5 1127.5 1265.5 1146.5 1264.5 1151.5 1262.5 1151.5;1212.5 932.5 1217.5 933.5 1223.5 938.5 1228.5 939.5 1237.5 946.5 1240.5 946.5 1257.5 957.5 1262.5 959.5 1265.5 962.5;1221.5 938.5 1222.5 938.5 1214.5 949.5 1206.5 956.5 1194.5 955.5 1193.5 956.5 1177.5 957.5 1176.5 960.5;1235.5 945.5 1234.5 949.5 1232.5 951.5 1232.5 955.5 1230.5 958.5 1227.5 970.5 1224.5 971.5 1221.5 970.5 1206.5 957.5 1207.5 955.5;1134.5 951.5 1139.5 951.5 1141.5 954.5 1144.5 972.5 1143.5 973.5 1133.5 973.5 1132.5 974.5 1123.5 974.5 1122.5 973.5 1120.5 968.5 1120.5 964.5 1134.5 960.5 1142.5 960.5;1344.5 951.5 1347.5 961.5 1347.5 969.5 1343.5 976.5 1335.5 984.5 1329.5 985.5;1003.5 953.5 1015.5 953.5 1023.5 957.5;1119.5 953.5 1119.5 955.5 1122.5 955.5 1131.5 952.5;1117.5 954.5 1117.5 956.5 1108.5 957.5 1102.5 961.5 1098.5 961.5 1095.5 963.5 1090.5 963.5 1089.5 964.5 1058.5 963.5 1047.5 966.5;972.5 955.5 980.5 957.5 993.5 957.5 997.5 956.5 998.5 955.5 997.5 955.5 996.5 956.5;1169.5 960.5 1153.5 977.5 1148.5 979.5 1143.5 979.5 1138.5 981.5 1118.5 984.5 1106.5 988.5 1053.5 987.5 1052.5 988.5 1036.5 989.5 1024.5 980.5 1018.5 979.5 1014.5 982.5 1003.5 984.5 1002.5 986.5 999.5 986.5 982.5 992.5 967.5 994.5 967.5 995.5;999.5 963.5 999.5 969.5 1002.5 977.5 1003.5 984.5;1025.5 964.5 1031.5 968.5 1040.5 968.5 1045.5 967.5 1046.5 965.5;1073.5 964.5 1073.5 969.5 1074.5 970.5 1073.5 971.5 1073.5 977.5;1090.5 967.5 1090.5 969.5 1096.5 969.5 1109.5 966.5;918.5 968.5 927.5 968.5 933.5 973.5 950.5 973.5;878.5 969.5 878.5 987.5 879.5 988.5 881.5 1005.5 882.5 1005.5;1076.5 969.5 1090.5 969.5;1224.5 972.5 1222.5 979.5 1222.5 985.5 1218.5 991.5 1215.5 1002.5 1212.5 1006.5 1212.5 1008.5 1208.5 1011.5 1207.5 1014.5 1206.5 1034.5 1205.5 1035.5 1206.5 1051.5;1124.5 984.5 1124.5 990.5 1126.5 995.5 1127.5 1007.5 1128.5 1008.5 1128.5 1028.5;1004.5 985.5 1012.5 1002.5 1012.5 1007.5 1011.5 1008.5 1004.5 1008.5 999.5 1010.5 992.5 1010.5 991.5 1011.5 968.5 1012.5;1223.5 986.5 1226.5 986.5 1228.5 988.5 1237.5 991.5 1257.5 991.5;1053.5 988.5 1054.5 1011.5 1055.5 1012.5 1055.5 1032.5 1057.5 1036.5;1296.5 990.5 1323.5 990.5 1324.5 991.5;584.5 991.5 612.5 992.5;1265.5 991.5 1295.5 991.5 1296.5 990.5;911.5 1001.5 912.5 1007.5 914.5 1008.5 916.5 1027.5 917.5 1028.5 917.5 1052.5 918.5 1055.5 919.5 1056.5 925.5 1056.5 926.5 1055.5 938.5 1056.5 942.5 1054.5 942.5 1049.5 940.5 1046.5 935.5 1044.5 917.5 1045.5;1024.5 1005.5 1036.5 1005.5 1047.5 1011.5 1054.5 1011.5;615.5 1006.5 609.5 1013.5 606.5 1022.5 606.5 1029.5 616.5 1030.5 629.5 1036.5 632.5 1036.5;1129.5 1006.5 1176.5 1006.5;1177.5 1008.5 1183.5 1008.5 1192.5 1011.5 1209.5 1010.5;1062.5 1009.5 1076.5 1009.5 1077.5 1010.5 1087.5 1010.5 1088.5 1011.5 1108.5 1011.5 1119.5 1008.5;1211.5 1010.5 1212.5 1011.5 1256.5 1011.5;1257.5 1012.5 1305.5 1012.5;916.5 1013.5 935.5 1014.5 942.5 1018.5 945.5 1021.5 946.5 1025.5 948.5 1048.5 950.5 1056.5 950.5 1066.5 951.5 1067.5 951.5 1082.5 947.5 1091.5 938.5 1101.5 938.5 1104.5;583.5 1028.5 606.5 1028.5;668.5 1029.5 673.5 1044.5 673.5 1050.5 671.5 1055.5 663.5 1065.5 659.5 1066.5 656.5 1064.5 645.5 1047.5 644.5 1043.5;1078.5 1037.5 1090.5 1050.5 1096.5 1053.5;1204.5 1052.5 1196.5 1067.5 1196.5 1070.5;1235.5 1053.5 1235.5 1068.5 1236.5 1069.5 1237.5 1080.5;660.5 1067.5 678.5 1080.5 698.5 1090.5 705.5 1098.5 705.5 1106.5;1194.5 1072.5 1193.5 1088.5 1192.5 1089.5 1192.5 1098.5 1193.5 1098.5;904.5 1105.5 904.5 1112.5 907.5 1119.5 908.5 1125.5 910.5 1128.5 934.5 1128.5 935.5 1129.5 940.5 1129.5 941.5 1132.5 942.5 1132.5;934.5 1105.5 934.5 1112.5 939.5 1125.5 939.5 1128.5 938.5 1127.5 937.5 1129.5;704.5 1107.5 702.5 1116.5 687.5 1127.5 677.5 1137.5 671.5 1148.5 670.5 1153.5 670.5 1166.5 672.5 1174.5 672.5 1183.5 669.5 1193.5 669.5 1207.5 673.5 1219.5 672.5 1237.5 675.5 1242.5 678.5 1252.5;1195.5 1115.5 1208.5 1127.5 1218.5 1132.5 1224.5 1137.5 1224.5 1141.5 1226.5 1146.5 1226.5 1156.5 1227.5 1157.5 1227.5 1159.5 1225.5 1160.5 1225.5 1167.5 1224.5 1168.5 1224.5 1172.5 1226.5 1174.5 1225.5 1175.5 1226.5 1175.5;1354.5 1116.5 1361.5 1116.5 1372.5 1121.5 1377.5 1126.5 1383.5 1138.5 1382.5 1142.5 1364.5 1143.5 1358.5 1145.5 1355.5 1144.5 1333.5 1144.5 1332.5 1145.5 1313.5 1145.5 1309.5 1146.5 1307.5 1148.5 1306.5 1152.5 1291.5 1172.5 1290.5 1178.5;1353.5 1117.5 1346.5 1124.5 1327.5 1127.5 1315.5 1140.5 1315.5 1144.5 1316.5 1143.5 1317.5 1145.5;1236.5 1126.5 1228.5 1135.5 1225.5 1135.5 1224.5 1137.5;686.5 1127.5 680.5 1134.5;1272.5 1144.5 1307.5 1146.5 1308.5 1147.5;1283.5 1146.5 1283.5 1154.5 1282.5 1155.5 1282.5 1173.5 1283.5 1174.5 1282.5 1179.5 1284.5 1180.5;1356.5 1146.5 1352.5 1151.5 1343.5 1159.5 1339.5 1161.5 1325.5 1175.5 1324.5 1179.5;774.5 1148.5 765.5 1158.5;1194.5 1148.5 1204.5 1157.5;853.5 1151.5 865.5 1154.5;810.5 1171.5 820.5 1182.5;435.5 1173.5 436.5 1174.5 437.5 1185.5 440.5 1190.5 440.5 1194.5 447.5 1214.5 447.5 1228.5 446.5 1230.5;1259.5 1174.5 1275.5 1174.5 1276.5 1173.5;1321.5 1180.5 1322.5 1203.5 1329.5 1203.5 1338.5 1207.5 1378.5 1207.5 1379.5 1206.5 1395.5 1207.5;1378.5 1186.5 1384.5 1186.5 1386.5 1189.5 1386.5 1206.5;1368.5 1189.5 1369.5 1207.5;1277.5 1198.5 1299.5 1198.5;421.5 1199.5 422.5 1199.5 419.5 1202.5 419.5 1208.5 423.5 1218.5 424.5 1228.5;1283.5 1199.5 1283.5 1212.5;1223.5 1203.5 1224.5 1203.5 1224.5 1208.5 1222.5 1216.5 1220.5 1216.5;1321.5 1203.5 1312.5 1207.5 1307.5 1213.5 1306.5 1218.5;1219.5 1204.5 1217.5 1210.5 1217.5 1217.5 1220.5 1217.5;1352.5 1208.5 1352.5 1227.5 1355.5 1230.5 1384.5 1230.5 1385.5 1229.5 1392.5 1229.5 1393.5 1230.5;1009.5 1218.5 1017.5 1218.5 1032.5 1224.5 1036.5 1224.5;992.5 1222.5 993.5 1222.5 992.5 1226.5 994.5 1229.5 994.5 1232.5 1004.5 1237.5 1007.5 1240.5 1007.5 1250.5 1006.5 1253.5 999.5 1259.5 994.5 1259.5 987.5 1255.5 983.5 1251.5 983.5 1239.5 984.5 1237.5 988.5 1233.5 994.5 1232.5;1303.5 1222.5 1304.5 1222.5 1302.5 1224.5 1301.5 1232.5 1292.5 1243.5 1294.5 1250.5 1293.5 1254.5 1280.5 1266.5 1276.5 1268.5 1266.5 1268.5 1264.5 1270.5 1263.5 1273.5 1263.5 1279.5 1264.5 1280.5 1266.5 1281.5 1281.5 1280.5 1283.5 1282.5 1285.5 1288.5 1285.5 1300.5 1278.5 1307.5 1255.5 1308.5 1256.5 1338.5 1251.5 1360.5 1250.5 1389.5 1248.5 1395.5 1243.5 1403.5 1235.5 1411.5 1231.5 1411.5 1227.5 1418.5 1230.5 1425.5 1239.5 1438.5 1264.5 1470.5 1279.5 1485.5 1286.5 1490.5 1290.5 1490.5 1302.5 1494.5;1347.5 1228.5 1348.5 1228.5 1347.5 1229.5 1344.5 1230.5 1336.5 1230.5 1328.5 1232.5 1326.5 1234.5;1219.5 1230.5 1234.5 1230.5 1237.5 1233.5;1354.5 1230.5 1352.5 1236.5 1350.5 1237.5 1350.5 1242.5 1352.5 1244.5 1353.5 1248.5;1264.5 1236.5 1257.5 1250.5 1254.5 1253.5 1254.5 1255.5 1249.5 1258.5 1246.5 1262.5 1246.5 1276.5 1250.5 1279.5 1253.5 1279.5 1256.5 1284.5 1255.5 1287.5 1255.5 1308.5;927.5 1265.5 927.5 1273.5 928.5 1274.5 928.5 1282.5 930.5 1292.5 929.5 1300.5;1131.5 1269.5 1118.5 1281.5;794.5 1283.5 796.5 1283.5 798.5 1285.5 797.5 1290.5 793.5 1290.5 791.5 1295.5 788.5 1298.5 780.5 1302.5 775.5 1307.5 772.5 1316.5 772.5 1322.5 774.5 1323.5;930.5 1291.5 932.5 1293.5 953.5 1297.5 971.5 1305.5 979.5 1306.5 990.5 1310.5 1003.5 1311.5 1004.5 1312.5 1026.5 1311.5;627.5 1302.5 640.5 1302.5;642.5 1302.5 671.5 1302.5;1159.5 1308.5 1159.5 1317.5 1161.5 1323.5 1165.5 1326.5 1171.5 1334.5 1187.5 1334.5 1187.5 1333.5;1027.5 1311.5 1036.5 1311.5 1043.5 1313.5 1073.5 1313.5 1074.5 1314.5 1104.5 1313.5;932.5 1319.5 932.5 1326.5 934.5 1330.5 934.5 1335.5;1197.5 1333.5 1206.5 1333.5 1207.5 1332.5;1170.5 1334.5 1170.5 1336.5 1165.5 1342.5 1165.5 1345.5 1163.5 1345.5 1159.5 1351.5 1147.5 1361.5 1146.5 1364.5;586.5 1339.5 579.5 1347.5;1109.5 1351.5 1094.5 1366.5 1089.5 1378.5 1077.5 1396.5 1074.5 1405.5 1074.5 1410.5;574.5 1354.5 563.5 1364.5;953.5 1422.5 961.5 1422.5 971.5 1424.5 990.5 1424.5 991.5 1425.5 1000.5 1425.5 1001.5 1426.5 1020.5 1428.5;931.5 1424.5 940.5 1425.5 944.5 1423.5;931.5 1425.5 931.5 1432.5 934.5 1434.5 937.5 1434.5 940.5 1432.5 940.5 1425.5;1506.5 1486.5 1496.5 1495.5;1250.5 1502.5 1251.5 1503.5 1253.5 1502.5 1267.5 1502.5;1340.5 1513.5 1344.5 1513.5 1347.5 1515.5 1350.5 1514.5;1339.5 1514.5 1330.5 1522.5 1321.5 1533.5 1321.5 1535.5;1327.5 1528.5 1342.5 1543.5 1346.5 1545.5";
      private static const TERRAIN_LIGHT:String = "486.5 36 475.2 43.8 452.8 48.2 434.5 60 396.8 60.2 364.2 92.8 363.8 99.2 348.2 108.8 348 142.5 344.2 144.8 343.8 155.2 336.2 160.8 332 186.5 324 201.5 324 214.5 316 225.5 319.8 235.2 288.2 252.8 288.8 283.8 295.2 283.8 296.2 276.8 304.8 268.2 328.8 256.2 339.2 255.8 355.8 243.2 348 226.5 348 209.5 367.8 187.2 383.8 159.2 392 121.5 404.2 92.8 420.8 76.2 454.5 76 509.5 48 642.5 48 645.5 44 682.5 48 697.5 56 711.2 56.2 747.2 76.2 759.8 88.8 768.8 111.8 802.5 112 819.8 128.8 835.8 156.8 836 166.5 844 181.5 844 198.5 852 213.5 852 246.5 860 257.5 856 274.5 864 281.5 864 298.5 847.8 335.2 831.2 351.8 820 353.5 824 378.5 828 381.5 828 430.5 824.8 435.8 834.5 436 837.5 440 870.5 440 883.8 427.2 888 405.5 892 402.5 888 333.5 900.2 304.8 932.8 272.2 953.5 264 982.5 264 984.8 260.2 995.2 259.8 1011.2 251.8 1023.8 235.2 1028 193.5 1024 190.5 1019.8 164.8 1004.2 151.2 992 126.5 992 41.5 987.2 36.2 976 41.5 976 70.5 972 73.5 972 94.5 968 97.5 967.8 139.2 955.2 151.8 938.5 160 901.5 160 823.2 84.2 816.8 83.8 810.5 76 793.5 76 790.5 72 777.5 76 768.8 71.8 730.5 36;1006.5 36 1000 41.5 1000 122.5 1003.8 124.8 1004.2 135.2 1015.8 144.8 1031.8 172.8 1032 186.5 1036 189.5 1036 222.5 1023.8 251.2 1015.2 259.8 986.5 272 957.5 272 955.2 275.8 944.8 276.2 908.2 308.8 896 337.5 896 370.5 901.5 376 907.2 375.8 932.8 348.2 954.5 348 973.5 340 1023.2 348.2 1032.8 359.8 1049.5 368 1067.2 363.8 1080 346.5 1080 285.5 1088.8 276.2 1095.2 275.8 1100 265.5 1092.8 264.2 1086.5 272 1080.2 267.2 1083.8 232.8 1060.2 207.2 1051.8 188.8 1040.2 179.2 1028 154.5 1028 141.5 1024 138.5 1024 101.5 1028 98.5 1024 90.5 1024 65.5 1035.8 51.2 1035.8 40.8 1030.5 36;630.5 252 610.5 264 596.8 260.2 595.8 267.2 564.2 292.8 556.2 308.8 556.2 323.2 568 341.5 564 378.5 560 381.5 560 406.5 576.8 423.8 603.2 428.2 629.5 444 642.5 444 663.8 427.2 664 413.5 668 410.5 668 373.5 699.8 339.2 700 309.5 688.2 295.2 691.8 284.8 683.2 276.2 676.8 275.8 659.2 252.2 641.5 256;274.5 260 264 269.5 268.2 335.2 276.8 347.8 287.8 352.8 288.2 359.2 300.8 371.8 315.2 372.2 332 385.5 331.8 391.2 315.2 407.8 305.5 408 300.2 412.8 303.8 419.2 276 453.5 276.2 467.2 287.8 480.8 296.2 519.2 312.2 551.2 347.8 588.8 348.2 595.2 356.8 599.8 370.5 600 373.5 604 430.5 604 433.5 608 447.2 608.2 452 613.5 446.5 620 361.5 620 359.2 623.8 348.8 624.2 320.2 652.8 320.2 659.2 362.5 660 387.2 647.8 393.5 640 439.2 635.8 452.8 620.2 459.2 619.8 467.8 611.2 468.2 604.8 479.8 595.2 479.8 588.8 449.5 588 438.5 580 417.5 580 402.5 588 388.8 587.8 371.2 568.2 352.2 559.2 347.8 544.8 328.2 523.2 328 505.5 324 502.5 324 433.5 327.8 431.2 328.2 420.8 340.8 400.2 355.2 395.8 364.8 384.2 371.2 383.8 380 369.5 371.2 360.2 357.5 360 354.5 356 304.8 351.8 292.2 339.2 288 317.5 284 314.5 280 261.5;1374.5 336 1360.2 340.8 1335.8 395.2 1327.2 403.8 1317.5 404 1278.5 420 1260.8 420.2 1244.2 432.8 1244 442.5 1240 445.5 1244.2 463.2 1256 477.5 1252 534.5 1256.2 543.2 1269.5 552 1323.2 552.2 1331.8 560.8 1332.2 567.2 1357.5 592 1379.2 591.8 1387.2 587.8 1395.8 575.2 1404 505.5 1412.8 492.2 1419.2 491.8 1431.8 479.2 1439.8 463.2 1444 413.5 1452 402.5 1451.8 384.8 1439.2 368.2 1420.8 363.8 1407.2 352.2 1400.8 351.8 1391.2 340.2;838.5 532 832.2 539.2 843.2 543.8 843.8 536.8;902.5 580 900.8 587.8 915.8 587.2 911.2 580.2 905.5 584;502.5 588 455.2 635.8 448 637.5 448.2 643.2 464.8 659.8 471.2 660.2 493.5 680 503.2 679.8 524.8 660.2 531.2 659.8 548 634.5 543.8 616.8 531.2 604.2;922.5 628 916.2 632.8 915.2 639.8 892.2 652.8 891.8 667.2 884 673.5 888 677.5 888 690.5 880.2 696.8 879.8 707.2 872.2 712.8 872 730.5 868.2 735.2 879.2 740.2 899.8 760.8 904.2 775.2 911.8 780.8 916.2 795.2 924.8 803.8 934.5 804 937.5 808 962.5 804 973.5 812 977.5 808 991.2 807.8 992.2 800.8 1007.8 787.2 1004.2 780.8 1019.8 763.2 1020.2 756.8 1032.8 744.2 1039.8 743.2 1032 738.5 1039.8 735.2 1039.8 728.8 1032.2 727.2 1032 709.5 1023.2 700.2 1013.5 704 1004.8 699.8 1003.8 692.8 995.2 684.2 984.8 683.8 968.2 667.2 959.8 648.8 943.2 632.2;310.5 668 300.2 676.8 299.8 683.2 288 697.5 288 738.5 307.8 776.8 316.2 807.2 336.8 823.8 379.2 836.2 392.8 851.8 407.2 852.2 436.8 879.8 464 893.5 464 966.5 455.2 975.8 357.5 976 354.5 972 344.8 972.2 347.8 987.2 332.8 992.2 320.2 1004.8 312 1021.5 312.2 1035.2 358.5 1036 361.5 1032 402.5 1032 405.5 1028 430.5 1028 433.5 1024 446.5 1024 449.5 1028 478.5 1024 492.8 1035.8 518.5 1036 524.8 1043.8 531.2 1043.8 536 1038.5 532 1029.5 540 1010.5 540 1001.5 536 998.5 536 965.5 544 954.5 540 933.5 548 925.5 524.2 887.2 523.8 876.8 499.2 860.2 484.8 859.8 447.2 828.2 412.8 811.8 407.2 804.2 361.5 800 352.8 795.8 335.8 764.8 328.2 759.2 324 733.5 320 730.5 320 701.5 336 669.5;1174.5 936 1172 950.5 1178.5 956 1180 937.5;1126.5 1012 1106.5 1020 1093.5 1016 1086.5 1024 1057.5 1024 1054.5 1028 1041.5 1024 1030.5 1032 1000.8 1032.2 984.2 1048.8 984 1062.5 972.2 1095.2 977.5 1100 1014.5 1100 1017.5 1104 1026.5 1104 1029.5 1100 1038.5 1100 1041.5 1104 1167.2 1103.8 1183.8 1087.2 1184.2 1080.8 1195.8 1071.2 1199.8 1060.8 1192.2 1055.2 1191.8 1044.8 1187.2 1036.2 1180.2 1035.2 1180 1025.5 1175.2 1020.2;302.5 1040 292.2 1048.8 291.8 1059.2 268 1077.5 272.2 1099.2 288 1105.5 287.8 1159.2 280.2 1159.2 280 1117.5 272.8 1116.2 271.8 1131.2 259.2 1147.8 242.5 1156 228.8 1156.2 223.2 1163.8 213.5 1164 208.2 1168.8 212 1178.5 204 1189.5 208 1214.5 200.2 1224.8 199.8 1239.2 186.5 1248 168.8 1248.2 148 1265.5 149.5 1284 182.5 1280 185.5 1276 227.2 1280.2 244 1305.5 239.8 1339.2 227.2 1355.8 220.8 1356.2 203.2 1371.8 185.5 1368 182.5 1372 153.5 1372 152.2 1379.2 166.5 1380 169.5 1384 202.5 1384 217.5 1376 243.2 1371.8 255.8 1363.2 264 1325.5 268 1322.5 268 1309.5 272 1306.5 272 1293.5 256.2 1275.2 256 1253.5 240.2 1239.2 240 1221.5 245.5 1216 282.5 1216 290.5 1212 304.8 1227.8 322.5 1224 328.8 1231.8 343.2 1236.2 348.2 1247.2 359.2 1252.2 379.8 1272.8 384.2 1287.2 399.8 1300.8 404.2 1319.2 431.8 1344.8 436.2 1359.2 452.8 1375.8 474.5 1376 491.2 1384.2 496.8 1391.8 515.2 1396.2 528.8 1415.8 558.5 1416 572.8 1431.8 590.5 1432 601.5 1440 606.5 1436 616.8 1443.8 647.2 1452.2 667.8 1468.8 668.2 1475.2 676 1481.5 676.2 1495.2 683.2 1495.8 684 1481.5 680 1478.5 675.8 1452.8 659.2 1436.2 648.2 1431.2 647.8 1424.8 623.2 1396.2 614.5 1392 557.5 1396 522.5 1380 501.5 1380 487.2 1368.2 472.8 1363.8 463.2 1352.2 452.8 1351.8 440.2 1339.2 424.2 1307.2 423.8 1296.8 412.2 1283.2 411.8 1272.8 400.2 1263.2 399.8 1244.8 392.8 1243.8 375.2 1224.2 368.8 1223.8 360.2 1215.2 359.8 1208.8 344.2 1195.2 343.8 1188.8 332.8 1183.8 312.2 1163.2 312 1101.5 316 1098.5 320 1061.5 328 1045.5;938.5 1044 936.2 1051.2 943.2 1055.8 947.8 1048.8;922.5 1088 908.8 1092.2 908.2 1099.2 927.2 1099.8 927.8 1092.8;946.5 1092 944.2 1103.2 951.2 1103.8 951.8 1092.8;966.5 1108 944.8 1116.2 943.8 1123.2 936.2 1124.8 936.2 1131.2 951.2 1128.2 964.2 1155.2 983.8 1168.8 984.2 1175.2 992 1181.5 992.2 1207.2 1011.8 1224.8 1024.2 1251.2 1036.8 1263.8 1062.5 1268 1100.8 1236.2 1150.5 1236 1155.8 1231.2 1168 1206.5 1168 1193.5 1164 1190.5 1168 1173.5 1156 1162.5 1156 1133.5 1163.8 1123.2 1163.2 1116.2 1145.5 1120 1134.5 1112 1057.5 1116 1054.5 1112 985.5 1112 982.5 1108;690.5 1456 688 1474.5 691.8 1476.8 692 1494.5 696 1497.5 696.2 1535.2 703.8 1540.8 720.8 1571.8 743.2 1580.2 756.8 1595.8 767.8 1600.8 772 1609.5 772 1634.5 780 1649.5 780 1662.5 776.2 1664.8 776 1678.5 767.8 1699.2 740.2 1720.8 740.2 1727.2 787.2 1727.8 808 1702.5 808 1657.5 804 1654.5 804 1637.5 800.2 1635.2 800 1617.5 796 1614.5 796 1589.5 788.2 1583.2 788 1569.5 784 1566.5 784 1557.5 788 1554.5 787.8 1512.8 779.2 1500.2 736.8 1479.8 723.2 1460.2 714.5 1456;470.5 1596 468.2 1607.2 479.2 1607.8 479.8 1596.8;730.5 1736 724 1741.5 724 1790.5 728 1793.5 728.2 1811.2 753.5 1836 774.5 1836 777.5 1832 790.5 1836 792.8 1832.2 802.5 1832 812.8 1839.8 823.2 1840.2 851.8 1872.8 852 1910.5 860.8 1919.8 885.5 1932 938.5 1932 940.8 1935.8 951.2 1936.2 960 1945.5 956 1949.5 957.5 1960 975.2 1959.8 980.2 1948.8 999.8 1935.2 1000 1925.5 995.2 1920.2 984.8 1919.8 974.5 1912 952.8 1911.8 938.5 1900 889.5 1904 880.8 1899.8 864.2 1883.2 856.2 1867.2 839.8 1804.8 834.5 1800 797.5 1800 768.2 1783.2 764 1769.5 767.8 1767.2 768.2 1756.8 779.8 1743.2 779.8 1736.8;1442.5 1748 1440 1810.5 1451.8 1832.8 1452.2 1847.2 1463.8 1860.8 1464 1878.5 1468 1881.5 1472.2 1907.2 1485.5 1920 1506.5 1916 1509.5 1912 1527.2 1911.8 1545.5 1896 1602.5 1896 1619.2 1887.8 1635.8 1867.2 1640 1837.5 1644.8 1832.2 1671.2 1831.8 1680.8 1820.2 1691.2 1819.8 1701.5 1808 1727.2 1808.2 1756.8 1831.8 1795.2 1840.2 1824.8 1871.8 1854.5 1876 1857.5 1880 1879.2 1880.2 1891.8 1892.8 1896.2 1907.2 1908 1917.5 1903.8 1935.2 1892 1953.5 1896.8 1959.8 1942.5 1960 1944.8 1956.2 1955.2 1955.8 1983.2 1939.8 1988.8 1932.2 2003.2 1927.8 2012 1918.5 2012 1893.5 2006.5 1888 1992.8 1892.2 1987.2 1899.8 1971.2 1907.8 1936.8 1911.8 1916.2 1887.2 1911.8 1872.8 1887.2 1848.2 1865.5 1852 1863.2 1848.2 1840.8 1843.8 1820.2 1831.2 1811.2 1812.2 1772.8 1807.8 1726.5 1776 1705.5 1776 1672.8 1788.2 1655.2 1803.8 1632.8 1804.2 1607.2 1843.8 1575.2 1859.8 1529.5 1872 1524.2 1867.2 1519.8 1848.8 1511.2 1840.2 1484.8 1831.8 1476.2 1823.2 1471.8 1808.8 1460.2 1795.2 1460 1777.5 1452.2 1767.2 1451.8 1756.8 1447.2 1748.2;1334.5 1752 1307.2 1779.8 1268.8 1788.2 1259.2 1799.8 1243.2 1807.8 1205.5 1808 1190.5 1800 1180.8 1804.2 1180.8 1815.8 1195.2 1816.2 1219.8 1840.8 1228 1870.5 1215.2 1887.8 1196.8 1892.2 1167.2 1919.8 1136.8 1920.2 1140.2 1935.2 1171.2 1948.2 1184.8 1959.8 1207.2 1959.8 1207.8 1952.8 1192.2 1943.2 1192.2 1932.8 1204.8 1920.2 1243.2 1911.8 1256 1894.5 1252 1869.5 1240 1842.5 1244.8 1832.2 1255.2 1831.8 1277.5 1816 1306.5 1820 1308.8 1816.2 1319.2 1815.8 1345.5 1780 1362.5 1780 1373.5 1788 1410.5 1788 1431.2 1779.8 1436 1773.5 1432 1770.5 1430.5 1756 1377.5 1760 1366.5 1752 1358.5 1756;570.5 1820 543.2 1847.8 516.8 1860.2 508.2 1871.2 519.2 1871.8 544.8 1852.2 551.2 1851.8 575.8 1827.2 575.8 1820.8";
      private static const TERRAIN_DARK:String = "1322.5 36 1308.2 44.8 1308 54.5 1304 57.5 1304 74.5 1300 77.5 1304 85.5 1304 130.5 1296.2 136.8 1296 154.5 1288 165.5 1288.2 195.2 1295.8 200.8 1296.2 207.2 1332.8 239.8 1346.5 240 1350.5 244 1368.8 228.2 1383.2 228.2 1399.8 244.8 1400.2 255.2 1411.8 268.8 1416.2 283.2 1424.8 291.8 1435.2 292.2 1448.8 307.8 1465.5 300 1482.5 300 1485.5 296 1489.5 300 1530.5 296 1535.8 300.8 1524 350.5 1532 357.5 1528 374.5 1536 385.5 1536 402.5 1530.5 408 1516.8 408.2 1508.2 416.8 1508 438.5 1500 449.5 1512.8 475.8 1531.2 475.8 1548 430.5 1548 409.5 1544 401.5 1556 390.5 1548 365.5 1555.8 363.2 1560 341.5 1564 338.5 1563.8 292.8 1556 293.5 1551.8 347.2 1547.2 355.8 1540.8 355.8 1548 289.5 1539.2 280.2 1521.5 280 1513.5 284 1511.2 280.2 1501.5 280 1498.5 284 1485.5 284 1482.5 280 1469.5 280 1452.8 287.8 1447.2 276.2 1436.2 275.2 1427.2 256.2 1417.5 256 1412.2 251.2 1411.8 236.8 1395.2 216.2 1361.5 212 1351.2 223.8 1332.8 227.8 1328.2 223.2 1327.8 212.8 1312.2 203.2 1312 189.5 1304 177.5 1308 174.5 1316 121.5 1320 118.5 1320 97.5 1324 89.5 1316.2 83.2 1316 77.5 1322.5 72 1332 85.5 1324 158.5 1335.8 168.8 1340.8 179.8 1359.2 179.8 1367.8 171.2 1368.2 164.8 1374.5 164 1384.8 179.8 1403.2 180.2 1416.8 199.8 1426.5 200 1431.8 204.8 1432.2 215.2 1440 225.5 1436.2 231.2 1445.5 240 1453.5 236 1470.5 236 1477.5 244 1487.2 243.8 1493.5 236 1514.5 236 1521.5 244 1534.5 240 1543.8 252.8 1544.2 263.2 1553.5 272 1560 270.5 1555.8 244.8 1542.5 224 1485.5 224 1482.5 220 1452.8 215.8 1448 210.5 1447.8 196.8 1435.2 184.2 1424.8 183.8 1416.2 175.2 1416 165.5 1411.2 160.2 1392.8 159.8 1375.2 132.2 1356.8 131.8 1355.8 124.8 1344 118.5 1344.2 108.8 1355.8 99.2 1355.8 92.8 1340.2 75.2 1340 53.5 1335.8 44.8;1494.5 36 1480.8 40.2 1472.2 48.8 1472 66.5 1476.8 75.8 1514.5 80 1517.5 76 1531.2 75.8 1543.8 63.2 1543.2 44.2;1686.5 36 1660.2 52.8 1660 66.5 1652 77.5 1652 102.5 1664 121.5 1660 158.5 1664.2 167.2 1672.8 175.8 1682.5 176 1685.5 180 1703.2 176.2 1704.2 187.2 1719.8 200.8 1719.8 207.2 1708 221.5 1708.2 251.2 1729.5 272 1771.2 267.8 1779.8 259.2 1784.2 232.8 1793.5 224 1803.8 227.2 1800.2 212.8 1811.8 203.2 1812.2 192.8 1821.5 184 1827.2 184.2 1851.8 208.8 1852 230.5 1816.2 268.8 1820 282.5 1816 285.5 1815.2 299.8 1796.8 295.8 1795.8 280.8 1784.2 280.8 1783.8 295.2 1776.2 300.8 1768 321.5 1772.2 339.2 1783.8 344.8 1784 370.5 1788 373.5 1783.8 395.2 1775.2 407.8 1764.8 408.2 1742.5 424 1736.8 423.8 1730.5 416 1712.8 420.2 1700.2 432.8 1699.2 439.8 1680.8 444.2 1664.2 460.8 1664 470.5 1659.2 475.8 1650.5 472 1617.5 472 1610.5 480 1604.8 479.8 1598.5 472 1576.2 471.2 1576.2 460.8 1588 450.5 1588 433.5 1575.2 408.2 1565.5 408 1560.2 412.8 1560.2 423.2 1571.8 432.8 1572 446.5 1560.8 452.2 1556 462.5 1564.8 471.8 1571.8 472.8 1572.2 479.2 1580.8 487.8 1591.2 488.2 1605.5 500 1617.5 492 1638.5 496 1650.5 488 1661.5 512 1667.8 507.2 1668 493.5 1680.2 468.8 1704.8 444.2 1721.5 436 1730.5 436 1733.5 440 1762.5 436 1772.8 424.2 1791.8 415.2 1804 386.5 1804 373.5 1800 370.5 1804 341.5 1784.2 331.2 1784.2 316.8 1802.5 308 1818.5 324 1831.8 311.2 1828.2 276.8 1848.8 256.2 1859.8 251.2 1864.2 224.8 1872 218.5 1864 206.5 1867.8 196.8 1860.8 195.8 1844.2 179.2 1839.2 168.2 1833.5 172 1830.5 168 1813.5 168 1800.2 180.8 1795.8 207.2 1772.2 232.8 1767.8 251.2 1762.5 256 1754.5 252 1746.5 256 1728.8 255.8 1724 250.5 1724 221.5 1739.8 211.2 1744 197.5 1735.2 188.2 1725.5 188 1720.2 183.2 1724 153.5 1731.8 143.2 1732.2 132.8 1741.5 128 1747.8 131.2 1748.2 120.8 1771.8 95.2 1772 89.5 1763.2 76.2 1753.5 76 1750.5 72 1728.8 76.2 1716.2 88.8 1715.8 107.2 1692.2 124.8 1696 146.5 1680.8 163.8 1668 146.5 1684 126.5 1672 106.5 1668 81.5 1671.8 79.2 1672.2 68.8 1688.8 48.2 1718.5 48 1724 42.5 1718.5 36;1222.5 44 1218.5 48 1204.8 48.2 1178.5 68 1168.8 67.8 1167.2 60.2 1160.8 60.2 1155.2 75.8 1140.8 76.2 1126.5 88 1104.8 88.2 1096.8 92.2 1092.2 100.8 1088.2 135.2 1095.8 140.8 1100.2 159.2 1131.8 188.8 1132.2 195.2 1144.8 207.8 1167.2 203.8 1168.2 196.8 1183.8 183.2 1180.2 144.8 1196.8 132.2 1215.2 131.8 1239.8 103.2 1240 89.5 1244 86.5 1240 82.5 1240 65.5;1497.5 48 1523.2 52.2 1523.8 59.2 1496.8 63.8 1492 53.5;1209.5 64 1219.2 64.2 1223.2 75.8 1212.8 72.2 1203.2 79.8 1192.8 80.2 1184.2 88.8 1183.2 95.8 1172.2 95.2 1176.8 84.2 1191.2 79.8;534.5 80 530.5 84 508.8 84.2 494.5 96 476.8 96.2 467.8 115.2 448.2 132.8 439.8 151.2 428.2 160.8 427.8 171.2 412.2 184.8 412 214.5 404 225.5 408 238.5 404.2 240.8 399.8 263.2 384.2 280.8 384 298.5 388 301.5 388.2 315.2 403.8 328.8 408.2 351.2 416.8 355.8 454.5 356 456.8 359.8 467.2 360.2 472.8 371.8 495.2 371.8 504 354.5 503.8 344.8 479.2 324.2 440.8 319.8 424.2 292.8 452.8 272.2 478.5 276 507.2 263.8 528.8 240.2 535.8 239.2 536.2 232.8 552.8 216.2 579.2 211.8 589.5 200 599.2 203.8 624.8 176.2 643.2 175.8 652.8 164.2 659.2 163.8 663.8 159.2 664.2 148.8 675.8 139.2 676 113.5 667.2 92.2 640.8 87.8 634.5 80 621.5 80 610.5 88 603.2 80.2 597.5 80 590.5 92 545.5 88;1141.5 88 1152.8 99.8 1164 97.5 1148 113.5 1160.8 127.8 1168 129.5 1164 137.5 1168 174.5 1154.5 188 1148.8 187.8 1140.2 179.2 1139.8 172.8 1120.2 155.2 1123.8 144.8 1104 130.5 1104.2 112.8 1116.8 100.2 1127.2 99.8;1741.5 88 1747.8 88.8 1747.8 95.2 1736.8 99.8;621.5 96 631.2 96.2 637.5 104 651.2 104.2 664 121.5 659.8 135.2 648.8 140.2 635.2 159.8 612.8 164.2 595.2 183.8 584.8 184.2 579.2 191.8 563.2 199.8 536.8 204.2 527.8 223.2 503.2 247.8 487.2 255.8 468.8 259.8 464 254.5 467.8 244.8 456.8 244.2 459.2 255.8 420.8 268.2 412.2 276.8 411.8 287.2 400.2 291.2 400.2 280.8 411.8 271.2 412.2 264.8 424.8 252.2 430.5 256 435.8 251.2 435.2 244.2 424 242.5 424 221.5 428.8 216.2 435.2 216.2 441.5 224 449.5 220 490.5 224 503.8 211.2 504 201.5 508.8 196.2 531.2 195.8 567.8 171.2 568.2 160.8 580 142.5 580 129.5 571.2 120.2 544.8 111.8 548.8 100.2 565.5 108 602.5 108;1538.5 92 1535.8 107.2 1520.2 120.8 1520 130.5 1539.2 140.2 1550.5 152 1556 146.5 1560 105.5 1551.2 96.2;513.5 100 535.2 100.2 535.2 107.8 513.5 108 496.8 116.2 472.2 140.8 467.2 151.8 460.2 151.2 464.2 136.8 475.2 131.8 492.8 108.2 503.2 107.8;1737.5 104 1743.2 104.2 1744 110.5 1733.5 120 1732 109.5;1713.5 128 1719.8 128.8 1716 133.5 1719.8 143.2 1711.2 151.8 1704.8 151.8 1700.2 140.8;509.5 132 547.2 132.2 552 137.5 547.8 159.2 535.2 171.8 513.5 172 502.5 180 480.8 175.8 488.2 152.8;1341.5 140 1347.8 140.8 1347.2 151.8 1340.2 151.2;734.5 192 724 201.5 724.2 235.2 747.8 256.8 748.2 275.2 772.8 299.8 783.2 303.8 787.8 292.8 776.8 287.8 772 277.5 779.2 276.2 780.2 283.2 787.2 284.2 788.2 291.2 792 290.5 792 273.5 788 270.5 792 257.5 780 246.5 780.2 236.8 792 222.5 791.8 208.8 774.5 192;745.5 208 762.5 208 767.8 212.8 768 230.5 759.2 243.8 752.8 243.8 740.2 227.2 740 213.5;1946.5 212 1940 218.5 1947.8 224.8 1948.2 239.2 1956.8 247.8 1967.2 247.8 1967.8 236.8 1956 226.5 1959.8 216.8;1158.5 248 1144 261.5 1144 282.5 1152 293.5 1144 305.5 1144 346.5 1160.8 363.8 1178.5 364 1181.5 360 1195.2 359.8 1204 350.5 1200 265.5 1191.2 252.2;1165.5 260 1183.2 264.2 1188 269.5 1188 338.5 1178.5 348 1168.8 347.8 1160 338.5 1160 309.5 1168 302.5 1164 277.5 1160 274.5 1160.2 264.8;1570.5 268 1568.2 283.2 1579.2 291.8 1579.8 272.8;334.5 288 316.2 296.8 316 310.5 319.8 312.8 320.2 323.2 328.8 331.8 342.5 332 359.8 319.2 360 297.5 351.2 288.2;405.5 300 411.2 300.2 412.2 307.2 419.8 312.8 419.2 323.8 404.2 307.2;337.5 304 343.8 304.8 343.2 315.8 332.2 315.2;1254.5 312 1244 325.5 1248.2 347.2 1257.5 356 1287.2 351.8 1292 346.5 1291.8 324.8 1279.2 312.2;421.5 328 439.2 336.2 439.8 343.2 432.8 343.8 427.2 336.2 420.8 335.8;1265.5 328 1271.8 328.8 1271.2 339.8 1260.2 335.2;1566.5 380 1564.2 391.2 1571.2 391.8 1571.8 380.8;742.5 384 732.2 392.8 731.8 403.2 724 409.5 724 466.5 733.5 476 758.5 476 764 470.5 764 429.5 756 421.5 767.8 415.2 768 401.5 755.2 384.2;446.5 396 423.2 419.8 404.8 420.2 383.2 443.8 376.8 443.8 367.2 432.2 348.8 432.2 344 437.5 344 466.5 340 469.5 348.2 487.2 352.8 491.8 363.2 492.2 380.8 511.8 406.5 512 413.5 520 478.5 524 485.5 516 493.5 520 515.2 519.8 524 506.5 524 489.5 520 486.5 524 469.5 516 466.5 519.8 452.8 492.2 423.2 492 413.5 487.2 408.2 473.5 408 459.2 396.2;978.5 400 967.2 407.8 952.2 408.8 952 422.5 944 437.5 944 462.5 948 465.5 944.2 499.2 963.8 512.8 964 534.5 971.8 544.8 972.2 555.2 989.5 568 999.8 563.2 988.2 551.2 988 537.5 980 526.5 979.8 504.8 960.2 491.2 971.8 479.2 972 473.5 956 454.5 964.2 424.8 969.5 420 987.2 420.2 1007.8 452.8 1008.2 471.2 1023.8 484.8 1031.8 500.8 1028 534.5 1024 537.5 1028 558.5 1024 562.5 1028.8 567.8 1039.2 567.8 1044 562.5 1040 513.5 1047.8 507.2 1047.8 496.8 1036.2 487.2 1035.8 468.8 1024.2 463.2 1019.8 440.8 1012.2 435.2 1003.8 412.8;445.5 416 455.8 420.8 460.8 431.8 479.2 428.2 488.2 447.2 508 465.5 503.2 475.8 481.5 472 472.2 480.8 476 506.5 471.2 511.8 454.5 504 421.5 504 410.5 496 384.8 495.8 380 490.5 379.8 476.8 360.2 471.2 356 461.5 360.8 452.2 369.5 460 387.2 459.8 399.8 451.2 400.2 444.8 408.8 436.2 431.2 435.8 443.8 423.2;1162.5 428 1144.2 440.8 1140 498.5 1132.2 508.8 1131.8 523.2 1120.2 528.8 1124 542.5 1119.8 551.2 1111.2 559.8 1093.5 560 1079.2 548.2 1061.5 548 1052.2 556.8 1052 570.5 1057.5 576 1070.5 576 1068.2 568.8 1079.2 564.2 1088.8 583.8 1099.2 584.2 1105.5 592 1115.2 591.8 1112.2 564.8 1119.2 563.8 1127.8 555.2 1132.2 536.8 1143.8 527.2 1144.2 512.8 1155.8 503.2 1152.2 484.8 1163.2 480.2 1176 497.5 1172 542.5 1168 545.5 1172 558.5 1148.2 580.8 1136 602.5 1156.8 631.8 1164.8 624.2 1175.8 624.8 1175.8 635.2 1164 646.5 1176.8 663.8 1214.5 664 1222.5 668 1238.5 660 1250.5 668 1260.8 656.2 1271.8 651.2 1272.2 644.8 1284.8 632.2 1290.5 632 1292 650.5 1280 669.5 1284.8 679.8 1299.2 679.8 1310.5 668 1312.8 671.8 1335.2 676.2 1345.5 688 1358.5 688 1368.8 680.2 1378.5 680 1381.5 684 1406.5 684 1409.5 688 1414.5 684 1425.5 692 1446.5 692 1459.8 675.2 1464.2 648.8 1471.8 643.2 1476.2 628.8 1488.8 612.2 1499.2 612.2 1504 617.5 1503.8 623.2 1496.2 628.8 1496.2 639.2 1507.8 631.2 1516 614.5 1515.8 600.8 1510.5 596 1472.8 596.2 1472 610.5 1463.8 627.2 1448.2 644.8 1443.8 671.2 1422.5 680 1415.2 672.2 1405.5 672 1402.5 668 1381.5 668 1378.5 664 1370.5 668 1357.5 668 1354.5 664 1337.5 668 1331.2 660.2 1316.8 659.8 1308.2 655.2 1303.8 624.8 1294.5 616 1272.8 620.2 1254.5 644 1184.8 647.8 1180 641.5 1187.8 635.2 1192 621.5 1172.2 603.2 1168 585.5 1188 562.5 1188 513.5 1192 510.5 1192 493.5 1180 482.5 1175.8 440.8;1542.5 484 1536 489.5 1536 514.5 1528 529.5 1533.5 536 1539.2 535.8 1560 510.5 1559.8 500.8 1548.2 491.2 1547.2 484.2;542.5 488 536 493.5 536 526.5 543.8 528.8 544.2 539.2 552.8 547.8 594.5 548 603.8 543.2 608 505.5 599.2 492.2;770.5 488 756.2 496.8 752.2 515.2 761.5 524 771.2 523.8 777.5 516 787.2 523.8 792 518.5 788 510.5 791.8 492.8 786.5 488;561.5 500 565.5 504 579.2 504.2 591.8 512.8 583.2 531.8 576 530.5 578.5 516 568.2 516.8 572 526.5 567.2 531.8 560.2 527.2 552 509.5;694.5 504 688 509.5 688.2 535.2 693.5 540 715.2 539.8 727.8 527.2 727.8 512.8 714.5 504;1502.5 516 1486.5 524 1472.8 524.2 1456.2 540.8 1456.2 555.2 1472.8 571.8 1497.5 560 1519.8 559.2 1519.8 548.8 1514.5 544 1497.5 544 1495.2 547.8 1476.2 551.2 1476.2 544.8 1488.8 536.2 1498.5 536 1501.5 532 1514.5 536 1519.8 531.2 1520 521.5 1515.2 516.2;1666.5 516 1664 546.5 1668 549.5 1668.2 563.2 1679.2 564.2 1683.8 568.8 1684.2 579.2 1691.2 583.8 1688 569.5 1695.8 560.8 1680.8 555.8 1672.2 547.2;1594.5 524 1588.2 528.8 1583.8 543.2 1567.2 559.8 1549.5 552 1532 561.5 1536.8 579.8 1543.2 579.8 1545.5 572 1568 573.5 1540.2 604.8 1540 618.5 1536 621.5 1536 670.5 1556 681.5 1552 706.5 1559.8 716.8 1560 726.5 1548 749.5 1555.8 783.2 1525.5 788 1518.5 776 1500.8 776.2 1500 782.5 1511.2 784.2 1520.8 799.8 1537.5 808 1547.2 807.8 1568 782.5 1564.2 748.8 1583.2 736.2 1599.8 760.8 1600 774.5 1596.2 776.8 1591.8 799.2 1572.2 808.8 1576.2 839.2 1604.8 867.8 1625.5 876 1639.2 876.2 1644.2 887.2 1651.8 888.8 1654.5 900 1663.8 895.2 1664 873.5 1644.2 851.2 1643.8 840.8 1636.2 831.2 1636 797.5 1648.8 780.2 1663.2 779.8 1663.8 772.8 1637.5 772 1629.5 776 1620.2 767.2 1620 753.5 1612 738.5 1607.8 692.8 1588.8 692.2 1579.2 707.8 1572.8 707.8 1568 702.5 1568 689.5 1583.8 675.2 1583.8 664.8 1569.5 668 1552 658.5 1552.2 644.8 1568 634.5 1567.2 628.2 1556.2 623.2 1556.2 608.8 1563.8 603.2 1572.2 584.8 1587.8 571.2 1588.2 564.8 1599.2 559.8 1620 534.5 1615.2 524.2;1798.5 548 1783.2 563.8 1744.8 576.2 1727.2 595.8 1717.5 596 1712.2 600.8 1708 609.5 1708 642.5 1704 645.5 1708.8 655.8 1727.2 656.2 1743.2 671.8 1752.8 656.2 1759.8 659.2 1760 645.5 1756 641.5 1764.8 632.2 1775.2 631.8 1784.8 620.2 1798.5 620 1801.5 616 1835.2 616.2 1843.8 620.8 1848.8 631.8 1859.2 628.2 1869.5 648 1891.8 635.2 1896 613.5 1888.2 607.2 1888 601.5 1895.8 595.2 1896 589.5 1887.2 580.2 1870.5 572 1820.8 567.8 1807.2 548.2;1702.5 560 1696 578.5 1703.8 580.8 1704.8 591.8 1710.5 592 1708 577.5 1715.2 575.8 1716 569.5;1797.5 568 1807.2 568.2 1808.2 575.2 1816.8 583.8 1843.2 584.2 1847.8 588.8 1848.2 599.2 1852.8 603.8 1863.2 604.2 1871.8 612.8 1871.8 623.2 1859.2 612.2 1844.8 607.8 1842.5 600 1785.5 600 1783.2 607.8 1768.8 612.2 1763.2 619.8 1752.8 620.2 1744.2 628.8 1743.8 643.2 1732.8 647.8 1728 642.5 1728.2 604.8 1733.5 600 1767.2 603.8 1767.8 596.8 1760.2 595.2 1760.2 588.8 1772.8 580.2 1783.2 579.8;730.5 576 720 585.5 724.8 607.8 750.5 608 756.8 600.2 763.8 599.2 759.8 588.8 747.2 576.2;1026.5 580 1020.2 587.2 1041.5 604 1059.2 599.8 1068 590.5 1062.5 584 1033.5 584;1002.5 584 996 589.5 996.2 603.2 1004.8 611.8 1011.2 612.2 1019.8 620.8 1020.2 627.2 1040.8 643.8 1051.2 643.8 1069.5 632 1094.5 636 1099.8 631.2 1094.5 616 1086.5 620 1061.5 616 1047.2 627.8 1040.8 627.8 1036 622.5 1035.8 608.8 1016.8 599.8 1011.8 588.8;790.5 588 768 597.5 780 621.5 784.2 659.2 789.5 664 831.2 663.8 836 657.5 832 654.5 832 617.5 824 610.5 827.8 600.8 819.2 592.2;797.5 604 808 609.5 807.8 619.2 798.5 628 792 622.5 792 609.5;809.5 628 815.2 628.2 820 637.5 814.5 648 796 638.5;1110.5 632 1108 638.5 1116 649.5 1120.2 679.2 1129.5 688 1139.2 684.2 1156.8 707.8 1165.5 712 1182.5 708 1192.8 715.8 1210.5 716 1213.5 720 1222.5 720 1225.5 716 1263.2 716.2 1268 721.5 1264 725.5 1264 742.5 1268.8 747.8 1308 757.5 1306.5 764 1280.8 764.2 1276 769.5 1280.8 779.8 1315.2 775.8 1320 770.5 1316.2 760.8 1335.8 751.2 1334.5 740 1309.5 740 1305.5 744 1302.5 740 1281.5 740 1276.2 735.2 1281.5 728 1315.2 731.8 1324 718.5 1318.5 708 1293.5 708 1290.5 704 1261.5 708 1259.2 704.2 1241.5 704 1238.5 700 1217.5 704 1214.5 700 1196.8 699.8 1190.5 692 1169.5 692 1161.5 696 1152.8 691.8 1132.2 667.2 1136 653.5 1131.8 644.8 1119.2 632.2;1898.5 640 1868.2 672.8 1868.2 679.2 1876.8 687.8 1883.2 687.8 1895.8 675.2 1896.8 668.2 1910.5 668 1923.8 659.2 1916.2 655.2 1911.2 640.2;1502.5 652 1488.2 664.8 1488 682.5 1480.2 688.8 1476.8 711.8 1483.2 711.8 1495.8 699.2 1503.8 683.2 1504 669.5 1512 657.5;374.5 684 359.2 695.8 349.5 696 344.2 700.8 344.2 727.2 362.5 728 364.8 731.8 394.5 736 397.5 740 415.2 739.8 424 730.5 415.8 692.8 404.8 691.8 394.5 684;377.5 700 391.2 700.2 407.8 719.2 401.5 724 398.5 720 364.8 715.8 364.2 708.8;570.5 704 556.2 712.8 552.2 731.2 561.5 740 574.5 740 589.5 732 595.2 735.8 603.8 712.8 586.5 704;1450.5 708 1446.5 712 1416.8 712.2 1408.8 716.2 1400.2 728.8 1404.2 751.2 1412 761.5 1408 770.5 1416 777.5 1415.8 787.2 1408 793.5 1407.8 807.2 1400.2 815.2 1420.8 843.8 1434.5 844 1439.8 848.8 1439.8 855.2 1432 861.5 1432.2 875.2 1475.8 924.8 1472 930.5 1476.8 935.8 1510.5 940 1513.5 944 1538.5 940 1571.2 951.8 1587.8 935.2 1580 905.5 1591.8 896.8 1574.5 888 1556.8 887.8 1548.2 879.2 1547.8 868.8 1542.5 864 1536.2 868.8 1531.8 891.2 1520.2 887.2 1524 865.5 1528 862.5 1524 845.5 1531.8 839.2 1531.8 832.8 1521.5 832 1519.2 835.8 1489.5 840 1486.5 844 1480 838.5 1480.2 832.8 1492 822.5 1492.2 800.8 1500 794.5 1495.2 784.2 1481.5 784 1476.2 788.8 1476 814.5 1464 825.5 1464 850.5 1481.5 864 1493.5 856 1507.8 856.8 1504.2 899.2 1515.2 904.2 1516.8 911.8 1531.2 912.2 1531.8 923.2 1492.8 923.8 1479.8 900.8 1468.8 895.8 1452.2 875.2 1452 845.5 1456 841.5 1448 830.5 1456 810.5 1452 789.5 1432.2 779.2 1427.8 752.8 1420 746.5 1420 733.5 1424.8 728.2 1458.5 728 1467.8 719.2 1463.2 708.2;1722.5 708 1720 718.5 1726.5 724 1732 713.5;458.5 732 444.8 736.2 432.2 748.8 432.2 771.2 439.8 776.8 444.8 791.8 483.2 791.8 488 781.5 476 762.5 475.8 740.8;1722.5 732 1716.2 736.8 1716.2 743.2 1721.5 748 1731.2 747.8 1735.8 736.8;453.5 752 459.8 752.8 463.2 775.8 448.2 763.2;562.5 748 548.2 756.8 547.2 763.8 532.8 760.2 523.2 771.8 500.8 784.2 500.2 791.2 512.8 803.8 522.5 804 525.5 808 539.2 807.8 545.5 800 555.2 803.8 569.5 792 582.5 792 588.8 799.8 595.2 799.8 600 794.5 600.2 780.8 611.2 779.8 615.8 768.8 602.5 760 584.8 767.8 583.8 760.8 571.2 748.2;754.5 748 738.5 760 708.8 760.2 680.2 784.8 679.2 791.8 668.8 788.2 660 801.5 663.8 819.2 655.2 823.8 633.5 820 629.5 824 624.2 819.2 628 814.5 628 789.5 622.5 784 608.2 796.8 608 806.5 612 810.5 607.2 815.8 598.5 808 592 813.5 592 826.5 596 829.5 592 866.5 600 873.5 596.2 891.2 623.2 896.2 631.8 904.8 632 918.5 636 921.5 635.8 943.2 630.5 948 616.8 948.2 600.2 964.8 596.2 987.2 601.5 992 611.2 988.2 615.8 992.8 616.2 1003.2 631.8 1016.8 640.2 1035.2 659.8 1036.8 660 1054.5 667.8 1060.8 668.2 1071.2 684.8 1083.8 699.2 1088.2 704.2 1099.2 713.5 1104 719.8 1096.8 695.2 1072.2 684.2 1067.2 671.8 1032.8 664.8 1035.8 663.2 1024.2 640.2 1015.2 643.2 1000.2 628.2 999.2 628.8 992.2 639.2 991.8 643.8 984.8 634.5 980 616.2 979.2 616.2 972.8 632.8 956.2 641.5 972 647.2 971.8 656 957.5 652 954.5 652 909.5 648.2 907.2 647.8 896.8 628.8 887.8 623.2 880.2 612.8 879.8 604.2 871.2 606.5 860 612.8 871.8 628 874.5 623.8 860.8 612.2 851.2 612.8 840.2 630.5 844 632.8 840.2 642.5 840 650.5 844 652.8 840.2 662.5 840 667.2 843.8 672 838.5 672 821.5 680.2 800.8 704.8 776.2 758.5 764 761.5 768 779.2 768.2 804.8 783.8 815.2 784.2 835.8 804.8 840 813.5 840 838.5 844 841.5 840.2 867.2 844.2 875.2 876.8 903.8 898.5 904 906.5 900 914.5 908 932 890.5 930.5 880 924.8 880.2 918.5 888 881.5 888 872.8 883.8 852 862.5 856 854.5 856 845.5 852 842.5 856 838.5 856 813.5 843.8 784.8 820.8 779.8 811.2 768.2 792.8 763.8 787.2 752.2 769.5 760;561.5 764 567.8 771.2 551.2 791.8 541.5 792 538.5 788 528.2 791.2 528.2 784.8 540.8 772.2 555.2 775.8;1082.5 772 1068.2 784.8 1068.2 803.2 1081.5 816 1103.2 811.8 1108 806.5 1108 797.5 1104 794.5 1108 785.5 1103.8 776.8 1098.5 772;1258.5 772 1248 777.5 1248.2 787.2 1253.5 792 1268 782.5 1260.2 779.2;1186.5 776 1164 785.5 1164.2 791.2 1172 797.5 1164 814.5 1173.5 824 1179.8 823.2 1176 805.5 1188.8 788.2 1196 789.5 1188 801.5 1193.5 812 1212 790.5 1207.2 780.2;1085.5 784 1095.8 788.8 1095.2 799.8 1084.2 799.2;1126.5 784 1124.2 819.2 1152 837.5 1136.8 840.2 1128.2 848.8 1132.8 859.8 1142.5 860 1148.2 844.8 1159.8 839.2 1160 829.5 1136.2 811.2 1136.2 804.8 1141.5 800 1158.5 804 1164 797.5 1159.8 788.8 1151.2 784.2;1613.5 796 1619.8 796.8 1620 830.5 1628.2 847.2 1635.8 852.8 1635.2 859.8 1620.8 859.8 1619.8 852.8 1608.8 847.8 1588.2 823.2 1592.2 808.8 1603.2 807.8;734.5 796 720.8 800.2 711.8 819.2 704 825.5 704.2 847.2 715.2 848.2 716 858.5 700.2 876.8 696 906.5 688 917.5 684 978.5 688 981.5 688 1002.5 692 1005.5 692 1022.5 700.2 1043.2 715.8 1052.8 716 1062.5 720.8 1067.8 731.2 1068.2 739.8 1076.8 736.2 1103.2 750.5 1104 756 1098.5 755.8 1072.8 747.2 1060.2 728.2 1051.2 728 1041.5 723.2 1036.2 712.2 1031.2 711.8 1016.8 704 1010.5 704 973.5 700 970.5 700 945.5 704 942.5 704.2 920.8 712 910.5 712 889.5 727.8 875.2 728.2 864.8 736 854.5 735.8 844.8 728 834.5 728 821.5 740.8 808.2 782.5 816 785.5 820 799.8 816.8 804 846.5 812 861.5 812.2 895.2 820.2 911.2 831.2 916.2 848.8 935.8 859.2 932.2 876.8 947.8 887.2 948.2 900.8 959.8 927.2 964.2 924.2 971.2 932.8 975.8 948 973.5 940.8 971.8 939.8 964.8 932.8 963.8 923.2 952.2 916.8 951.8 911.2 940.2 884.8 931.8 879.2 924.2 852.8 919.8 828.2 895.2 828 857.5 820 846.5 819.8 828.8 795.2 800.2;1302.5 804 1287.2 819.8 1261.5 816 1260.2 823.2 1273.5 832 1290.5 832 1301.5 820 1331.2 820.2 1352 849.5 1351.8 859.2 1344 869.5 1344.2 883.2 1371.8 912.8 1372 926.5 1352.2 936.8 1351.8 955.2 1344.8 956.2 1332.2 972.8 1336.8 979.8 1344 981.5 1343.8 987.2 1336.2 992.8 1335.8 1003.2 1315.2 1023.8 1304.8 1024.2 1288.2 1040.8 1287.8 1059.2 1276.2 1068.8 1267.8 1091.2 1260.2 1092.8 1261.5 1116 1267.8 1115.2 1268.2 1100.8 1279.8 1095.2 1280.8 1084.2 1295.8 1083.2 1312.8 1040.2 1329.5 1032 1347.8 1035.2 1344 1017.5 1355.8 1011.2 1352.2 996.8 1363.8 987.2 1368.8 976.2 1380 974.5 1364.2 963.2 1368.2 940.8 1391.2 935.8 1393.5 932 1407.2 931.8 1420 922.5 1414.5 912 1389.5 920 1380.2 911.2 1375.8 892.8 1360 878.5 1360.2 868.8 1368 857.5 1360 846.5 1363.8 836.8 1359.2 828.2 1352.2 827.2 1347.8 808.8 1341.5 804 1333.5 812 1330.5 808;1214.5 824 1213.5 844 1223.2 843.8 1233.5 836 1252 834.5 1246.5 824 1237.5 824 1234.5 828;1210.5 844 1200.2 844.8 1199.8 859.2 1184.8 875.8 1203.8 875.2 1208 853.5 1212 850.5;654.5 852 652 878.5 658.5 880 660 865.5;974.5 864 970.5 868 944.8 868.2 944.8 883.8 958.5 880 960.8 883.8 970.5 884 974.5 880 1001.5 900 1023.8 895.2 1019.2 884.2 1000.8 883.8;1074.5 864 1071.8 871.2 1059.2 879.8 1036.8 880.2 1032 890.5 1037.5 896 1067.2 887.8 1073.5 880 1095.2 879.8 1097.5 872 1110.5 872 1113.5 876 1132 874.5 1130.5 868 1081.5 868;1186.5 888 1183.8 899.2 1175.2 907.8 1144.8 908.2 1135.2 919.8 1120.8 920.2 1112.2 928.8 1111.2 935.8 1101.5 936 1074.5 948 1061.5 948 1046.5 956 1029.5 952 1024.2 959.2 1038.5 964 1040.8 960.2 1070.5 956 1073.5 952 1094.5 956 1097.5 952 1135.2 947.8 1143.8 943.2 1144.2 936.8 1152.8 928.2 1167.2 927.8 1180.8 912.2 1195.8 915.2 1192 906.5 1195.8 892.8;1549.5 900 1559.8 904.8 1568 921.5 1567.2 931.8 1544.2 923.2 1548 909.5 1544 905.5;1133.5 924 1139.8 927.2 1127.2 939.8 1120.8 939.8 1120.2 932.8 1127.2 931.8;1638.5 928 1636.2 935.2 1647.2 939.8 1647.8 928.8;1670.5 928 1660 937.5 1660 946.5 1664 949.5 1660 953.5 1660.2 967.2 1675.8 976.8 1688.8 1003.8 1699.2 1003.8 1708 990.5 1700 970.5 1703.8 956.8 1696.2 951.2 1695.8 940.8 1683.2 928.2;662.5 940 660 942.5 664.2 951.2 671.2 951.8 671.8 940.8;1677.5 944 1683.8 944.8 1683.2 959.8 1672.2 955.2;966.5 956 964 958.5 968.8 967.8 979.8 967.2 972.2 963.2 971.2 956.2;858.5 1008 844.2 1020.8 836 1037.5 836.2 1051.2 852.8 1067.8 868.8 1075.8 903.2 1075.8 916 1058.5 916 1025.5 911.8 1016.8 902.5 1008 884.2 1008.8 884.2 1015.2 891.2 1016.2 903.8 1028.8 908 1050.5 895.2 1063.8 873.5 1064 852.2 1047.2 852 1033.5 860.8 1020.2 871.2 1019.8 880 1013.5 874.5 1008;354.5 1052 344 1061.5 344 1086.5 352.8 1095.8 358.5 1092 360.2 1099.2 366.5 1100 368.8 1092.2 375.2 1091.8 383.8 1083.2 384 1073.5 371.2 1052.2;1346.5 1076 1335.2 1083.8 1324.8 1084.2 1312.2 1100.8 1307.8 1119.2 1291.2 1135.8 1280.8 1136.2 1279.8 1143.2 1272 1145.5 1274.5 1156 1276.8 1148.2 1307.2 1143.8 1337.5 1100 1343.8 1100.8 1344.2 1107.2 1352.8 1115.8 1363.2 1112.2 1383.8 1128.8 1384 1138.5 1379.2 1143.8 1364.8 1144.2 1343.2 1163.8 1336.2 1163.2 1335.8 1152.8 1330.5 1148 1312.8 1148.2 1300.2 1160.8 1300 1170.5 1304.8 1175.8 1327.8 1176.8 1328.2 1195.2 1341.5 1204 1359.2 1203.8 1373.5 1188 1398.5 1188 1404 1193.5 1391.8 1219.2 1384.8 1220.2 1383.2 1227.8 1372.2 1228.8 1371.8 1235.2 1364.2 1240.8 1368 1246.5 1363.2 1251.8 1353.5 1252 1348.2 1247.2 1347.2 1228.2 1328.8 1228.2 1332 1234.5 1328.2 1239.2 1336 1245.5 1332.2 1259.2 1337.5 1264 1366.5 1264 1372 1258.5 1372.2 1244.8 1382.5 1244 1399.2 1252.2 1404.8 1259.8 1411.2 1259.8 1411.8 1252.8 1395.2 1236.2 1377.5 1236 1376.2 1232.8 1387.2 1231.8 1388.8 1224.2 1403.2 1219.8 1416.8 1204.2 1431.2 1203.8 1433.5 1196 1439.8 1196.8 1451.8 1220.8 1456.8 1255.8 1467.8 1247.2 1468.2 1240.8 1476.8 1232.2 1491.2 1231.8 1496 1226.5 1499.8 1200.8 1494.5 1196 1480.8 1195.8 1475.2 1184.2 1448.8 1183.8 1438.5 1172 1429.5 1172 1426.5 1176 1369.5 1176 1350.5 1192 1341.5 1192 1336.2 1187.2 1348.8 1172.2 1355.2 1171.8 1376.8 1152.2 1407.2 1151.8 1412.8 1136.2 1422.5 1140 1428 1134.5 1399.2 1108.2 1380.8 1111.8 1372 1102.5 1375.8 1088.8 1360.8 1087.8 1355.2 1076.2;442.5 1092 436.2 1096.8 436 1118.5 432 1121.5 432 1150.5 440 1169.5 440 1202.5 436.2 1204.8 436 1214.5 443.2 1216.2 447.8 1224.8 452 1254.5 464 1273.5 464 1310.5 471.8 1320.8 472.2 1335.2 484.8 1351.8 495.2 1352.2 504.8 1359.8 543.2 1359.8 559.2 1351.8 583.8 1323.2 580 1301.5 595.8 1287.2 599.8 1268.8 587.2 1256.2 568.2 1255.2 572 1229.5 564 1222.5 563.8 1196.8 544.2 1175.2 544 1165.5 539.2 1160.2 521.5 1160 516.2 1155.2 515.8 1148.8 508 1142.5 503.8 1116.8 498.5 1112 484.8 1112.2 484.2 1119.2 492 1129.5 492.2 1143.2 500 1153.5 500.2 1167.2 508.8 1175.8 527.2 1176.2 548 1201.5 544 1222.5 551.8 1232.8 552 1242.5 536 1242.5 539.8 1244.8 540.2 1255.2 556 1266.5 536.8 1268.2 536.2 1275.2 544.8 1283.8 562.5 1284 572.8 1268.2 580 1273.5 575.8 1287.2 560 1297.5 567.8 1315.2 552.2 1328.8 551.8 1335.2 543.2 1343.8 521.5 1344 513.5 1348 496.2 1335.2 491.8 1320.8 480 1310.5 480 1285.5 487.8 1279.2 488 1269.5 472.2 1263.2 464 1213.5 452 1202.5 456 1194.5 456 1157.5 444 1138.5 444.2 1128.8 452 1122.5 448 1114.5 452 1097.5;374.5 1104 364 1117.5 364.2 1135.2 376.8 1147.8 391.2 1147.8 403.8 1135.2 403.8 1116.8 391.2 1104.2;710.5 1112 699.2 1123.8 692.8 1124.2 672 1149.5 672 1166.5 675.8 1168.8 676.2 1179.2 684 1185.5 688.2 1223.2 700.8 1235.8 719.2 1240.2 724.8 1251.8 747.2 1256.2 756.8 1263.8 775.2 1268.2 788.8 1279.8 800 1281.5 800 1290.5 796 1293.5 799.8 1315.2 784.2 1328.8 783.8 1343.2 776.2 1348.8 776 1362.5 768 1373.5 768.2 1383.2 780 1405.5 780.2 1427.2 784.2 1435.2 800.8 1447.8 810.5 1448 813.5 1452 838.5 1452 842.5 1448 867.2 1460.2 875.8 1468.8 876.2 1483.2 884 1489.5 879.8 1507.2 872.2 1512.8 871.8 1523.2 848.2 1540.8 843.8 1555.2 836.2 1560.8 836 1590.5 828.2 1596.8 828 1606.5 836 1617.5 836.2 1635.2 847.8 1644.8 852.8 1655.8 862.5 1656 867.8 1660.8 868.2 1691.2 883.8 1704.8 884.2 1719.2 890.5 1720 903.8 1707.2 903.8 1692.8 884.2 1683.2 888 1673.5 884.2 1671.2 879.8 1648.8 852.2 1627.2 852 1617.5 848 1614.5 848.2 1596.8 860 1586.5 852.2 1568.8 871.8 1555.2 872.2 1548.8 883.8 1535.2 884.2 1520.8 900 1510.5 892 1494.5 896 1473.5 888.2 1463.2 887.8 1448.8 873.5 1448 864 1442.5 864.8 1436.2 875.2 1435.8 884 1425.5 865.5 1424 857.5 1428 849.5 1424 843.2 1431.8 817.5 1440 796.2 1423.2 799.8 1412.8 792.2 1407.2 791.8 1396.8 780 1377.5 787.8 1371.2 792.2 1352.8 803.8 1343.2 804 1333.5 808 1330.5 812 1273.5 803.2 1260.2 764.8 1251.8 755.2 1240.2 712.8 1223.8 700.2 1211.2 700 1177.5 688.2 1167.2 684 1149.5 719.8 1119.2;738.5 1112 732 1118.5 743.8 1128.8 743.8 1135.2 723.2 1159.8 716 1161.5 720.8 1167.8 750.5 1172 755.8 1176.8 747.8 1191.2 736.2 1200.8 736.2 1207.2 761.5 1224 791.2 1220.2 808.8 1239.8 815.2 1240.2 831.8 1256.8 840 1277.5 840.2 1319.2 856 1325.5 851.8 1343.2 840.8 1344.2 832.2 1352.8 835.8 1367.2 824.2 1368.8 824.2 1395.2 828.8 1399.8 838.5 1400 848.8 1384.2 886.5 1384 901.5 1392 915.2 1392.2 920 1397.5 919.2 1407.8 905.5 1404 904 1410.5 908 1413.5 908.2 1427.2 928 1441.5 927.8 1447.2 916 1457.5 924 1469.5 924.2 1483.2 935.2 1484.2 940 1494.5 923.2 1511.8 912.2 1516.8 911.8 1523.2 896.2 1540.8 896 1558.5 911.2 1564.2 916.2 1575.2 936.8 1595.8 943.2 1592.2 944 1606.5 939.2 1615.8 932.8 1615.8 927.8 1592.8 914.5 1580 904.8 1580.2 903.8 1587.2 894.5 1596 888 1590.5 891.8 1580.8 884.8 1580.2 880 1585.5 880 1598.5 888.8 1611.8 899.2 1608.2 923.8 1632.8 919.2 1639.8 912.2 1640.8 912 1646.5 928 1661.5 924.2 1699.2 935.2 1703.8 936.2 1692.8 951.2 1691.8 952.2 1684.8 963.8 1675.2 963.8 1668.8 957.5 1668 948.8 1675.8 940 1666.5 944.8 1656.2 949.5 1660 970.5 1660 975.8 1664.8 976 1674.5 960.2 1684.8 960.2 1699.2 973.5 1712 999.2 1708.2 1019.2 1727.8 1024 1722.5 1023.8 1708.8 1012.2 1699.2 1011.8 1688.8 996.2 1675.2 991.8 1660.8 980.2 1647.2 979.8 1636.8 972.8 1635.8 971.8 1628.8 960 1618.5 964 1581.5 960 1578.5 960 1553.5 956.2 1551.2 956 1533.5 952 1530.5 956 1526.5 956 1477.5 940 1466.5 944 1441.5 932 1430.5 936 1409.5 932 1406.5 931.8 1388.8 918.5 1376 873.5 1372 852.2 1363.2 871.8 1347.2 876 1317.5 867.2 1308.2 852.2 1303.2 856 1277.5 852 1274.5 851.8 1252.8 840.2 1247.2 839.8 1236.8 831.2 1224.2 812.8 1223.8 808.2 1219.2 807.8 1208.8 791.2 1196.2 780.8 1200.2 775.2 1207.8 760.2 1207.2 760.2 1196.8 767.8 1191.2 768 1181.5 772 1178.5 772 1165.5 752.2 1155.2 760 1125.5 751.2 1116.2;1350.5 1124 1348.2 1135.2 1355.2 1135.8 1355.8 1124.8;1238.5 1128 1224 1141.5 1224.2 1159.2 1233.5 1168 1248 1162.5 1247.8 1156.8 1236 1146.5 1240 1142.5;898.5 1184 892 1189.5 888.2 1215.2 896.8 1227.8 901.5 1224 919.2 1227.8 928 1214.5 923.8 1192.8 915.2 1184.2;718.5 1192 716.2 1199.2 727.2 1203.8 727.8 1196.8;1457.5 1196 1467.2 1196.2 1468.2 1203.2 1479.8 1208.8 1480 1218.5 1475.2 1223.8 1464.2 1219.2;909.5 1200 915.8 1204.8 915.2 1211.8 904.2 1207.2;1290.5 1224 1284.2 1228.8 1284 1242.5 1280 1245.5 1280 1254.5 1284 1257.5 1283.8 1267.2 1276 1269.5 1280 1282.5 1272.2 1288.8 1272 1310.5 1264 1317.5 1268 1325.5 1264 1346.5 1272 1357.5 1271.8 1371.2 1264.8 1375.8 1246.5 1348 1236.2 1352.8 1236 1362.5 1232 1365.5 1236.8 1371.8 1247.2 1372.2 1256 1385.5 1255.2 1395.8 1248.8 1395.8 1242.5 1388 1232 1393.5 1236.8 1403.8 1248 1405.5 1232 1417.5 1232.2 1423.2 1241.5 1432 1258.5 1428 1264.8 1435.8 1282.5 1436 1287.8 1431.2 1283.8 1416.8 1260.8 1392.2 1275.2 1392.2 1289.5 1404 1300 1398.5 1300 1385.5 1288.2 1371.2 1288 1357.5 1294.5 1352 1296.8 1359.8 1303.8 1359.2 1304 1337.5 1285.5 1340 1280.2 1335.2 1280 1301.5 1291.2 1300.2 1297.5 1308 1307.8 1303.2 1307.8 1284.8 1303.2 1280.2 1292.8 1279.8 1292 1269.5 1304.8 1256.2 1315.2 1255.8 1324 1237.5 1315.2 1228.2 1305.5 1232;1297.5 1240 1307.8 1244.8 1307.2 1251.8 1296.2 1251.2;1454.5 1256 1446.5 1264 1421.5 1260 1420 1266.5 1429.5 1272 1450.5 1272 1456 1266.5;938.5 1256 932 1261.5 932.2 1287.2 941.5 1296 967.2 1295.8 972 1285.5 963.8 1264.8 955.2 1256.2;1634.5 1268 1620.2 1280.8 1620.2 1299.2 1639.8 1316.8 1640.2 1327.2 1655.8 1348.8 1652 1366.5 1659.8 1372.8 1660.2 1383.2 1672.8 1395.8 1687.2 1399.8 1696.8 1384.2 1707.2 1383.8 1712 1378.5 1716 1325.5 1708.2 1319.2 1708 1313.5 1716 1306.5 1715.8 1288.8 1678.5 1268 1668.8 1268.2 1658.5 1280 1652.8 1279.8 1643.2 1268.2;1645.5 1292 1653.5 1296 1690.5 1292 1695.8 1296.8 1696 1334.5 1700 1342.5 1692.2 1352.8 1691.8 1367.2 1683.2 1375.8 1672.2 1375.2 1672 1357.5 1676 1349.5 1668.2 1343.2 1663.8 1324.8 1656.2 1323.2 1655.8 1308.8 1644.2 1299.2;1118.5 1304 1112.2 1308.8 1111.2 1315.8 1104 1317.5 1104 1346.5 1115.2 1348.2 1115.8 1355.2 1096.2 1368.8 1095.8 1375.2 1080.2 1392.8 1079.8 1415.2 1045.5 1412 1036.2 1420.8 1036 1450.5 1032 1453.5 1031.8 1471.2 1024 1477.5 1023.8 1495.2 1018.5 1500 1000.8 1500.2 987.2 1511.8 976.8 1512.2 968 1533.5 968 1542.5 972 1545.5 972.2 1607.2 983.8 1607.2 984 1597.5 980 1593.5 986.5 1592 992.8 1603.8 999.2 1604.2 1011.8 1616.8 1000.2 1628.8 1000 1646.5 1011.8 1656.8 1008.2 1663.2 1019.8 1672.8 1020.2 1683.2 1035.8 1704.8 1036.2 1719.2 1055.8 1736.8 1056.2 1743.2 1064.8 1751.8 1071.2 1752.2 1089.5 1768 1099.2 1767.8 1111.8 1759.2 1112 1741.5 1100.8 1736.2 1096 1741.5 1099.8 1751.2 1089.5 1756 1079.2 1744.2 1069.5 1744 1064.2 1739.2 1064.8 1728.2 1087.8 1727.2 1084.2 1696.8 1091.8 1696.8 1092 1710.5 1100.8 1727.8 1128 1726.5 1123.2 1716.2 1109.5 1720 1104.2 1715.2 1107.8 1696.8 1099.2 1684.2 1088.2 1679.2 1087.2 1672.2 1074.5 1684 1064.2 1679.2 1064.2 1668.8 1075.8 1659.2 1075.8 1652.8 1056.2 1635.2 1055.8 1628.8 1047.2 1620.2 1028.2 1611.2 1028.2 1604.8 1036 1602.5 1028.2 1564.8 1039.2 1564.2 1040.8 1571.8 1047.2 1571.8 1052.2 1544.8 1062.5 1540 1068 1550.5 1060.2 1556.8 1060.2 1563.2 1072.8 1575.8 1087.2 1576.2 1092 1581.5 1092.2 1595.2 1100.8 1603.8 1123.8 1604.8 1120 1626.5 1124 1634.5 1112 1646.5 1127.8 1660.8 1120 1674.5 1123.8 1676.8 1124.2 1687.2 1131.8 1692.8 1132.2 1703.2 1142.5 1708 1162.5 1700 1168 1705.5 1156.2 1716.8 1156 1722.5 1171.8 1736.8 1171.8 1743.2 1145.5 1740 1137.5 1744 1128.8 1736.2 1124 1746.5 1131.8 1755.2 1116 1765.5 1116.2 1775.2 1124.8 1783.8 1159.2 1783.8 1163.8 1779.2 1164 1769.5 1152.2 1759.2 1152.2 1752.8 1179.2 1755.8 1184 1750.5 1185.5 1732 1195.2 1732.2 1207.8 1744.8 1207.8 1751.2 1196.2 1756.8 1196 1766.5 1209.5 1780 1235.2 1775.8 1241.5 1760 1283.2 1755.8 1295.8 1743.2 1291.2 1732.2 1287.2 1739.8 1278.5 1744 1237.5 1748 1220.2 1735.2 1220 1721.5 1242.5 1716 1252.8 1727.8 1263.2 1727.8 1279.8 1715.2 1276 1701.5 1285.5 1692 1291.2 1692.2 1300 1701.5 1299.8 1707.2 1284 1717.5 1293.5 1724 1318.5 1704 1327.8 1712.8 1328.8 1719.8 1349.5 1728 1357.5 1724 1370.5 1724 1373.5 1728 1419.2 1727.8 1420 1717.5 1412.2 1707.2 1411.8 1696.8 1403.2 1688.2 1389.5 1688 1384.2 1683.2 1388 1665.5 1383.2 1660.2 1368.8 1659.8 1366.5 1652 1348.8 1655.8 1342.5 1644 1331.2 1655.8 1324.2 1655.2 1320 1637.5 1332 1630.5 1326.5 1624 1300.2 1628.8 1300.8 1639.8 1306.5 1636 1316 1641.5 1312 1645.5 1315.8 1655.2 1307.2 1663.8 1300.8 1664.2 1287.2 1679.8 1272.8 1676.2 1263.2 1695.8 1256.2 1691.2 1260 1681.5 1256.2 1679.2 1256 1669.5 1264 1666.5 1260 1645.5 1264.8 1640.2 1279.8 1640.8 1279.8 1647.2 1272.8 1648.2 1272 1654.5 1279.2 1656.2 1284.8 1663.8 1295.8 1659.2 1288 1641.5 1295.8 1639.2 1296 1629.5 1300 1626.5 1299.8 1620.8 1292 1618.5 1296.8 1608.2 1339.2 1612.2 1340.2 1631.2 1349.5 1640 1359.2 1639.8 1367.8 1631.2 1360.2 1623.2 1360.8 1612.2 1379.8 1615.2 1380 1601.5 1375.2 1592.2 1345.5 1600 1328 1590.5 1328.2 1580.8 1336.8 1572.2 1350.5 1572 1355.8 1567.2 1356.2 1556.8 1371.8 1543.2 1371.8 1536.8 1366.5 1532 1358.5 1536 1352.8 1532.2 1351.8 1551.2 1326.5 1564 1297.5 1560 1286.5 1552 1282.5 1556 1273.5 1552 1262.5 1560 1228.8 1559.8 1232 1533.5 1220 1526.5 1228 1509.5 1223.8 1500.8 1216.8 1499.8 1208 1489.5 1213.5 1484 1222.5 1488 1239.2 1479.8 1244.2 1468.8 1251.8 1467.2 1251.8 1460.8 1243.2 1448.2 1229.5 1448 1231.2 1463.8 1208.8 1468.2 1198.5 1476 1188.2 1475.2 1208.8 1452.2 1220 1450.5 1218.5 1444 1184 1446.5 1188.8 1436.2 1210.5 1436 1220 1426.5 1219.8 1416.8 1208.8 1415.8 1196 1402.5 1196.2 1396.8 1204 1390.5 1199.8 1364.8 1185.5 1364 1182.5 1360 1173.5 1364 1168.2 1359.2 1176 1345.5 1168.2 1343.2 1163.2 1316.2 1156.8 1315.8 1150.5 1308;1121.5 1320 1131.2 1320.2 1137.5 1328 1150.5 1324 1155.8 1328.8 1155.8 1343.2 1147.2 1351.8 1140.8 1352.2 1139.2 1359.8 1124.8 1355.8 1127.8 1348.8 1116.2 1339.2 1116 1325.5;698.5 1348 692 1353.5 692.2 1387.2 697.5 1392 731.2 1395.8 744 1378.5 743.8 1352.8 738.5 1348;1153.5 1356 1163.2 1371.8 1144.2 1367.2 1144.2 1360.8;1358.5 1352 1344.2 1364.8 1339.8 1395.2 1324.2 1392.8 1327.8 1415.2 1316.8 1420.2 1308.2 1432.8 1308 1450.5 1315.8 1467.2 1305.5 1472 1303.2 1468.2 1281.5 1464 1276 1474.5 1284.8 1483.8 1315.2 1487.8 1328 1474.5 1324 1470.5 1324.2 1440.8 1339.8 1427.2 1344.8 1416.2 1350.5 1416 1344 1470.5 1352.8 1483.8 1359.2 1484.2 1367.8 1492.8 1368.2 1503.2 1380.8 1519.8 1403.2 1519.8 1421.5 1504 1471.8 1500.8 1467.2 1507.8 1452.8 1508.2 1448.2 1512.8 1447.8 1523.2 1428.8 1532.2 1423.2 1539.8 1418.5 1532 1380 1538.5 1396 1545.5 1395.8 1551.2 1388 1557.5 1384.2 1595.2 1394.5 1600 1400.8 1592.2 1404 1593.5 1403.8 1603.2 1392 1617.5 1392 1634.5 1396.8 1639.8 1412 1641.5 1407.8 1655.2 1402.5 1660 1396.8 1656.2 1392.2 1663.2 1397.5 1668 1431.2 1667.8 1431.8 1660.8 1424.2 1655.2 1420 1641.5 1426.5 1636 1435.8 1644.8 1444 1665.5 1444 1678.5 1435.2 1691.8 1420.8 1692.2 1420.2 1699.2 1429.5 1708 1471.8 1700.8 1471.8 1707.2 1460.2 1716.8 1460 1726.5 1475.8 1744.8 1476.2 1759.2 1487.8 1768.8 1484 1782.5 1488.2 1791.2 1493.5 1796 1511.2 1795.8 1520 1782.5 1516 1761.5 1522.5 1760 1559.8 1800.8 1564.8 1811.8 1582.5 1816 1592 1802.5 1588 1765.5 1595.8 1755.2 1596.8 1744.2 1607.2 1744.2 1623.8 1760.8 1624.2 1767.2 1638.5 1776 1656.8 1760.2 1683.2 1759.8 1695.8 1747.2 1696.2 1736.8 1704.8 1728.2 1723.2 1727.8 1728 1722.5 1723.2 1716.2 1700.8 1716.2 1692.2 1724.8 1695.8 1731.2 1679.2 1747.8 1648.8 1748.2 1638.5 1764 1619.2 1740.2 1602.5 1732 1592.8 1732.2 1576 1769.5 1576 1790.5 1580 1798.5 1574.5 1804 1564.2 1795.2 1559.8 1780.8 1548.8 1775.8 1543.8 1764.8 1524.2 1747.2 1523.2 1740.2 1505.5 1740 1500 1754.5 1508 1765.5 1508 1782.5 1502.5 1788 1496.2 1783.2 1496 1765.5 1484.2 1751.2 1483.8 1740.8 1476.2 1735.2 1476 1721.5 1495.8 1707.2 1500 1698.5 1496 1694.5 1496.2 1684.8 1512 1673.5 1506.5 1668 1498.5 1672 1485.5 1672 1481.5 1668 1468.2 1672.8 1467.2 1683.8 1452.8 1683.8 1456.8 1672.2 1468 1669.5 1452 1638.5 1452.2 1616.8 1457.5 1612 1461.5 1616 1469.5 1612 1479.2 1615.8 1484 1610.5 1480 1593.5 1483.8 1591.2 1484.2 1580.8 1489.5 1576 1507.2 1575.8 1519.8 1563.2 1516.8 1524.2 1527.8 1528.8 1528.8 1543.8 1538.5 1544 1544.8 1536.2 1560 1534.5 1551.2 1520.2 1544.2 1519.2 1544.2 1512.8 1563.2 1512.2 1572 1533.5 1560.2 1544.8 1566.5 1548 1579.8 1543.2 1592 1517.5 1568.2 1499.2 1567.8 1480.8 1552.2 1463.2 1551.8 1448.8 1544.2 1447.2 1552 1409.5 1542.5 1400 1528.8 1400.2 1520.2 1408.8 1524 1413.5 1524 1450.5 1520.2 1452.8 1515.2 1475.8 1494.5 1484 1484.8 1483.8 1479.2 1476.2 1473.5 1476 1466.5 1484 1417.5 1488 1399.2 1503.8 1388.8 1503.8 1384 1498.5 1383.8 1480.8 1360 1466.5 1364.2 1448.8 1376 1438.5 1368.2 1431.2 1368.2 1424.8 1406.5 1420 1413.5 1412 1423.2 1415.8 1431.8 1407.2 1432 1397.5 1410.5 1364 1400.8 1364.2 1390.5 1372 1360.8 1375.8 1356.2 1364.8 1372 1357.5 1367.2 1352.2;713.5 1360 722.5 1360 727.8 1364.8 728 1374.5 723.2 1379.8 709.5 1380 704.2 1375.2 704.2 1368.8;1173.5 1376 1186.5 1376 1191.8 1380.8 1176.2 1396.8 1176 1406.5 1184.8 1415.8 1191.8 1416.8 1192 1426.5 1168 1445.5 1172 1453.5 1172 1462.5 1168 1465.5 1172 1498.5 1164.2 1504.8 1164 1510.5 1172 1517.5 1168.2 1531.2 1175.2 1532.2 1176.2 1539.2 1184 1545.5 1183.8 1559.2 1178.5 1564 1168.8 1560.2 1168.2 1567.2 1172.8 1575.8 1183.2 1576.2 1184.2 1583.2 1196.8 1595.8 1207.2 1596.2 1212.8 1603.8 1226.5 1600 1228.8 1603.8 1239.2 1604.2 1245.5 1612 1262.5 1608 1268 1613.5 1267.2 1631.8 1260.8 1631.8 1255.2 1624.2 1232.8 1620.2 1219.2 1635.8 1208.2 1640.8 1207.2 1651.8 1193.5 1648 1190.5 1656 1176.8 1652.2 1178.5 1664 1168.8 1663.8 1164 1658.5 1168 1650.5 1164.2 1644.8 1179.8 1631.2 1180 1625.5 1160.2 1615.2 1164 1597.5 1160 1594.5 1159.8 1576.8 1151.2 1568.2 1137.5 1568 1120.8 1583.8 1116 1578.5 1115.8 1564.8 1107.2 1556.2 1093.5 1556 1088.2 1551.2 1088 1537.5 1091.8 1532.8 1087.2 1528.2 1076.8 1527.8 1067.2 1516.2 1060 1514.5 1064.8 1508.2 1074.5 1512 1094.5 1500 1104.2 1527.2 1111.2 1527.8 1112.8 1520.2 1131.2 1515.8 1155.8 1495.2 1151.2 1484.2 1144.2 1487.2 1143.8 1472.8 1136.8 1472.2 1123.2 1483.8 1113.5 1484 1110.5 1488 1096.8 1484.2 1087.2 1495.8 1081.5 1496 1072.2 1487.2 1076 1473.5 1069.5 1468 1060 1477.5 1063.2 1491.8 1048.8 1488.2 1044 1493.5 1046.5 1500 1036.8 1499.8 1032 1494.5 1047.8 1479.2 1048.8 1460.2 1075.8 1459.2 1076.2 1448.8 1083.8 1443.2 1084.2 1432.8 1089.5 1428 1095.8 1432.8 1096 1438.5 1084.2 1448.8 1088.8 1455.8 1106.5 1448 1108 1462.5 1112.8 1467.8 1143.2 1463.8 1148 1458.5 1147.8 1448.8 1136.2 1443.2 1139.8 1428.8 1128 1422.5 1132.2 1408.8 1144 1398.5 1136.2 1380.8 1143.2 1380.2 1152.8 1391.8 1162.5 1392;1397.5 1380 1407.2 1380.2 1415.8 1388.8 1415.2 1407.8 1393.5 1404 1390.5 1408 1356.2 1411.2 1356 1393.5 1360.8 1388.2 1370.5 1392 1376.8 1384.2 1394.5 1384;1105.5 1384 1111.8 1384.8 1116.8 1395.8 1122.5 1392 1128 1398.5 1115.2 1411.8 1101.5 1416 1092.2 1407.2 1092 1397.5 1103.2 1391.8;866.5 1408 860.8 1415.8 875.8 1415.2 875.2 1408.2;1057.5 1424 1068 1429.5 1067.8 1439.2 1062.5 1444 1052 1442.5 1052 1429.5;1158.5 1424 1156.2 1431.2 1167.2 1435.8 1167.8 1428.8;1252 1469.5 1260.8 1483.8 1267.8 1483.2 1267.8 1476.8 1259.2 1468.2;1529.5 1480 1535.8 1484.8 1536 1498.5 1527.2 1507.8 1520.8 1507.8 1507.2 1496.2 1496.2 1495.2 1497.5 1492 1515.2 1491.8;937.5 1508 940 1522.5 933.5 1524 932 1513.5;1201.5 1508 1208 1513.5 1204 1526.5 1212 1545.5 1208 1553.5 1212 1561.5 1210.5 1580 1200.2 1579.2 1200 1565.5 1196 1562.5 1200 1554.5 1196 1533.5 1199.8 1528.8 1188.8 1527.8 1184 1518.5 1188.8 1512.2 1198.5 1512;1481.5 1508 1491.8 1512.8 1496.8 1523.8 1507.2 1520.2 1508 1526.5 1496.2 1544.8 1500 1554.5 1495.8 1563.2 1486.5 1568 1476.2 1564.8 1472 1573.5 1475.8 1587.2 1467.8 1603.2 1461.5 1604 1463.8 1596.8 1459.2 1588.2 1448.2 1583.2 1447.8 1572.8 1437.5 1576 1432.2 1571.2 1432 1553.5 1440.8 1544.2 1446.5 1544 1448.8 1559.8 1471.2 1559.8 1468.2 1548.8 1483.2 1547.8 1484 1537.5 1479.2 1524.2 1472.2 1524.8 1474.5 1536 1464.8 1535.8 1460 1525.5 1464.8 1516.2 1474.5 1520 1483.2 1515.8;1005.5 1516 1013.5 1520 1036 1517.5 1035.8 1535.2 1031.2 1539.8 1020.8 1540.2 1012 1549.5 1012.2 1555.2 1020 1561.5 1018.5 1572 996.8 1567.8 988.2 1559.2 988 1549.5 984 1546.5 984.8 1536.2 1002.5 1536 1007.8 1531.2 1000 1522.5;929.5 1536 935.8 1536.8 936.2 1547.2 947.8 1556.8 947.2 1571.8 940.8 1571.8 939.8 1560.8 932.8 1559.8 927.2 1552.2 909.5 1556 904.2 1551.2 912.8 1540.2 926.5 1540;1286.5 1532 1284.2 1543.2 1295.2 1543.8 1295.8 1532.8;1405.5 1564 1407.8 1583.2 1396.8 1583.8 1396.2 1572.8;1273.5 1568 1285.5 1576 1307.2 1576.2 1311.8 1587.2 1306.5 1592 1298.5 1588 1276.8 1587.8 1268 1578.5;1366.5 1564 1360.2 1571.2 1372.8 1583.8 1379.2 1583.8 1379.8 1568.8;1005.5 1576 1023.8 1584.8 1019.2 1595.8 1012.8 1595.8 1000.2 1583.2;1237.5 1576 1247.2 1576.2 1255.8 1587.2 1250.5 1592 1236.8 1591.8 1232 1581.5;1133.5 1584 1143.2 1584.2 1144.2 1591.2 1151.8 1596.8 1147.2 1607.8 1136.2 1599.2;1433.5 1604 1440 1609.5 1438.5 1624 1428 1618.5 1428.2 1608.8;1082.5 1612 1068.2 1624.8 1068.8 1635.8 1075.8 1635.2 1076.8 1624.2 1090.5 1624 1095.8 1619.2 1091.2 1612.2;874.5 1620 872.2 1627.2 879.8 1632.8 880.8 1639.8 887.2 1639.8 887.8 1624.8;1141.5 1624 1151.2 1624.2 1164 1637.5 1146.5 1652 1140 1646.5 1144 1638.5;1021.5 1632 1027.2 1632.2 1035.8 1644.8 1031.2 1655.8 1027.2 1648.2 1016.2 1643.2;937.5 1636 943.8 1636.8 943.2 1647.8 932.2 1643.2;1237.5 1640 1248 1645.5 1248 1658.5 1244 1661.5 1248 1694.5 1242.5 1700 1232.8 1699.8 1228 1694.5 1236 1678.5 1232 1661.5 1236 1658.5;1494.5 1648 1492.2 1659.2 1499.2 1659.8 1499.8 1648.8;1041.5 1664 1048 1665.5 1048 1678.5 1042.5 1684 1036 1678.5 1036.2 1668.8;1213.5 1668 1219.8 1671.2 1204.8 1687.8 1200.2 1676.8;1149.5 1672 1163.2 1676.2 1163.8 1683.2 1152.8 1687.8 1148 1682.5;1349.5 1672 1355.8 1672.8 1360.8 1683.8 1371.2 1680.2 1371.8 1687.2 1366.5 1692 1356.8 1691.8 1348.2 1683.2;977.5 1684 987.2 1684.2 995.8 1695.2 988.8 1699.8 983.2 1692.2 976.2 1691.2;1049.5 1696 1063.8 1704.8 1068 1714.5 1063.2 1719.8 1052.2 1711.2;1181.5 1696 1187.2 1696.2 1193.5 1704 1218.5 1700 1224 1706.5 1206.5 1716 1193.5 1716 1176.2 1707.2;1381.5 1700 1390.5 1700 1395.8 1704.8 1396 1714.5 1391.2 1719.8 1380.8 1719.8 1372.2 1711.2;1333.5 1704 1351.2 1704.2 1351.8 1711.2 1332.8 1711.8;922.5 1732 916.2 1743.2 921.5 1748 925.5 1744 935.8 1744.8 932 1762.5 944 1777.5 943.8 1783.2 936 1789.5 936 1806.5 947.8 1816.8 948 1842.5 939.2 1855.8 921.5 1852 898.5 1868 884 1854.5 884 1809.5 880 1801.5 884 1798.5 887.8 1768.8 878.5 1760 844.8 1759.8 840 1749.5 851.8 1743.2 851.2 1736.2 828.2 1744.8 828.2 1759.2 848.8 1779.8 861.5 1768 871.2 1768.2 879.8 1776.8 872 1785.5 872 1814.5 876 1817.5 872.2 1855.2 893.5 1876 911.2 1875.8 921.5 1864 930.5 1864 933.5 1868 942.5 1864 952.8 1879.8 974.5 1880 981.5 1888 999.2 1887.8 1007.2 1868.2 1020 1889.5 1020.2 1915.2 1039.8 1932.8 1040 1942.5 1044 1945.5 1040 1954.5 1047.2 1959.8 1056 1945.5 1048.2 1939.2 1047.8 1924.8 1028.2 1911.2 1032 1889.5 1024.2 1883.2 1015.8 1860.8 1007.2 1852.2 992.8 1852.2 988 1857.5 992 1874.5 986.5 1880 975.2 1868.2 965.5 1868 961.5 1872 956.2 1867.2 984 1834.5 984 1825.5 980 1822.5 983.8 1792.8 975.2 1784.2 964.8 1783.8 956 1770.5 961.5 1760 968.8 1767.8 975.2 1767.8 976 1757.5 947.2 1736.2;1026.5 1736 1008.2 1748.8 1012 1778.5 1004.2 1795.2 1028.8 1815.8 1047.2 1815.8 1052 1802.5 1052 1781.5 1036.2 1768.8 1050.5 1760 1064 1773.5 1063.8 1807.2 1055.2 1815.8 1048.2 1816.8 1048 1826.5 1043.2 1831.8 1028.2 1832.8 1028 1842.5 1032.8 1847.8 1043.2 1848.2 1056.8 1859.8 1074.5 1860 1089.5 1868 1142.5 1864 1157.5 1856 1166.5 1856 1171.8 1860.8 1154.5 1880 1081.5 1876 1078.5 1872 1069.5 1872 1066.5 1876 1053.5 1876 1049.5 1872 1044.2 1876.8 1044.2 1899.2 1063.8 1916.8 1064.2 1927.2 1088.8 1951.8 1107.2 1959.8 1107.8 1948.8 1088.2 1939.2 1087.8 1932.8 1076.2 1923.2 1075.8 1912.8 1056.2 1895.2 1056.2 1888.8 1061.5 1884 1086.5 1884 1089.5 1888 1126.5 1884 1136.8 1891.8 1150.5 1892 1152.8 1888.2 1163.2 1887.8 1183.8 1867.2 1183.8 1852.8 1178.5 1848 1153.5 1848 1138.5 1856 1097.5 1860 1082.5 1852 1060.8 1851.8 1052 1837.5 1075.8 1811.2 1076 1773.5 1055.2 1752.2 1036.8 1752.2 1028.2 1764.8 1028 1778.5 1043.8 1788.8 1043.8 1799.2 1038.5 1804 1020.8 1799.8 1016 1794.5 1020 1786.5 1020 1757.5 1032 1746.5;1738.5 1736 1732.2 1743.2 1760.8 1771.8 1776.8 1779.8 1827.2 1780.2 1835.8 1788.8 1836 1806.5 1844.8 1815.8 1878.5 1820 1884.8 1812.2 1891.2 1812.2 1912.8 1839.8 1939.2 1844.2 1953.5 1856 1982.5 1856 1984.8 1852.2 2002.5 1852 2007.8 1847.2 2002.5 1840 1953.5 1844 1939.2 1832.2 1920.8 1831.8 1894.5 1800 1881.5 1800 1871.2 1807.8 1860.8 1807.8 1867.2 1788.2 1856.8 1788.2 1851.2 1799.8 1844.8 1799.8 1843.8 1780.8 1835.2 1772.2 1826.5 1768 1785.5 1772 1783.2 1768.2 1772.8 1767.8;1221.5 1756 1228 1761.5 1223.2 1767.8 1208.2 1767.2 1208.8 1760.2 1218.5 1760;1133.5 1764 1143.2 1764.2 1147.8 1775.2 1132.8 1775.8 1128 1769.5;953.5 1792 971.2 1796.2 976 1801.5 972 1809.5 972 1838.5 966.5 1844 960 1842.5 960 1821.5 952 1802.5";
      // ---- end of roads

      public var mapSource:String = "not set up";  // which map picture loaded
      public var iconSource:String = "loading";    // whether the Pip-Boy's markers loaded (read by Papyrus)
      // Read by Papyrus as numbers (seen in game 2026-11-14: strings made here at run
      // time read back as None). mapState bits: 1 set up, 16 texture load started,
      // 32 loaded, 64 it gave a bitmap (fills), 128 load failed, 512 shown as it is.
      public var mapState:int = 0;
      public var mapPicW:int = 0;      // the picture's width
      public var mapBad:int = 0;       // outline points that were not numbers (left out)
      public var mapRegions:int = -1;  // coloured regions drawn from the provinces
      private var mapMode:Boolean = false;
      private var mapView:Sprite;     // the view; its children draw in view space
      private var mapPicHolder:Sprite; // the picture shown as it is (no bitmap to fill with)
      private var mapPic:DisplayObject;
      private var mapBase:Shape;      // the picture as a fill, or flat land (HUD tint)
      private var mapFills:Sprite;    // the ground's colours, a shape per side (own colours)
      private var mapProv:Shape;      // the ground's borders
      private var mapWater:Shape;     // the water again over the colours (HUD tint)
      private var mapShore:Shape;     // the shore line (flat map only)
      private var mapLines:Shape;     // armies' and convoys' roads, the picked sector
      private var mapIcons:Sprite;    // markers and labels
      private var mapKey:Sprite;      // the key of factions
      private var mapTip:TextField;
      private var mapCross:Shape;
      private var mapBmp:BitmapData;
      private var mapScale:Number = 0.55;  // opens round the player
      private var offX:Number = 0;         // the texture's corner, in view pixels
      private var offY:Number = 0;
      private var mapDirty:Boolean = false;
      private var mapLoader:Loader;
      private var iconDomain:ApplicationDomain;
      private var iconLoader:Loader;
      private var water:Array;                            // [{p: flat texture xy, b: box}], the set in use
      private var waterFine:Array;                        // close zoom
      private var waterLight:Array;                       // the whole map
      // the roads, traced from the Pip-Boy map texture (tools/map/worldmap.py)
      private var roadsMajor:Array;
      private var roadsMinor:Array;
      // every road on the map in runs by what is there (seen 2026-11-15: the network's few
      // roads were drawn as straight lines): {p, b, s: 0 plain, 1 ours, 2..4 dangerous, major}
      private var roadRuns:Array = [];
      private var roadsColoured:Boolean = false;  // some road has a side's or a danger's colour
      private var dangerCells:Array = [];  // MapDanger: 0 quiet, 1..3 dangerous, per province cell
      private var dangerKey:String = "";
      private var mapRoads:Shape;
      // the land's shading, traced from the Pip-Boy map texture: open high ground lighter,
      // the ground stepping down to the water darker (as the Pip-Boy shows it)
      private var groundLight:Array;
      private var groundDark:Array;
      private var mapGroundLight:Shape;
      private var mapGroundDark:Shape;
      private static const GROUND_LIGHT_ALPHA:Number = 0.13;
      private static const GROUND_DARK_ALPHA:Number = 0.24;
      private static const ROADS_MINOR_FROM:Number = 0.3;  // zoom the small roads show from
      private var layers:Array = [[], [], [], [], []];  // parsed MapData lines
      private var marks:Array = [];                       // {layer, index, tx, ty, clip, label}
      private var selected:String = "";
      private var playerX:Number = 0;
      private var playerY:Number = 0;
      private var dragFrom:Point;
      private var dragged:Boolean = false;
      private var pulse:Array = [];
      // provinces
      private var provKey:String = "";
      private var provSide:int = 0;
      private var provMin:Point = new Point();
      private var provMax:Point = new Point();
      private var provLab:Array = [];    // faction index per cell, -1 nobody
      private var provInfl:Array = [];   // nobody's cells: whose influence (faction index), -1 none
      private var lineRoads:Array = [];  // MapLines: roads by safety {a, b (texture points), s}
      private var lineArrows:Array = []; // march arrows {colour, men, p (texture points)}
      private var lineRings:Array = [];  // watch rings {c (texture point), r (texture units)}
      private var linesKey:String = "";
      private var keyOpen:Boolean = true;   // the key of factions: open, or shut to a tab
      private var keyDrawn:String = "";     // what it shows now (drawn again only on a change)
      private var viewedSite:int = -1;      // locally viewed MapSites index across async redraws
      private var viewedSiteName:String = "";
      private var lastSummary:String = "";
      private var provItem:Array = [];   // sector (MapData(0) index) per cell, -1 none
      private var factions:Array = [];
      private var regions:Array = [];    // {colour, cycles: [{p, b}]}
      private var borders:Array = [];    // {p, b, kind (0 inner, 1 outline, 2 front), colour, closed}
      private var selBorders:Array = []; // the picked sector's outline
      private var provSite:Array = [];   // the place (MapSites index) per cell, -1 none
      // The change since the player last looked, played back (2026-11-22): the ground that
      // changed hands glows in its new colour, cell by cell outward from where it came
      // from, so the front is seen to move (the game stands still while this is open).
      private var provBefore:Array = null;  // MapProvincesBefore rows, once
      private var changeCells:Array = [];   // {c colour, d steps from the source, x0 y0 x1 y1 texture box}
      private var changeStart:int = 0;
      private var changeEnd:int = 0;
      private var changeStep:Number = 45;
      private var mapChange:Shape;
      private static const CHANGE_STEP:Number = 45;  // ms a cell further out
      private static const CHANGE_DUR:int = 650;     // ms each cell glows
      private static const CHANGE_MAX:int = 2800;    // the whole playback at most
      private static const CHANGE_CELLS:int = 3000;  // more than this changed (another save loaded): no playback
      // the game's places (MapSites): their icons and names, built again only when they change
      private var mapLayer:Sprite;
      private var mapSiteIcons:Sprite;
      private var siteKey:String = "";
      private var marksKey:String = "";  // what the markers were last drawn from
      // timings for DPLC.log (numbers: strings made here read back as None in Papyrus)
      public var mapShowMs:int = 0;      // the last ShowMap, all of it
      public var mapMarksMs:int = 0;     // its marker part (0 when skipped)
      public var mapRedrawMs:int = 0;    // the last full drawing
      public var mapLightMs:int = 0;     // the slowest light drawing while dragged
      private var sites:Array = [];      // parsed MapSites lines
      private var siteMarks:Array = [];  // as marks
      // the view the layer was last drawn for (the layer is moved from it until redrawn)
      private var drawnX:Number = 0;
      private var drawnY:Number = 0;
      private var drawnS:Number = 0;
      private var viewMovedAt:int = -100000;
      private static const SETTLE:int = 200;  // ms without moving before the map is drawn in full
      private static const LOW_EVERY:int = 40; // ms between light drawings while it is dragged
      private var lowDrawnAt:int = 0;
      private var lowDetail:Boolean = false;
      private static const SITE_NAMES_FROM:Number = 0.6;  // zoom the place names show from
      private static const SITE_BORDERS_FROM:Number = 0.4; // zoom the lines between places show from
      // the Pip-Boy map's marker classes by marker type (its MapHolder.MarkerTypesA)
      private static const MARKER_TYPES:Array = ["CaveMarker", "CityMarker", "DiamondCityMarker", "EncampmentMarker", "FactoryMarker",
         "MonumentMarker", "MetroMarker", "MilitaryBaseMarker", "LandmarkMarker", "OfficeMarker", "TownRuinsMarker", "UrbanRuinsMarker",
         "SancHillsMarker", "SettlementMarker", "SewerMarker", "VaultMarker", "AirfieldMarker", "BunkerHillMarker", "CamperMarker",
         "CarMarker", "ChurchMarker", "CountryClubMarker", "CustomHouseMarker", "DriveInMarker", "ElevatedHighwayMarker",
         "FaneuilHallMarker", "FarmMarker", "FillingStationMarker", "ForestedMarker", "GoodneighborMarker", "GraveyardMarker",
         "HospitalMarker", "IndustrialDomeMarker", "IndustrialStacksMarker", "InstituteMarker", "IrishPrideMarker", "JunkyardMarker",
         "ObservatoryMarker", "PierMarker", "PondLakeMarker", "QuarryMarker", "RadioactiveAreaMarker", "RadioTowerMarker",
         "SalemMarker", "SchoolMarker", "ShipwreckMarker", "SubmarineMarker", "SwanPondMarker", "SynthHeadMarker", "TownMarker",
         "BoSMarker", "BrownstoneMarker", "BunkerMarker", "CastleMarker", "SkyscraperMarker", "LibertaliaMarker", "LowRiseMarker",
         "MinutemenMarker", "PoliceStationMarker", "PrydwenMarker", "RailroadFactionMarker", "RailroadMarker",
         "SatelliteMarker", "SentinelMarker", "USSConstitutionMarker", "MechanistMarker", "RaiderSettlementMarker",
         "VassalSettlementMarker", "PotentialVassalSettlementMarker", "BottlingPlantMarker", "GalacticMarker", "HubMarker",
         "KiddieKingdomMarker", "MonorailMarker", "RidesMarker", "SafariMarker", "WildWestMarker", "POIMarker",
         "DisciplesMarker", "OperatorsMarker", "PackMarker"];

      private function MapSetup() : void
      {
         this.mapView = new Sprite();
         this.mapView.x = MAP_X;
         this.mapView.y = MAP_Y;
         var back:Shape = new Shape();
         back.graphics.beginFill(0, 0);  // only to catch the mouse (the map fills the view)
         back.graphics.drawRect(0, 0, MAP_W, MAP_H);
         back.graphics.endFill();
         this.mapView.addChild(back);
         this.mapBase = new Shape();
         this.mapFills = new Sprite();
         this.mapFills.mouseEnabled = false;
         this.mapFills.mouseChildren = false;
         this.mapProv = new Shape();
         this.mapWater = new Shape();
         this.mapLines = new Shape();
         this.mapIcons = new Sprite();
         this.mapKey = new Sprite();
         this.mapKey.mouseEnabled = true;
         this.mapKey.mouseChildren = false;
         this.mapKey.buttonMode = true;
         this.mapCross = new Shape();
         this.mapCross.graphics.lineStyle(1, 0xFFFFFF, 0.8);
         this.mapCross.graphics.moveTo(MAP_W / 2 - 10, MAP_H / 2);
         this.mapCross.graphics.lineTo(MAP_W / 2 + 10, MAP_H / 2);
         this.mapCross.graphics.moveTo(MAP_W / 2, MAP_H / 2 - 10);
         this.mapCross.graphics.lineTo(MAP_W / 2, MAP_H / 2 + 10);
         this.mapCross.visible = false;
         this.mapTip = this.Shrinks(this.MakeText(0, 0, 300, 26, false, 16));
         this.mapTip.visible = false;
         this.mapPicHolder = new Sprite();
         this.mapPicHolder.mouseEnabled = false;
         this.mapPicHolder.mouseChildren = false;
         // everything drawn for the view, moved and scaled as one while the map is
         // dragged or zoomed, and drawn again once it settles
         this.mapLayer = new Sprite();
         this.mapView.addChild(this.mapLayer);
         this.mapLayer.addChild(this.mapPicHolder);
         this.mapLayer.addChild(this.mapBase);
         this.mapLayer.addChild(this.mapFills);
         this.mapGroundLight = new Shape();
         this.mapGroundDark = new Shape();
         this.mapLayer.addChild(this.mapGroundLight);
         this.mapLayer.addChild(this.mapGroundDark);
         this.mapChange = new Shape();
         this.mapLayer.addChild(this.mapChange);
         this.mapLayer.addChild(this.mapProv);
         this.mapLayer.addChild(this.mapWater);
         this.mapShore = new Shape();
         this.mapLayer.addChild(this.mapShore);
         this.mapRoads = new Shape();
         this.mapLayer.addChild(this.mapRoads);
         this.mapLayer.addChild(this.mapLines);
         this.mapSiteIcons = new Sprite();
         this.mapLayer.addChild(this.mapSiteIcons);
         this.mapLayer.addChild(this.mapIcons);
         this.mapView.scrollRect = new Rectangle(0, 0, MAP_W, MAP_H);  // where the game honours it
         this.mapView.addChild(this.mapCross);
         this.mapView.addChild(this.mapTip);
         this.mapView.visible = false;
         this.addChild(this.mapView);
         // over the map, beside it on the stage and not in it: a click on the key never
         // reaches the ground under it
         this.addChild(this.mapKey);
         this.mapKey.visible = false;
         var me:Workshop_CaravanMenu = this;
         this.mapKey.addEventListener(MouseEvent.CLICK, function(e:MouseEvent):void { me.ToggleKey(); });
         this.mapKey.addEventListener(MouseEvent.MOUSE_WHEEL, function(e:MouseEvent):void { me.ZoomAt(e.delta > 0 ? 1.25 : 0.8, me.mapView.mouseX, me.mapView.mouseY); });
         this.mapView.addEventListener(MouseEvent.MOUSE_DOWN, function(e:MouseEvent):void { me.dragFrom = new Point(e.stageX, e.stageY); me.dragged = false; });
         this.mapView.addEventListener(MouseEvent.MOUSE_MOVE, function(e:MouseEvent):void { me.OnMapDrag(e); });
         this.mapView.addEventListener(MouseEvent.MOUSE_UP, function(e:MouseEvent):void { me.OnMapUp(e); });
         this.mapView.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.dragFrom = null; me.mapTip.visible = false; });
         this.mapView.addEventListener(MouseEvent.MOUSE_WHEEL, function(e:MouseEvent):void { me.ZoomAt(e.delta > 0 ? 1.25 : 0.8, me.mapView.mouseX, me.mapView.mouseY); });
         this.addEventListener(Event.ENTER_FRAME, this.OnMapFrame);
         this.ApplyTint();
         this.ParseWater();
         this.LoadPicture();
         this.LoadIcons();
      }

      // The picture: the Pip-Boy's own map texture, loaded from the game's archive by
      // path, as the main menu loads its banners (img://Textures\Interface\...). Seen in
      // game 2026-11-14: "img://WorldMap" is only there while the Pip-Boy is open, a
      // packaged DDS loaded by file name failed, and a bitmap put into this SWF came out
      // empty. Without the picture the land and water are flat shapes (the outlines).
      // Seen in game 2026-11-14: the img:// texture path gave an IO error (img:// seems to
      // serve only the textures the game names, as LocalMap and WorldMap). The file is in
      // the game's archive at Textures\Interface\Pip-Boy\WorldMap_d.DDS, so plain paths
      // are tried after it, one by one; mapTry says which one was tried last.
      private static const PICTURE_PATHS:Array = ["img://Textures\\Interface\\Pip-Boy\\WorldMap_d.dds",
         "../Textures/Interface/Pip-Boy/WorldMap_d.dds", "Textures/Interface/Pip-Boy/WorldMap_d.dds",
         "img://Interface/Pip-Boy/WorldMap_d.dds"];
      public var mapTry:int = 0;

      private function LoadPicture() : void
      {
         this.mapState |= 1;
         if (this.mapTry >= PICTURE_PATHS.length)
         {
            return;
         }
         var url:String = PICTURE_PATHS[this.mapTry];
         this.mapLoader = new Loader();
         var me:Workshop_CaravanMenu = this;
         this.mapLoader.contentLoaderInfo.addEventListener(Event.COMPLETE, function(e:Event):void {
            me.mapState |= 32;
            var content:DisplayObject = me.mapLoader.content;
            var pic:Bitmap = content as Bitmap;
            if (pic != null && pic.bitmapData != null && pic.bitmapData.width >= 16)
            {
               me.mapState |= 64;
               me.mapBmp = pic.bitmapData;
               me.mapPicW = me.mapBmp.width;
               me.mapSource = "texture";
            }
            else if (content != null && content.width >= 16)
            {
               // a picture to show, but no bitmap to fill shapes with: shown as it is,
               // the view cut by its scroll rectangle
               me.mapState |= 512;
               me.mapPicW = int(content.width);
               me.mapPic = me.mapLoader;
               me.mapPicHolder.addChild(me.mapLoader);
               me.mapView.scrollRect = new Rectangle(0, 0, MAP_W, MAP_H);
               me.mapSource = "texture (shown as it is)";
            }
            else
            {
               me.NextPicture();  // loaded, but nothing to show
            }
            me.mapDirty = true;
         });
         this.mapLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, function(e:Event):void { me.mapState |= 128; me.NextPicture(); });
         try
         {
            this.mapState |= 16;
            this.mapLoader.load(new URLRequest(url), new LoaderContext(false, ApplicationDomain.currentDomain));
         }
         catch (err:Error)
         {
            this.mapState |= 128;
            this.NextPicture();
         }
      }

      private function NextPicture() : void
      {
         if (this.mapPicW <= 0 && this.mapTry + 1 < PICTURE_PATHS.length)
         {
            this.mapTry++;
            this.LoadPicture();
         }
      }

      // The Pip-Boy's map page, for its marker clips (a child domain: its shared
      // classes are ours already).
      private function LoadIcons() : void
      {
         this.iconLoader = new Loader();
         var me:Workshop_CaravanMenu = this;
         this.iconLoader.contentLoaderInfo.addEventListener(Event.INIT, function(e:Event):void {
            me.iconDomain = me.iconLoader.contentLoaderInfo.applicationDomain;
            me.iconSource = "Pipboy_MapPage.swf";
            if (me.mapMode)
            {
               me.BuildSites(null);  // again, now with the icons
               me.DrawMarks();
            }
            if (me.planMode)
            {
               me.BuildPlanIcons();  // the plan's items with the Pip-Boy's icons
               me.planDirty = true;
            }
         });
         this.iconLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, function(e:Event):void { me.iconSource = "none"; });
         try
         {
            this.iconLoader.load(new URLRequest("Pipboy_MapPage.swf"), new LoaderContext(false, new ApplicationDomain(ApplicationDomain.currentDomain)));
         }
         catch (err:Error)
         {
            this.iconSource = "none";
         }
      }

      private function ParseWater() : void
      {
         this.waterFine = Outlines(WATER);
         this.waterLight = Outlines(WATER_LIGHT);
         this.water = this.waterLight;
         this.roadsMajor = Outlines(ROADS);  // lines, not outlines: drawn open
         this.roadsMinor = Outlines(ROADS_MINOR);
         this.groundLight = Outlines(TERRAIN_LIGHT);
         this.groundDark = Outlines(TERRAIN_DARK);
      }

      private static function Outlines(param1:String) : Array
      {
         var out:Array = [];
         if (param1 == "")
         {
            return out;
         }
         var polys:Array = param1.split(";");
         var i:int = 0;
         while (i < polys.length)
         {
            var nums:Array = String(polys[i]).split(" ");
            var p:Array = new Array(nums.length);
            var k:int = 0;
            while (k < nums.length)
            {
               p[k] = Number(nums[k]);
               k++;
            }
            out.push({"p": p, "b": Box(p)});
            i++;
         }
         return out;
      }

      private function SetMapMode(param1:Boolean) : void
      {
         if (this.mapView == null)
         {
            this.MapSetup();
         }
         this.planMode = false;  // any page shown goes over the plan (ShowPlan turns it on again)
         if (this.planInside && !this.keepInside)
         {
            this.CloseInside();  // the room's 3D goes with the plan
         }
         if (this.planView != null)
         {
            this.planView.visible = false;
            this.planTip.visible = false;
         }
         this.mapMode = param1;
         if (param1)
         {
            this.PlaceInfo(false, true);  // the card back in its column beside the map
         }
         this.mapView.visible = param1;
         this.mapKey.visible = param1;
         if (!param1)
         {
            this.viewedSite = -1;
            this.viewedSiteName = "";
         }
         else if (stage != null)
         {
            stage.focus = this;
         }
         var i:int = 0;
         while (i < 3)
         {
            if (param1)
            {
               (this.lists[i] as BSScrollingList).visible = false;
               (this.heads[i] as TextField).visible = false;
            }
            i++;
         }
      }

      public function ShowMap(param1:String, param2:String, param3:Array, param4:Array, param5:Array, param6:Array, param7:Array, param8:Array, param9:Number, param10:Number, param11:String, param12:Array = null, param13:Array = null, param14:Array = null, param15:Array = null, param16:Array = null) : void
      {
         this.shownOnce = true;
         var showAt:int = getTimer();
         var first:Boolean = !this.mapMode;
         this.SetMapMode(true);
         this.SetTitle(param1);
         var raw:Array = [param3, param4, param5, param6, param7];
         var l:int = 0;
         while (l < 5)
         {
            var rows:Array = [];
            var k:int = 0;
            while (raw[l] != null && k < raw[l].length)
            {
               var row:Array = Str(raw[l][k]).split("|");
               if (l == 3 && row.length > 7)
               {
                  row[7] = this.WorldLine(String(row[7]));
               }
               rows.push(row);
               k++;
            }
            this.layers[l] = rows;
            l++;
         }
         this.playerX = param9;
         this.playerY = param10;
         var sel:String = param11 == null ? "" : param11;
         this.provBefore = param16;  // the ground as last seen (once): its change is played back
         var newGround:Boolean = this.ParseProvinces(param12);
         if (this.ParseDanger(param15) || newGround)
         {
            this.BuildRoadRuns();
         }
         if (newGround || sel != this.selected)
         {
            this.selected = sel;
            this.clearOrder = null;  // the picked icon ranks first (ClearIcons)
            this.BuildSelection();
         }
         if (first)
         {
            this.viewedSite = -1;
            this.viewedSiteName = "";
            this.MapCentre();
         }
         var sitesBefore:String = this.siteKey;
         this.BuildSites(param13);
         this.ParseLines(param14);
         if (sel != "")
         {
            if (sel.indexOf("5:") == 0)
            {
               this.viewedSite = int(sel.substr(2));
               this.viewedSiteName = this.viewedSite >= 0 && this.viewedSite < this.sites.length ? String(this.sites[this.viewedSite][0]) : "";
               this.RenderSiteCard(this.viewedSite);
            }
            else
            {
               this.viewedSite = -1;
               this.viewedSiteName = "";
               this.FillInfo(param2 == null ? "" : param2);
            }
         }
         else
         {
            this.lastSummary = param2 == null ? "" : param2;
            if (this.viewedSite >= 0)
            {
               if (this.viewedSite >= this.sites.length || (this.viewedSiteName != "" && this.viewedSiteName != "?" && String(this.sites[this.viewedSite][0]) != this.viewedSiteName))
               {
                  this.viewedSite = this.FindSiteByName(this.viewedSiteName);
               }
               if (this.viewedSite >= 0 && this.viewedSite < this.sites.length)
               {
                  this.RenderSiteCard(this.viewedSite);
               }
               else
               {
                  this.viewedSite = -1;
                  this.viewedSiteName = "";
                  this.FillInfo(this.lastSummary);
               }
            }
            else
            {
               this.FillInfo(this.lastSummary);
            }
         }
         // the markers again only when something on them changed (seen 2026-11-15: every
         // click rebuilt some 300 icons and names, and the map stuttered)
         var mk:String = this.selected + "|" + this.playerX + "|" + this.playerY + "|" + this.siteKey.length + "|" + (sitesBefore == this.siteKey);
         l = 0;
         while (l < 5)
         {
            mk += "#" + (raw[l] == null ? "" : raw[l].join("\n"));
            l++;
         }
         var marksAt:int = getTimer();
         this.mapMarksMs = 0;
         if (mk != this.marksKey || this.marks.length == 0)
         {
            this.marksKey = mk;
            this.DrawMarks();
            this.mapMarksMs = getTimer() - marksAt;
         }
         this.Redraw();  // draws the key too (the sides in view)
         this.DrawFrames();
         this.SetButtons(param8);
         this.mapShowMs = getTimer() - showAt;
      }

      // ---- coordinates

      private function W2T(param1:Number, param2:Number) : Point
      {
         var nx:Number = (param1 - NW_X) / WORLD_W;
         var ny:Number = (NW_Y - param2) / WORLD_W;
         return new Point(TEX * (GUT_L + nx * (1 - GUT_L - GUT_R)), TEX * (GUT_T + ny * (1 - GUT_T - GUT_B)));
      }

      private function T2W(param1:Number, param2:Number) : Point
      {
         var nx:Number = (param1 / TEX - GUT_L) / (1 - GUT_L - GUT_R);
         var ny:Number = (param2 / TEX - GUT_T) / (1 - GUT_T - GUT_B);
         return new Point(NW_X + nx * WORLD_W, NW_Y - ny * WORLD_W);
      }

      private static function Mix(param1:uint, param2:uint, param3:Number) : uint  // param3 of param2 into param1
      {
         var r:uint = uint(((param1 >> 16) & 255) * (1 - param3) + ((param2 >> 16) & 255) * param3);
         var g:uint = uint(((param1 >> 8) & 255) * (1 - param3) + ((param2 >> 8) & 255) * param3);
         var b:uint = uint((param1 & 255) * (1 - param3) + (param2 & 255) * param3);
         return (r << 16) | (g << 8) | b;
      }

      private static function Box(param1:Array) : Array  // [x0, y0, x1, y1] of a flat xy list
      {
         var b:Array = [1e9, 1e9, -1e9, -1e9];
         var k:int = 0;
         while (k + 1 < param1.length)
         {
            var x:Number = param1[k];
            var y:Number = param1[k + 1];
            if (x < b[0]) b[0] = x;
            if (y < b[1]) b[1] = y;
            if (x > b[2]) b[2] = x;
            if (y > b[3]) b[3] = y;
            k += 2;
         }
         return b;
      }

      // ---- every road by what is there: ours (our ground or influence) blue, dangerous
      // red dashes (MapDanger per cell), else as the Pip-Boy draws it

      private function ParseDanger(param1:Array) : Boolean
      {
         var rows:Array = [];
         var k:int = 0;
         while (param1 != null && k < param1.length)
         {
            rows.push(Str(param1[k]));
            k++;
         }
         var key:String = rows.join("|");
         if (key == this.dangerKey)
         {
            return false;
         }
         this.dangerKey = key;
         this.dangerCells = [];
         var y:int = 0;
         while (y < rows.length)
         {
            var row:String = String(rows[y]);
            var x:int = 0;
            while (x < row.length)
            {
               this.dangerCells.push(row.charCodeAt(x) - 48);
               x++;
            }
            y++;
         }
         return true;
      }

      private function RoadStateAt(param1:Number, param2:Number) : int
      {
         if (this.provSide <= 0)
         {
            return 0;
         }
         var w:Point = this.T2W(param1, param2);
         var cx:int = int(Math.floor((w.x - this.provMin.x) / (this.provMax.x - this.provMin.x) * this.provSide));
         var cy:int = int(Math.floor((w.y - this.provMin.y) / (this.provMax.y - this.provMin.y) * this.provSide));
         if (cx < 0 || cy < 0 || cx >= this.provSide || cy >= this.provSide)
         {
            return 0;
         }
         var k:int = cy * this.provSide + cx;
         var d:int = k < this.dangerCells.length ? int(this.dangerCells[k]) : 0;
         if (d > 0)
         {
            return 1 + d;
         }
         if ((k < this.provLab.length && int(this.provLab[k]) == 0) || (k < this.provInfl.length && int(this.provInfl[k]) == 0))
         {
            return 1;
         }
         return 0;
      }

      private function BuildRoadRuns() : void
      {
         this.roadRuns = [];
         this.roadsColoured = false;
         var sets:Array = [this.roadsMajor, this.roadsMinor];
         var si:int = 0;
         while (si < 2)
         {
            var lines:Array = sets[si];
            var li:int = 0;
            while (lines != null && li < lines.length)
            {
               var p:Array = lines[li].p;
               li++;
               if (p.length < 4)
               {
                  continue;
               }
               var cur:Array = [p[0], p[1]];
               var curS:int = this.RoadStateAt((p[0] + p[2]) / 2, (p[1] + p[3]) / 2);
               var i:int = 2;
               while (i + 1 < p.length)
               {
                  var s:int = this.RoadStateAt((p[i - 2] + p[i]) / 2, (p[i - 1] + p[i + 1]) / 2);
                  if (s != curS)
                  {
                     this.AddRun(cur, curS, si == 0);
                     cur = [p[i - 2], p[i - 1]];
                     curS = s;
                  }
                  cur.push(p[i], p[i + 1]);
                  i += 2;
               }
               this.AddRun(cur, curS, si == 0);
            }
            si++;
         }
      }

      private function AddRun(param1:Array, param2:int, param3:Boolean) : void
      {
         if (param1.length < 4)
         {
            return;
         }
         this.roadRuns.push({"p": param1, "b": Box(param1), "s": param2, "major": param3});
         if (param2 > 0)
         {
            this.roadsColoured = true;
         }
      }

      // ---- what moves: march arrows, watch rings (MapLines; entries
      // joined by ';', 30 a string, as the places)

      private function WorldLine(points:String) : Array
      {
         var line:Array = [];
         var xy:Array = points.split(",");
         var i:int = 0;
         while (i + 1 < xy.length)
         {
            line.push(this.W2T(Number(xy[i]), Number(xy[i + 1])));
            i += 2;
         }
         return line;
      }

      private function ParseLines(param1:Array) : void
      {
         var parts:Array = [];
         var k:int = 0;
         while (param1 != null && k < param1.length)
         {
            parts.push(Str(param1[k]));
            k++;
         }
         var key:String = parts.join(";");
         if (key == this.linesKey)
         {
            return;
         }
         this.linesKey = key;
         this.lineRoads = [];
         this.lineArrows = [];
         this.lineRings = [];
         var items:Array = key.length > 0 ? key.split(";") : [];
         var i:int = 0;
         while (i < items.length)
         {
            var f:Array = String(items[i]).split("|");
            i++;
            if (f[0] == "r" && f.length >= 6)
            {
               this.lineRoads.push({"a": this.W2T(Number(f[1]), Number(f[2])), "b": this.W2T(Number(f[3]), Number(f[4])), "s": int(f[5])});
            }
            else if (f[0] == "a" && f.length >= 4)
            {
               var p:Array = this.WorldLine(String(f[3]));
               var name:String = String(f[1]);
               var colour:uint = COLOURS.hasOwnProperty(name) ? uint(COLOURS[name]) : 0xC0C0C0;
               if (p.length >= 2)
               {
                  this.lineArrows.push({"colour": colour, "men": Number(f[2]), "p": p});
               }
            }
            else if (f[0] == "c" && f.length >= 4)
            {
               var c:Point = this.W2T(Number(f[1]), Number(f[2]));
               var edge:Point = this.W2T(Number(f[1]) + Number(f[3]), Number(f[2]));
               this.lineRings.push({"c": c, "r": Math.abs(edge.x - c.x)});
            }
         }
      }

      // ---- provinces: the grid from Papyrus, outlined and rounded once per change

      // The cells whose side changed since the rows in provBefore (same grid only), each
      // with its distance in cells from a cell its new side already held before: the
      // playback starts there and spreads, as the front moved.
      private function NoteChanges() : void
      {
         this.changeCells = [];
         var before:Array = this.provBefore;
         this.provBefore = null;
         var side:int = this.provSide;
         if (before == null || before.length < 2 + side || side <= 0)
         {
            return;
         }
         var head:Array = Str(before[0]).split("|");
         if (int(head[0]) != side)
         {
            return;
         }
         var oldFac:Array = Str(before[1]).split(",");
         var n:int = side * side;
         var newName:Array = new Array(n);
         var changed:Array = new Array(n);
         var dist:Array = new Array(n);
         var count:int = 0;
         var y:int = 0;
         while (y < side)
         {
            var toks:Array = Str(before[2 + y]).split(" ");
            var x:int = 0;
            while (x < side)
            {
               var k:int = y * side + x;
               var t:String = x < toks.length ? String(toks[x]) : "-";
               var dot:int = t.indexOf(".");
               var ol:int = dot > 0 ? int(t.substr(0, dot)) : -1;
               var on:String = ol >= 0 && ol < oldFac.length ? String(oldFac[ol]) : "";
               var nl:int = k < this.provLab.length ? int(this.provLab[k]) : -1;
               var nn:String = nl >= 0 && nl < this.factions.length ? String(this.factions[nl]) : "";
               newName[k] = nn;
               changed[k] = nn != on;
               dist[k] = -1;
               if (changed[k])
               {
                  count++;
               }
               x++;
            }
            y++;
         }
         if (count == 0 || count > CHANGE_CELLS)
         {
            return;
         }
         // where it came from: a changed cell next to one its new side held already
         var queue:Array = [];
         var k2:int = 0;
         while (k2 < n)
         {
            if (changed[k2] && newName[k2] != "")
            {
               var cx:int = k2 % side;
               var cy:int = int(k2 / side);
               var seed:Boolean = false;
               var dy:int = -1;
               while (dy <= 1 && !seed)
               {
                  var dx:int = -1;
                  while (dx <= 1 && !seed)
                  {
                     var nx:int = cx + dx;
                     var ny:int = cy + dy;
                     if ((dx != 0 || dy != 0) && nx >= 0 && ny >= 0 && nx < side && ny < side)
                     {
                        var nk:int = ny * side + nx;
                        seed = !changed[nk] && newName[nk] == newName[k2];
                     }
                     dx++;
                  }
                  dy++;
               }
               if (seed)
               {
                  dist[k2] = 0;
                  queue.push(k2);
               }
            }
            k2++;
         }
         var qi:int = 0;
         while (qi < queue.length)
         {
            var at:int = int(queue[qi]);
            qi++;
            var ax:int = at % side;
            var ay:int = int(at / side);
            var ey:int = -1;
            while (ey <= 1)
            {
               var ex:int = -1;
               while (ex <= 1)
               {
                  var mx:int = ax + ex;
                  var my:int = ay + ey;
                  if ((ex != 0 || ey != 0) && mx >= 0 && my >= 0 && mx < side && my < side)
                  {
                     var mk:int = my * side + mx;
                     if (changed[mk] && int(dist[mk]) < 0 && newName[mk] == newName[at])
                     {
                        dist[mk] = int(dist[at]) + 1;
                        queue.push(mk);
                     }
                  }
                  ex++;
               }
               ey++;
            }
         }
         var cw:Number = (this.provMax.x - this.provMin.x) / side;
         var chh:Number = (this.provMax.y - this.provMin.y) / side;
         var maxd:int = 0;
         var c:int = 0;
         while (c < n)
         {
            if (changed[c])
            {
               var d:int = int(dist[c]) < 0 ? 0 : int(dist[c]);
               if (d > maxd)
               {
                  maxd = d;
               }
               var px:int = c % side;
               var py:int = int(c / side);
               var p0:Point = this.W2T(this.provMin.x + px * cw, this.provMin.y + py * chh);
               var p1:Point = this.W2T(this.provMin.x + (px + 1) * cw, this.provMin.y + (py + 1) * chh);
               var lab:int = c < this.provLab.length ? int(this.provLab[c]) : -1;
               // the side that took it in its colour, lit; ground lost to nobody in grey
               var colour:uint = lab >= 0 ? Mix(this.FactionColour(lab), 0xFFFFFF, 0.35) : 0xB0B0A8;
               this.changeCells.push({"c": colour, "d": d, "x0": Math.min(p0.x, p1.x), "y0": Math.min(p0.y, p1.y), "x1": Math.max(p0.x, p1.x), "y1": Math.max(p0.y, p1.y)});
            }
            c++;
         }
         this.changeStep = maxd > 0 ? Math.min(CHANGE_STEP, (CHANGE_MAX - CHANGE_DUR) / maxd) : 0;
         this.changeStart = getTimer() + 250;  // a moment for the map to show first
         this.changeEnd = this.changeStart + int(maxd * this.changeStep) + CHANGE_DUR;
      }

      private function DrawChanges() : void
      {
         var now:int = getTimer();
         var g:Graphics = this.mapChange.graphics;
         g.clear();
         if (now >= this.changeEnd)
         {
            this.changeCells = [];
            return;
         }
         // drawn for the view the layer was drawn for (it is moved with the layer while dragged)
         var s:Number = this.drawnS;
         var ox:Number = this.drawnX;
         var oy:Number = this.drawnY;
         var i:int = 0;
         while (i < this.changeCells.length)
         {
            var cc:Object = this.changeCells[i];
            i++;
            var t:Number = now - this.changeStart - Number(cc.d) * this.changeStep;
            if (t < 0 || t > CHANGE_DUR)
            {
               continue;
            }
            var vx0:Number = Math.max(0, ox + Number(cc.x0) * s);
            var vy0:Number = Math.max(0, oy + Number(cc.y0) * s);
            var vx1:Number = Math.min(MAP_W, ox + Number(cc.x1) * s);
            var vy1:Number = Math.min(MAP_H, oy + Number(cc.y1) * s);
            if (vx1 <= vx0 || vy1 <= vy0)
            {
               continue;
            }
            g.beginFill(uint(cc.c), 0.7 * Math.sin(Math.PI * t / CHANGE_DUR));
            g.drawRect(vx0, vy0, vx1 - vx0, vy1 - vy0);
            g.endFill();
         }
      }

      private function ParseProvinces(param1:Array) : Boolean
      {
         var rows:Array = [];
         var k:int = 0;
         while (param1 != null && k < param1.length)
         {
            rows.push(Str(param1[k]));
            k++;
         }
         var key:String = rows.join("\n");
         if (key == this.provKey)
         {
            return false;
         }
         this.provKey = key;
         var started:int = getTimer();
         var done:Boolean = this.ParseProvincesNow(rows);
         this.mapParseMs = getTimer() - started;  // for the log (DPLC.log "War map:")
         return done;
      }

      public var mapParseMs:int = 0;
      private var provStats:Array = [0, 0, 0, 0, 0];
      public var mapStatPlaces:int = 0;  // the counts as numbers for Papyrus (strings read back None)
      public var mapStatRings:int = 0;
      public var mapStatHoles:int = 0;
      public var mapStatChains:int = 0;
      public var mapStatSites:int = 0;

      private function ParseProvincesNow(rows:Array) : Boolean
      {
         this.provSide = 0;
         this.provLab = [];
         this.provItem = [];
         this.provSite = [];
         this.provInfl = [];
         this.factions = [];
         this.regions = [];
         this.borders = [];
         this.mapRegions = 0;
         if (rows.length < 3)
         {
            return true;
         }
         var head:Array = String(rows[0]).split("|");
         var side:int = int(head[0]);
         if (side <= 0 || rows.length < 2 + side)
         {
            return true;
         }
         this.provSide = side;
         this.provMin = new Point(Number(head[1]), Number(head[2]));
         this.provMax = new Point(Number(head[3]), Number(head[4]));
         this.factions = String(rows[1]).split(",");
         var y:int = 0;
         while (y < side)
         {
            var toks:Array = String(rows[2 + y]).split(" ");
            var x:int = 0;
            while (x < side)
            {
               var t:String = x < toks.length ? String(toks[x]) : "-";
               var parts:Array = t.split(".");  // faction.item.place
               if (parts.length < 2)
               {
                  this.provLab.push(-1);
                  this.provItem.push(-1);
                  this.provSite.push(-1);
                  this.provInfl.push(-1);
               }
               else
               {
                  this.provLab.push(int(parts[0]));
                  this.provItem.push(int(parts[1]));
                  this.provSite.push(parts.length > 2 ? int(parts[2]) : -1);
                  this.provInfl.push(parts.length > 3 ? int(parts[3]) : -1);  // nobody's, under their influence
               }
               x++;
            }
            y++;
         }
         this.NoteChanges();
         // One label per (side, place): its borders are both the lines between places
         // and, where the side changes, the front and the outlines.
         var comb:Array = new Array(this.provLab.length);
         var k:int = 0;
         while (k < comb.length)
         {
            // influence is a side of its own (PALE + faction): drawn pale under the held ground
            var cside:int = int(this.provLab[k]) >= 0 ? int(this.provLab[k]) : int(this.provInfl[k]) >= 0 ? PALE + int(this.provInfl[k]) : -1;
            comb[k] = (cside + 1) * PLACE_SPAN + int(this.provSite[k]) + 1;
            k++;
         }
         var chains:Array = this.Chains(comb);
         this.provStats = [0, 0, 0, 0, chains.length];  // places, outlines, tiny, holes, chains (for the log)
         this.mapStrips = 0;
         var byLabel:Object = {};
         var labels:Array = [];
         var c:int = 0;
         while (c < chains.length)
         {
            var ch:Object = chains[c];
            var fa:int = SideOf(ch.a);
            var fb:int = SideOf(ch.b);
            var ha:int = fa >= PALE ? -1 : fa;  // held ground only (influence holds nothing)
            var hb:int = fb >= PALE ? -1 : fb;
            var kind:int;
            if (fa == fb || (ha < 0 && hb < 0))
            {
               kind = 3;  // two places of one side, of nobody's ground, or influence (soft)
            }
            else
            {
               // the front between us and an enemy, a thin line between enemies, the
               // outline of held ground against nobody's (or mere influence)
               kind = (ha == 0 && hb > 0) || (hb == 0 && ha > 0) ? 2 : ha >= 0 && hb >= 0 ? 0 : 1;
            }
            if (kind != 3 || (ch.a % PLACE_SPAN > 0 && ch.b % PLACE_SPAN > 0))
            {
               this.borders.push({"p": ch.p, "b": Box(ch.p), "kind": kind, "colour": this.FactionColour(ha >= 0 ? ha : hb), "closed": ch.closed});
            }
            var la:String = "L" + ch.a;
            var lb:String = "L" + ch.b;
            if (!byLabel.hasOwnProperty(la))
            {
               byLabel[la] = [];
               labels.push(int(ch.a));
            }
            if (!byLabel.hasOwnProperty(lb))
            {
               byLabel[lb] = [];
               labels.push(int(ch.b));
            }
            byLabel[la].push(ch);
            if (lb != la) byLabel[lb].push(ch);
            c++;
         }
         // Seen in game 2026-11-14: each side's ground drawn as one path through all its
         // outlines (joined by lines out and back) came out as wide wedges. Now each
         // outline of each (side, place) is a shape of its own, in a solid colour, the
         // larger first; the outlines round holes are left out, as what fills a hole is
         // drawn over it later.
         var li:int = 0;
         while (li < labels.length)
         {
            var label:int = int(labels[li]);
            li++;
            var who:int = SideOf(label);
            if (who < 0 && label % PLACE_SPAN == 0)
            {
               continue;  // no place in reach: the bare map
            }
            var cycles:Array = this.Cycles(byLabel["L" + label], label);
            this.provStats[0]++;
            // Seen in game 2026-11-14 (twice): none drawn, every outline "tiny" by its
            // area while the preview drew them all. Size is now judged by the outline's
            // box (Box works in game: it places the water); the largest box is the
            // place's ground for sure, the others go in when the hole test says so.
            var biggest:int = -1;
            var biggestBox:Number = 0;
            var r:int = 0;
            while (r < cycles.length)
            {
               var bb:Array = cycles[r].b;
               var boxArea:Number = (Number(bb[2]) - Number(bb[0])) * (Number(bb[3]) - Number(bb[1]));
               if (boxArea > biggestBox)
               {
                  biggestBox = boxArea;
                  biggest = r;
               }
               r++;
            }
            var drawn:int = 0;
            r = 0;
            while (r < cycles.length)
            {
               var ring:Array = cycles[r].p;
               var rb:Array = cycles[r].b;
               var bw:Number = Number(rb[2]) - Number(rb[0]);
               var bh:Number = Number(rb[3]) - Number(rb[1]);
               var area:Number = RingArea(ring);
               if (this.provStats[1] == 0)  // the first outline, for the log
               {
                  this.mapDiagLen = ring.length;
                  this.mapDiagArea = int(area);
                  this.mapDiagW = int(bw * 10);
                  this.mapDiagH = int(bh * 10);
                  this.mapDiagX = ring.length > 0 ? int(Number(ring[0]) * 10) : -1;
                  this.mapDiagY = ring.length > 1 ? int(Number(ring[1]) * 10) : -1;
               }
               this.provStats[1]++;
               if (!(bw > 0.5 && bh > 0.5))
               {
                  this.provStats[2]++;
               }
               else if (r == biggest || this.IsOuter(ring, area, comb, label))
               {
                  var base:int = who >= PALE ? who - PALE : who;
                  this.regions.push({"colour": this.FactionColour(base), "faction": base, "pale": who >= PALE, "p": ring, "b": rb, "area": bw * bh});
                  drawn++;
               }
               else
               {
                  this.provStats[3]++;
               }
               r++;
            }
            if (drawn == 0)
            {
               this.CellStrips(comb, label, who);  // no usable outline: its cells as strips
            }
         }
         this.mapStatPlaces = int(this.provStats[0]);
         this.mapStatRings = int(this.provStats[1]);
         this.mapStatHoles = int(this.provStats[3]);
         this.mapStatChains = int(this.provStats[4]);
         // the larger first, sorted here: seen in game 2026-11-14, nothing was coloured
         // from the round sortOn came in, while the preview sorted fine
         this.regions = SortByArea(this.regions);
         this.mapStatTiny = int(this.provStats[2]);
         var sides:Object = {};
         this.mapRegions = 0;
         r = 0;
         while (r < this.regions.length)
         {
            if (!sides.hasOwnProperty(String(this.regions[r].faction)))
            {
               sides[String(this.regions[r].faction)] = true;
               this.mapRegions++;  // sides on the map
            }
            r++;
         }
         return true;
      }

      private static const PLACE_SPAN:int = 1024;  // labels: (side + 1) * PLACE_SPAN + place + 1
      private static const PALE:int = 64;          // side PALE + f: nobody's ground under f's influence
      public var mapStatTiny:int = 0;

      // An array copied element by element (concat misbehaves in the game's Scaleform).
      private static function CopyOf(param1:Array) : Array
      {
         var out:Array = new Array();
         var i:int = 0;
         while (i < param1.length)
         {
            out.push(param1[i]);
            i++;
         }
         return out;
      }

      private static function SortByArea(param1:Array) : Array  // a new array, the largest first (merge sort)
      {
         if (param1.length <= 1)
         {
            return CopyOf(param1);
         }
         var mid:int = param1.length / 2;
         var left:Array = [];
         var right:Array = [];
         var h:int = 0;
         while (h < param1.length)
         {
            (h < mid ? left : right).push(param1[h]);
            h++;
         }
         var a:Array = SortByArea(left);
         var b:Array = SortByArea(right);
         var out:Array = [];
         var i:int = 0;
         var j:int = 0;
         while (i < a.length || j < b.length)
         {
            if (j >= b.length || (i < a.length && Number(a[i].area) >= Number(b[j].area)))
            {
               out.push(a[i]);
               i++;
            }
            else
            {
               out.push(b[j]);
               j++;
            }
         }
         return out;
      }

      private static function SideOf(param1:int) : int
      {
         return param1 < 0 ? -1 : int(param1 / PLACE_SPAN) - 1;
      }

      private static function RingArea(param1:Array) : Number  // signed (shoelace)
      {
         var n:int = int(param1.length / 2);
         if (n < 3)
         {
            return 0;
         }
         var sum:Number = 0;
         var px:Number = Number(param1[n * 2 - 2]);
         var py:Number = Number(param1[n * 2 - 1]);
         var i:int = 0;
         while (i < n)
         {
            var cx:Number = Number(param1[i * 2]);
            var cy:Number = Number(param1[i * 2 + 1]);
            sum = sum + (px * cy - cx * py);
            px = cx;
            py = cy;
            i++;
         }
         return sum / 2;
      }

      // the first outline as the window saw it (DPLC.log "War map:")
      public var mapDiagLen:int = 0;
      public var mapDiagArea:int = 0;
      public var mapDiagW:int = 0;
      public var mapDiagH:int = 0;
      public var mapDiagX:int = 0;
      public var mapDiagY:int = 0;
      public var mapStrips:int = 0;

      // A place's ground as strips of grid cells (one shape each: rectangles draw
      // safely), when no outline of it came out with a size.
      private function CellStrips(param1:Array, param2:int, param3:int) : void
      {
         var side:int = this.provSide;
         var cw:Number = (this.provMax.x - this.provMin.x) / side;
         var ch:Number = (this.provMax.y - this.provMin.y) / side;
         var y:int = 0;
         while (y < side)
         {
            var x:int = 0;
            while (x < side)
            {
               if (int(param1[y * side + x]) != param2)
               {
                  x++;
                  continue;
               }
               var x0:int = x;
               while (x < side && int(param1[y * side + x]) == param2)
               {
                  x++;
               }
               var a:Point = this.W2T(this.provMin.x + x0 * cw, this.provMin.y + y * ch);
               var b:Point = this.W2T(this.provMin.x + x * cw, this.provMin.y + (y + 1) * ch);
               var p:Array = [a.x, a.y, b.x, a.y, b.x, b.y, a.x, b.y];
               var base:int = param3 >= PALE ? param3 - PALE : param3;
               this.regions.push({"colour": this.FactionColour(base), "faction": base, "pale": param3 >= PALE, "p": p, "b": Box(p),
                                  "area": Math.abs((b.x - a.x) * (b.y - a.y))});
               this.mapStrips++;
            }
            y++;
         }
      }

      // Whether the label's ground is inside the ring (its outline) or outside (a hole):
      // the cell just inside the ring's longest side.
      private function IsOuter(param1:Array, param2:Number, param3:Array, param4:int) : Boolean
      {
         var n:int = param1.length / 2;
         var best:int = 0;
         var bestLen:Number = -1;
         var i:int = 0;
         while (i < n)
         {
            var j:int = (i + 1) % n;
            var dx:Number = param1[j * 2] - param1[i * 2];
            var dy:Number = param1[j * 2 + 1] - param1[i * 2 + 1];
            var len:Number = dx * dx + dy * dy;
            if (len > bestLen)
            {
               bestLen = len;
               best = i;
            }
            i++;
         }
         var b2:int = (best + 1) % n;
         var ax:Number = param1[best * 2];
         var ay:Number = param1[best * 2 + 1];
         var ex:Number = param1[b2 * 2] - ax;
         var ey:Number = param1[b2 * 2 + 1] - ay;
         var el:Number = Math.sqrt(ex * ex + ey * ey);
         if (el <= 0)
         {
            return true;
         }
         // the inside is to the left of the way round for a positive area
         var nx:Number = param2 > 0 ? -ey / el : ey / el;
         var ny:Number = param2 > 0 ? ex / el : -ex / el;
         var c0:Point = this.W2T(this.provMin.x, this.provMin.y);
         var c1:Point = this.W2T(this.provMax.x, this.provMax.y);
         var cell:Number = Math.abs(c1.x - c0.x) / this.provSide;
         var w:Point = this.T2W(ax + ex / 2 + nx * cell * 0.4, ay + ey / 2 + ny * cell * 0.4);
         var cx:int = int(Math.floor((w.x - this.provMin.x) / (this.provMax.x - this.provMin.x) * this.provSide));
         var cy:int = int(Math.floor((w.y - this.provMin.y) / (this.provMax.y - this.provMin.y) * this.provSide));
         return this.Cell(param3, cx, cy) == param4;
      }

      private function BuildSelection() : void
      {
         this.selBorders = [];
         if (this.selected.indexOf("0:") != 0 || this.provSide <= 0)
         {
            return;
         }
         var item:int = int(this.selected.substr(2));
         var lab:Array = new Array(this.provItem.length);
         var any:Boolean = false;
         var k:int = 0;
         while (k < lab.length)
         {
            lab[k] = this.provItem[k] == item ? 0 : -1;
            any = any || lab[k] == 0;
            k++;
         }
         if (any)
         {
            var chains:Array = this.Chains(lab);
            var c:int = 0;
            while (c < chains.length)
            {
               this.selBorders.push({"p": chains[c].p, "b": Box(chains[c].p), "closed": chains[c].closed});
               c++;
            }
         }
      }

      private function FactionColour(param1:int) : uint
      {
         if (param1 < 0)
         {
            return NOBODY_COLOUR;
         }
         var name:String = param1 >= 0 && param1 < this.factions.length ? String(this.factions[param1]) : "";
         if (COLOURS.hasOwnProperty(name))
         {
            return uint(COLOURS[name]);
         }
         return uint(SPARE_COLOURS[(param1 < 0 ? 0 : param1) % SPARE_COLOURS.length]);
      }

      private function FactionName(param1:int) : String
      {
         if (param1 < 0)
         {
            return "No man's land";
         }
         var name:String = param1 >= 0 && param1 < this.factions.length ? String(this.factions[param1]) : "";
         if (NAMES.hasOwnProperty(name))
         {
            return String(NAMES[name]);
         }
         return name.length > 0 ? name.charAt(0).toUpperCase() + name.substr(1) : "";
      }

      private function Cell(param1:Array, param2:int, param3:int) : int
      {
         if (param2 < 0 || param3 < 0 || param2 >= this.provSide || param3 >= this.provSide)
         {
            return -1;
         }
         return int(param1[param3 * this.provSide + param2]);
      }

      // The borders of a grid of labels: chains of cell edges between two labels,
      // from one corner where three or more meet to the next (or closed rings), each
      // rounded on its own, so both sides of a border share the same line.
      // Returns [{p: flat texture xy, a, b, v0, v1, closed}].
      private function Chains(param1:Array) : Array
      {
         var side:int = this.provSide;
         var vw:int = side + 1;
         var hCount:int = side * vw;
         var edgeA:Array = [];
         var edgeB:Array = [];
         var isEdge:Array = new Array(hCount * 2);
         var gx:int;
         var gy:int;
         var e:int;
         // horizontal edge (gx..gx+1, gy): the cell south of it and the one north
         gy = 0;
         while (gy <= side)
         {
            gx = 0;
            while (gx < side)
            {
               e = gy * side + gx;
               var s:int = this.Cell(param1, gx, gy - 1);
               var n:int = this.Cell(param1, gx, gy);
               isEdge[e] = s != n;
               edgeA[e] = s;
               edgeB[e] = n;
               gx++;
            }
            gy++;
         }
         // vertical edge (gx, gy..gy+1): the cell west of it and the one east
         gy = 0;
         while (gy < side)
         {
            gx = 0;
            while (gx <= side)
            {
               e = hCount + gy * vw + gx;
               var w:int = this.Cell(param1, gx - 1, gy);
               var ea:int = this.Cell(param1, gx, gy);
               isEdge[e] = w != ea;
               edgeA[e] = w;
               edgeB[e] = ea;
               gx++;
            }
            gy++;
         }
         var used:Array = new Array(hCount * 2);
         var out:Array = [];
         var me:Workshop_CaravanMenu = this;
         // the border edges at corner v (vertex index gy * vw + gx)
         var around:Function = function(v:int):Array {
            var x:int = v % vw;
            var y:int = int(v / vw);
            var r:Array = [];
            if (x < side && isEdge[y * side + x]) r.push(y * side + x);
            if (x > 0 && isEdge[y * side + x - 1]) r.push(y * side + x - 1);
            if (y < side && isEdge[hCount + y * vw + x]) r.push(hCount + y * vw + x);
            if (y > 0 && isEdge[hCount + (y - 1) * vw + x]) r.push(hCount + (y - 1) * vw + x);
            return r;
         };
         var otherEnd:Function = function(edge:int, v:int):int {
            var a:int;
            var b:int;
            if (edge < hCount)
            {
               a = int(edge / side) * vw + edge % side;
               b = a + 1;
            }
            else
            {
               var k:int = edge - hCount;
               a = int(k / vw) * vw + k % vw;
               b = a + vw;
            }
            return v == a ? b : a;
         };
         var corner:Function = function(v:int):Point {
            return me.W2T(me.provMin.x + v % vw * (me.provMax.x - me.provMin.x) / side, me.provMin.y + int(v / vw) * (me.provMax.y - me.provMin.y) / side);
         };
         // Where three borders meet, the meeting point moves off the cell corner toward the
         // borders' middles, the same for every chain that ends there (seen 2026-11-15:
         // downtown's many small places met at right angles and read as square blocks).
         var joint:Function = function(v:int):Point {
            var c0:Point = corner(v);
            var ar:Array = around(v);
            if (ar.length != 3) return c0;
            var sx:Number = 0;
            var sy:Number = 0;
            var ji:int = 0;
            while (ji < ar.length)
            {
               var o:Point = corner(otherEnd(int(ar[ji]), v));
               sx += (o.x - c0.x) * 0.5;
               sy += (o.y - c0.y) * 0.5;
               ji++;
            }
            return new Point(c0.x + sx / 3 * JOINT_PULL, c0.y + sy / 3 * JOINT_PULL);
         };
         var walk:Function = function(start:int, first:int, fixed:Boolean):void {
            var verts:Array = [start];
            var mids:Array = [];
            var cur:int = start;
            var edge:int = first;
            var closed:Boolean = false;
            while (true)
            {
               used[edge] = true;
               var nv:int = otherEnd(edge, cur);
               var ca:Point = corner(cur);
               var cb:Point = corner(nv);
               mids.push((ca.x + cb.x) / 2, (ca.y + cb.y) / 2);
               if (!fixed && nv == start)
               {
                  closed = true;
                  break;
               }
               verts.push(nv);
               var ar:Array = around(nv);
               if (ar.length != 2)
               {
                  break;  // a corner where three or more meet (or a crossing)
               }
               var next:int = ar[0] == edge ? ar[1] : ar[0];
               if (used[next])
               {
                  break;
               }
               cur = nv;
               edge = next;
            }
            // through the middle of each cell edge (a staircase becomes a slope), from
            // corner to corner where the chain is open
            var pts:Array = mids;
            if (!closed)
            {
               var a0:Point = joint(start);
               var a1:Point = joint(int(verts[verts.length - 1]));
               // Seen in game 2026-11-15: concat with arrays made a garbled line in the
               // game's Scaleform (short, with points that are not numbers), so every
               // open border came out as shards. Copied by hand.
               pts = [a0.x, a0.y];
               var mi:int = 0;
               while (mi < mids.length)
               {
                  pts.push(mids[mi]);
                  mi++;
               }
               pts.push(a1.x, a1.y);
            }
            out.push({"p": Thin(Smooth(pts, closed), closed), "a": edgeA[first], "b": edgeB[first], "v0": start, "v1": closed ? start : int(verts[verts.length - 1]), "closed": closed});
         };
         var v:int = 0;
         while (v < vw * vw)
         {
            var ar:Array = around(v);
            if (ar.length > 2)
            {
               var j:int = 0;
               while (j < ar.length)
               {
                  if (!used[ar[j]])
                  {
                     walk(v, int(ar[j]), true);
                  }
                  j++;
               }
            }
            v++;
         }
         e = 0;
         while (e < hCount * 2)  // rings with no corner of three
         {
            if (isEdge[e] && !used[e])
            {
               var v0:int = e < hCount ? int(e / side) * vw + e % side : int((e - hCount) / vw) * vw + (e - hCount) % vw;
               walk(v0, e, false);
            }
            e++;
         }
         return out;
      }

      // Seen in game 2026-11-15: the map stuttered. Corner cutting makes eight points
      // of each one (300 places, some 400 points each, cut and filled on every drawing);
      // points that add less than THIN texture pixels to the line are dropped
      // (Douglas-Peucker; an open line keeps its ends, a ring its first point).
      private static const THIN:Number = 0.35;
      private static const JOINT_PULL:Number = 2.0;  // how far a three-way meeting point moves (see joint)

      private static function Thin(param1:Array, param2:Boolean) : Array
      {
         var n:int = int(param1.length / 2);
         if (n < 4)
         {
            return param1;
         }
         var keep:Array = new Array(n);
         keep[0] = true;
         var last:int = n - 1;
         if (param2)
         {
            // a ring: split at the point farthest from the first
            var far:int = 0;
            var farD:Number = -1;
            var k:int = 1;
            while (k < n)
            {
               var fx:Number = Number(param1[k * 2]) - Number(param1[0]);
               var fy:Number = Number(param1[k * 2 + 1]) - Number(param1[1]);
               if (fx * fx + fy * fy > farD)
               {
                  farD = fx * fx + fy * fy;
                  far = k;
               }
               k++;
            }
            keep[far] = true;
            ThinRun(param1, keep, 0, far);
            ThinRun(param1, keep, far, n);  // n stands for point 0 again
         }
         else
         {
            keep[last] = true;
            ThinRun(param1, keep, 0, last);
         }
         var out:Array = [];
         var i:int = 0;
         while (i < n)
         {
            if (keep[i] == true)
            {
               out.push(param1[i * 2], param1[i * 2 + 1]);
            }
            i++;
         }
         return out;
      }

      private static function ThinRun(param1:Array, param2:Array, param3:int, param4:int) : void
      {
         var n:int = int(param1.length / 2);
         var stack:Array = [param3, param4];
         while (stack.length > 0)
         {
            var b:int = int(stack.pop());
            var a:int = int(stack.pop());
            if (b - a < 2)
            {
               continue;
            }
            var ax:Number = Number(param1[a * 2]);
            var ay:Number = Number(param1[a * 2 + 1]);
            var bx:Number = Number(param1[(b % n) * 2]);
            var by:Number = Number(param1[(b % n) * 2 + 1]);
            var dx:Number = bx - ax;
            var dy:Number = by - ay;
            var len:Number = Math.sqrt(dx * dx + dy * dy);
            var best:int = -1;
            var bestD:Number = THIN;
            var i:int = a + 1;
            while (i < b)
            {
               var px:Number = Number(param1[i * 2]) - ax;
               var py:Number = Number(param1[i * 2 + 1]) - ay;
               var d:Number = len > 0 ? Math.abs(dx * py - dy * px) / len : Math.sqrt(px * px + py * py);
               if (d > bestD)
               {
                  bestD = d;
                  best = i;
               }
               i++;
            }
            if (best >= 0)
            {
               param2[best] = true;
               stack.push(a, best, best, b);
            }
         }
      }

      // Corner cutting (Chaikin): open chains keep their ends.
      private static function Smooth(param1:Array, param2:Boolean) : Array
      {
         var p:Array = param1;
         var pass:int = 0;
         while (pass < SMOOTH && p.length >= 6)
         {
            var n:int = p.length / 2;
            var q:Array = [];
            if (!param2)
            {
               q.push(p[0], p[1]);
            }
            var i:int = 0;
            var last:int = param2 ? n : n - 1;
            while (i < last)
            {
               var j:int = (i + 1) % n;
               var x0:Number = p[i * 2];
               var y0:Number = p[i * 2 + 1];
               var x1:Number = p[j * 2];
               var y1:Number = p[j * 2 + 1];
               q.push(x0 * 0.75 + x1 * 0.25, y0 * 0.75 + y1 * 0.25, x0 * 0.25 + x1 * 0.75, y0 * 0.25 + y1 * 0.75);
               i++;
            }
            if (!param2)
            {
               q.push(p[p.length - 2], p[p.length - 1]);
            }
            p = q;
            pass++;
         }
         return p;
      }

      // The closed outlines of one label's ground, joined from its chains (filled
      // even-odd, so how they are joined does not matter).
      private function Cycles(param1:Array, param2:int) : Array
      {
         var mine:Array = [];
         var ends:Object = {};
         var c:int = 0;
         while (c < param1.length)
         {
            var ch:Object = param1[c];
            if (ch.a == param2 || ch.b == param2)
            {
               mine.push(ch);
               if (!ch.closed)
               {
                  if (!ends.hasOwnProperty(String(ch.v0))) ends[String(ch.v0)] = [];
                  if (!ends.hasOwnProperty(String(ch.v1))) ends[String(ch.v1)] = [];
                  ends[String(ch.v0)].push(ch);
                  ends[String(ch.v1)].push(ch);
               }
            }
            c++;
         }
         var out:Array = [];
         var k:int = 0;
         while (k < mine.length)
         {
            var start:Object = mine[k];
            k++;
            if (start.done)
            {
               continue;
            }
            start.done = true;
            if (start.closed)
            {
               out.push({"p": start.p, "b": Box(start.p)});
               continue;
            }
            var p:Array = CopyOf(start.p);
            var cur:int = start.v1;
            var guard:int = 0;
            while (cur != start.v0 && guard < 10000)
            {
               guard++;
               var list:Array = ends[String(cur)];
               var next:Object = null;
               var i:int = 0;
               while (list != null && i < list.length)
               {
                  if (!list[i].done)
                  {
                     next = list[i];
                     break;
                  }
                  i++;
               }
               if (next == null)
               {
                  break;
               }
               next.done = true;
               var q:Array = next.p;
               var j:int;
               if (next.v0 == cur)
               {
                  j = 2;
                  while (j < q.length)
                  {
                     p.push(q[j]);
                     j++;
                  }
                  cur = next.v1;
               }
               else
               {
                  j = q.length - 4;
                  while (j >= 0)
                  {
                     p.push(q[j], q[j + 1]);
                     j -= 2;
                  }
                  cur = next.v0;
               }
            }
            out.push({"p": p, "b": Box(p)});
         }
         c = 0;
         while (c < mine.length)
         {
            delete mine[c].done;
            c++;
         }
         return out;
      }

      // ---- drawing, all in view space and cut to the view

      private function OnMapFrame(param1:Event) : void
      {
         if (!this.mapMode)
         {
            return;
         }
         if (this.mapDirty)
         {
            // Seen in game 2026-11-14: dragging the map stuttered, every frame drew it all
            // again; moving what was drawn instead showed it past the map's edge (this
            // menu clips nothing). While it is dragged, a lighter map (no lines between
            // places, no small roads, the plain water, no names) at most every LOW_EVERY
            // ms; all of it once the view stays put for SETTLE ms.
            if (getTimer() - this.viewMovedAt < SETTLE)
            {
               if (getTimer() - this.lowDrawnAt >= LOW_EVERY)
               {
                  this.lowDrawnAt = getTimer();
                  this.Redraw(true);
               }
            }
            else
            {
               this.Redraw();
            }
         }
         if (this.changeCells.length > 0)
         {
            this.DrawChanges();
         }
         if (this.pulse.length > 0)
         {
            var a:Number = 0.35 + 0.65 * Math.abs(Math.sin(getTimer() / 350));
            var k:int = 0;
            while (k < this.pulse.length)
            {
               (this.pulse[k] as DisplayObject).alpha = a;
               k++;
            }
         }
      }

      private function Redraw(param1:Boolean = false) : void
      {
         this.mapDirty = param1;  // a light drawing leaves the full one still to do
         this.lowDetail = param1;
         var drawAt:int = getTimer();
         if (this.mapView == null)
         {
            return;
         }
         // drawn for this view: the layer back where it belongs
         this.mapLayer.x = 0;
         this.mapLayer.y = 0;
         this.mapLayer.scaleX = this.mapLayer.scaleY = 1;
         this.drawnX = this.offX;
         this.drawnY = this.offY;
         this.drawnS = this.mapScale;
         var s:Number = this.mapScale;
         var m:Matrix = null;
         if (this.mapBmp != null)
         {
            var k:Number = s * TEX / this.mapBmp.width;
            m = new Matrix(k, 0, 0, k, this.offX, this.offY);
         }
         // the picture, tinted; or flat land and water in colours made from the HUD's
         var ct:ColorTransform = m != null ? this.Tint(MAP_BRIGHT, MAP_HUE) : new ColorTransform();
         this.mapBase.transform.colorTransform = ct;
         this.mapWater.transform.colorTransform = ct;
         if (this.mapPic != null)  // the picture shown as it is, under everything
         {
            this.mapPicHolder.x = this.offX;
            this.mapPicHolder.y = this.offY;
            this.mapPicHolder.scaleX = this.mapPicHolder.scaleY = s * TEX / this.mapPicW;
            this.mapPicHolder.transform.colorTransform = this.Tint(MAP_BRIGHT, MAP_HUE);
         }
         this.mapBase.graphics.clear();
         var g:Graphics;
         var x0:Number = Math.max(0, this.offX);
         var y0:Number = Math.max(0, this.offY);
         var x1:Number = Math.min(MAP_W, this.offX + TEX * s);
         var y1:Number = Math.min(MAP_H, this.offY + TEX * s);
         if (x1 > x0 && y1 > y0 && this.mapPic == null)
         {
            FillShape(this.mapBase, [[x0, y0, x1, y0, x1, y1, x0, y1]], Mix(LAND, this.hud, 0.08), 1, this.mapBmp, m);
         }
         // the coloured ground, one shape per side, then the borders
         while (this.mapFills.numChildren > this.regions.length)
         {
            this.mapFills.removeChildAt(this.mapFills.numChildren - 1);
         }
         while (this.mapFills.numChildren < this.regions.length)
         {
            this.mapFills.addChild(new Shape());
         }
         g = this.mapProv.graphics;
         g.clear();
         // each outline alone (no joining lines: see ParseProvinces), solid colours mixed
         // with the land's, so a smaller one drawn later covers a hole cleanly
         var land:uint = Mix(LAND, this.hud, 0.08);
         var solid:Boolean = this.mapBmp == null && this.mapPic == null;
         var r:int = 0;
         while (r < this.regions.length)
         {
            var reg:Object = this.regions[r];
            // dragged: a speck under two pixels is left out until it stops
            var vp:Array = param1 && (reg.b[2] - reg.b[0]) * s < 2 && (reg.b[3] - reg.b[1]) * s < 2 ? null : this.ViewPoly(reg.p, reg.b);
            var fa:Number = reg.pale ? PALE_ALPHA : FILL_ALPHA;  // influence only: pale
            FillShape(this.mapFills.getChildAt(r) as Shape, vp != null ? [vp] : [], solid ? Mix(land, uint(reg.colour), fa) : uint(reg.colour),
                      solid ? 1 : fa, null, null);
            r++;
         }
         // the land's shading over the colours (not while dragged: it is drawn again after)
         FillShape(this.mapGroundLight, param1 ? [] : this.ViewPolys(this.groundLight), 0xFFFFFF, GROUND_LIGHT_ALPHA, null, null);
         FillShape(this.mapGroundDark, param1 ? [] : this.ViewPolys(this.groundDark), 0x000000, GROUND_DARK_ALPHA, null, null);
         // dragged: the front only (the rest when it stops)
         var passes:Array = param1 ? [2] : s >= SITE_BORDERS_FROM ? [3, 0, 1, 2] : [0, 1, 2];
         var pi:int = 0;
         while (pi < passes.length)  // the places, inner lines, then outlines, then the front on top
         {
            var pass:int = int(passes[pi]);
            pi++;
            var b:int = 0;
            while (b < this.borders.length)
            {
               var bd:Object = this.borders[b];
               if (bd.kind == pass)
               {
                  if (pass == 3)
                  {
                     g.lineStyle(1, 0, 0.28, false, "none");
                  }
                  else if (pass == 0)
                  {
                     g.lineStyle(1, 0, 0.55, false, "none");
                  }
                  else if (pass == 1)
                  {
                     g.lineStyle(1.5, uint(bd.colour), 0.9, false, "none");
                  }
                  else
                  {
                     g.lineStyle(5, 0, 0.5, false, "none");
                     this.StrokeLine(g, bd.p, bd.b, bd.closed);
                     g.lineStyle(2.5, this.hud, 1, false, "none");
                  }
                  this.StrokeLine(g, bd.p, bd.b, bd.closed);
               }
               b++;
            }
         }
         // the water again, so the colours stop at the shore
         this.water = s >= 0.9 && this.waterFine.length > 0 && !param1 ? this.waterFine : this.waterLight;
         var wet:Array = [];
         var w:int = 0;
         while (w < this.water.length)
         {
            var wp:Array = this.ViewPoly(this.water[w].p, this.water[w].b);
            if (wp != null)
            {
               wet.push(wp);
            }
            w++;
         }
         FillShape(this.mapWater, wet, Mix(SEA, this.hud, 0.12), 1, this.mapBmp, m);
         g = this.mapShore.graphics;
         g.clear();
         if (m == null)  // the shore line
         {
            g.lineStyle(1, Mix(SHORE, this.hud, 0.45), 0.9, false, "none");
            w = 0;
            while (w < this.water.length)
            {
               this.StrokeLine(g, this.water[w].p, this.water[w].b, true);
               w++;
            }
            g.lineStyle();
         }
         // the roads, as on the Pip-Boy map: the big ones always, the small ones closer
         g = this.mapRoads.graphics;
         g.clear();
         var roadColour:uint = Mix(0xC8C8BE, this.hud, 0.25);
         var runs:Array = this.roadRuns.length > 0 ? this.roadRuns : [];
         if (runs.length == 0)  // nothing from the war yet: the roads as they are
         {
            w = 0;
            while (w < this.roadsMajor.length)
            {
               runs.push({"p": this.roadsMajor[w].p, "b": this.roadsMajor[w].b, "s": 0, "major": true});
               w++;
            }
            w = 0;
            while (w < this.roadsMinor.length)
            {
               runs.push({"p": this.roadsMinor[w].p, "b": this.roadsMinor[w].b, "s": 0, "major": false});
               w++;
            }
         }
         // plain first, then ours, then the dangerous on top; small roads only closer
         // (also while dragged: seen 2026-11-14, roads vanished). One line style per kind
         // and solid lines: seen in game 2026-11-15, thousands of red dashes (and a line
         // style per piece) in one shape came out as the whole map filled red.
         var groups:Array = [[0, false], [0, true], [1, false], [1, true], [2, false], [2, true], [3, false], [3, true], [4, false], [4, true]];
         var gi:int = 0;
         while (gi < groups.length)
         {
            var gs:int = int(groups[gi][0]);
            var gmajor:Boolean = groups[gi][1];
            gi++;
            if (!gmajor && (s < ROADS_MINOR_FROM || param1))
            {
               continue;  // the small roads come back when the drag stops (63 ms a frame dragged, seen 2026-11-15)
            }
            var rwide:Number = gmajor ? (s >= 0.6 ? 2.5 : 1.8) : 1;
            if (gs == 0)
            {
               g.lineStyle(rwide, roadColour, gmajor ? 0.85 : 0.55, false, "none");
            }
            else if (gs == 1)
            {
               g.lineStyle(rwide + 1, ROAD_OURS, 0.95, false, "none");
            }
            else
            {
               g.lineStyle(rwide + (gs - 2) * 0.8, ROAD_DANGER, 0.75 + (gs - 2) * 0.1, false, "none");
            }
            w = 0;
            while (w < runs.length)
            {
               var rrun:Object = runs[w];
               w++;
               if (int(rrun.s) == gs && rrun.major == gmajor)
               {
                  this.StrokeLine(g, rrun.p, rrun.b, false);
               }
            }
         }
         g.lineStyle();
         this.DrawLines();
         this.PlaceMarks();
         if (!param1)
         {
            this.DrawKey();  // the sides now in view (not while dragged)
            this.mapRedrawMs = getTimer() - drawAt;
         }
         else
         {
            this.mapLightMs = Math.max(this.mapLightMs, getTimer() - drawAt);
         }
      }

      // Armies and convoys: a dashed line to where they go, a small ring there; the
      // picked sector's outline.
      private function DrawLines() : void
      {
         var g:Graphics = this.mapLines.graphics;
         g.clear();
         // the roads by safety: -1 unknown dashed grey, 0 ours solid blue, 1..3 dangerous red dashes
         var i:int = 0;
         while (i < this.lineRoads.length)
         {
            var rd:Object = this.lineRoads[i];
            var ra:Point = this.ToView(rd.a);
            var rb:Point = this.ToView(rd.b);
            var rstate:int = int(rd.s);
            if (rstate == -1)
            {
               g.lineStyle(1.8, 0x6A6A70, 0.65, false, "none");
               this.DashedLine(g, ra.x, ra.y, rb.x, rb.y, 10);
            }
            else if (rstate == 0)
            {
               g.lineStyle(2.5, ROAD_OURS, 0.85, false, "none");
               var seg:Array = ClipSeg(ra.x, ra.y, rb.x, rb.y);
               if (seg != null)
               {
                  g.moveTo(seg[0], seg[1]);
                  g.lineTo(seg[2], seg[3]);
               }
            }
            else
            {
               var dl:int = Math.max(1, Math.min(3, rstate));
               g.lineStyle(1 + dl * 0.7, ROAD_DANGER, 0.55 + dl * 0.12, false, "none");
               this.DashedLine(g, ra.x, ra.y, rb.x, rb.y, 12);
            }
            i++;
         }
         // how far our posts watch: a faint dashed ring
         g.lineStyle(1, this.hud, 0.4, false, "none");
         i = 0;
         while (i < this.lineRings.length)
         {
            var rc:Point = this.ToView(this.lineRings[i].c);
            var rr:Number = Number(this.lineRings[i].r) * this.mapScale;
            var q:int = 0;
            while (q < 48)
            {
               var a0:Number = q / 48 * Math.PI * 2;
               var a1:Number = (q + 0.6) / 48 * Math.PI * 2;
               var rs:Array = ClipSeg(rc.x + Math.cos(a0) * rr, rc.y + Math.sin(a0) * rr, rc.x + Math.cos(a1) * rr, rc.y + Math.sin(a1) * rr);
               if (rs != null)
               {
                  g.moveTo(rs[0], rs[1]);
                  g.lineTo(rs[2], rs[3]);
               }
               q++;
            }
            i++;
         }
         // Convoys draw their remaining road geometry from the simulation.
         var road:Array = this.layers[3];
         i = 0;
         while (i < road.length)
         {
            var row:Array = road[i];
            i++;
            var points:Array = row.length > 7 ? row[7] as Array : null;
            if (points == null || points.length < 2)
            {
               continue;
            }
            g.lineStyle(1.5, this.hud, 0.6, false, "none");
            var from:Point = this.ToView(points[0]);
            var to:Point = from;
            var next:int = 1;
            while (next < points.length)
            {
               to = this.ToView(points[next]);
               this.DashedLine(g, from.x, from.y, to.x, to.y, 14);
               from = to;
               next++;
            }
            this.Ring(g, to.x, to.y, 4);
         }
         // march arrows along the road ahead, as wide as the army is big
         i = 0;
         while (i < this.lineArrows.length)
         {
            this.Arrow(g, this.lineArrows[i]);
            i++;
         }
         if (this.selBorders.length > 0)
         {
            g.lineStyle(5, 0, 0.6, false, "none");
            var k:int = 0;
            while (k < this.selBorders.length)
            {
               this.StrokeLine(g, this.selBorders[k].p, this.selBorders[k].b, this.selBorders[k].closed);
               k++;
            }
            g.lineStyle(2.5, this.hud, 1, false, "none");
            k = 0;
            while (k < this.selBorders.length)
            {
               this.StrokeLine(g, this.selBorders[k].p, this.selBorders[k].b, this.selBorders[k].closed);
               k++;
            }
         }
      }

      // A march arrow: a dark edge, the side's colour, a head at the end (two strokes:
      // no fill, see FillPaths).
      private function Arrow(param1:Graphics, param2:Object) : void
      {
         var p:Array = param2.p;
         var w:Number = Math.max(2, Math.min(9, 2 + Number(param2.men) / 8));
         var v:Array = [];
         var k:int = 0;
         while (k < p.length)
         {
            v.push(this.ToView(p[k]));
            k++;
         }
         var pass:int = 0;
         while (pass < 2)
         {
            param1.lineStyle(pass == 0 ? w + 3 : w, pass == 0 ? 0 : uint(param2.colour), pass == 0 ? 0.55 : 0.95, false, "none");
            k = 1;
            while (k < v.length)
            {
               var seg:Array = ClipSeg(v[k - 1].x, v[k - 1].y, v[k].x, v[k].y);
               if (seg != null)
               {
                  param1.moveTo(seg[0], seg[1]);
                  param1.lineTo(seg[2], seg[3]);
               }
               k++;
            }
            // the head, along the last piece long enough to point
            var tip:Point = v[v.length - 1];
            var back:int = v.length - 2;
            while (back > 0 && Point.distance(v[back], tip) < 4)
            {
               back--;
            }
            var dx:Number = tip.x - v[back].x;
            var dy:Number = tip.y - v[back].y;
            var len:Number = Math.sqrt(dx * dx + dy * dy);
            if (len > 0.5)
            {
               var h:Number = 6 + w * 1.5;
               var ux:Number = dx / len;
               var uy:Number = dy / len;
               var l:Array = ClipSeg(tip.x, tip.y, tip.x - ux * h - uy * h * 0.6, tip.y - uy * h + ux * h * 0.6);
               var r:Array = ClipSeg(tip.x, tip.y, tip.x - ux * h + uy * h * 0.6, tip.y - uy * h - ux * h * 0.6);
               if (l != null)
               {
                  param1.moveTo(l[0], l[1]);
                  param1.lineTo(l[2], l[3]);
               }
               if (r != null)
               {
                  param1.moveTo(r[0], r[1]);
                  param1.lineTo(r[2], r[3]);
               }
            }
            pass++;
         }
      }

      private function ToView(param1:Point) : Point
      {
         return new Point(this.offX + param1.x * this.mapScale, this.offY + param1.y * this.mapScale);
      }

      // Whether a texture box shows in the view at all, and whether it all does.
      private function BoxSeen(param1:Array) : int
      {
         var s:Number = this.mapScale;
         var x0:Number = this.offX + param1[0] * s;
         var y0:Number = this.offY + param1[1] * s;
         var x1:Number = this.offX + param1[2] * s;
         var y1:Number = this.offY + param1[3] * s;
         if (x1 < 0 || y1 < 0 || x0 > MAP_W || y0 > MAP_H)
         {
            return 0;
         }
         return x0 >= 0 && y0 >= 0 && x1 <= MAP_W && y1 <= MAP_H ? 2 : 1;
      }

      // Fills outlines (flat view xy lists) in one colour (or a bitmap, param5/param6).
      // Seen in game 2026-11-14: Scaleform starts a fill where the pen is and does not
      // begin a new outline on moveTo inside a fill, so every region drew a wedge from
      // the view's corner. So a fill starts at its first point (moveTo before
      // beginFill) and goes through every outline with lineTo only: out from that point
      // to each further outline and back the same way (a line drawn there and back
      // adds nothing under the even-odd rule, so holes still work).
      private static function FillPaths(param1:Graphics, param2:Array, param3:uint, param4:Number, param5:BitmapData, param6:Matrix) : void
      {
         if (param2.length == 0)
         {
            return;
         }
         var a:Array = param2[0];
         param1.moveTo(a[0], a[1]);
         if (param5 != null && param6 != null)
         {
            param1.beginBitmapFill(param5, param6, false, true);
         }
         else
         {
            param1.beginFill(param3, param4);
         }
         // Seen in game 2026-11-14: Scaleform ignores the moveTo above for the fill and
         // starts it at the shape's corner, so the first line went from the corner to
         // the second point (a thin wedge). Going to the first point first makes that
         // line and the fill's closing line back to the corner the same, adding nothing.
         param1.lineTo(a[0], a[1]);
         var i:int = 0;
         while (i < param2.length)
         {
            var p:Array = param2[i];
            if (i > 0)
            {
               param1.lineTo(p[0], p[1]);
            }
            var k:int = 2;
            while (k < p.length)
            {
               param1.lineTo(p[k], p[k + 1]);
               k += 2;
            }
            param1.lineTo(p[0], p[1]);
            if (i > 0)
            {
               param1.lineTo(a[0], a[1]);
            }
            i++;
         }
         param1.endFill();
      }

      // Fills outlines (flat view xy lists) in a shape of their own whose origin is the
      // first point. Seen in game 2026-11-14, three times: whatever the drawing calls
      // said, the game's Scaleform ran fills from the shape's corner, so every province
      // drew a wedge from the view's corner. With the corner on the first point any such
      // line is zero long. The shape is cleared and moved; the outlines are drawn relative.
      private static function FillShape(param1:Shape, param2:Array, param3:uint, param4:Number, param5:BitmapData, param6:Matrix) : void
      {
         var g:Graphics = param1.graphics;
         g.clear();
         if (param2.length == 0)
         {
            return;
         }
         var a:Array = param2[0];
         var ox:Number = a[0];
         var oy:Number = a[1];
         param1.x = ox;
         param1.y = oy;
         var rel:Array = [];
         var i:int = 0;
         while (i < param2.length)
         {
            var p:Array = param2[i];
            var q:Array = new Array(p.length);
            var k:int = 0;
            while (k + 1 < p.length)
            {
               q[k] = p[k] - ox;
               q[k + 1] = p[k + 1] - oy;
               k += 2;
            }
            rel.push(q);
            i++;
         }
         var mm:Matrix = null;
         if (param5 != null && param6 != null)
         {
            mm = param6.clone();
            mm.translate(-ox, -oy);
         }
         FillPaths(g, rel, param3, param4, param5, mm);
      }

      // The outlines of a set (as Outlines makes them) that show, in view space.
      private function ViewPolys(param1:Array) : Array
      {
         var out:Array = [];
         var i:int = 0;
         while (param1 != null && i < param1.length)
         {
            var vp:Array = this.ViewPoly(param1[i].p, param1[i].b);
            if (vp != null)
            {
               out.push(vp);
            }
            i++;
         }
         return out;
      }

      // An outline (texture xy) in view space, cut to the view (Sutherland-Hodgman);
      // null when none of it shows.
      private function ViewPoly(param1:Array, param2:Array) : Array
      {
         var seen:int = this.BoxSeen(param2);
         if (seen == 0)
         {
            return null;
         }
         var s:Number = this.mapScale;
         var p:Array = [];
         var k:int = 0;
         while (k + 1 < param1.length)
         {
            var x:Number = Number(param1[k]);
            var y:Number = Number(param1[k + 1]);
            // A point that is not a number: Ruffle leaves it out, the game's Scaleform
            // draws it at the corner (0, 0). Wedges from the corner to the provinces
            // were seen in game 2026-11-14; such points are left out here and counted.
            if (isNaN(x) || isNaN(y) || !isFinite(x) || !isFinite(y))
            {
               this.mapBad++;
            }
            else
            {
               p.push(this.offX + x * s, this.offY + y * s);
            }
            k += 2;
         }
         if (seen == 1)
         {
            p = ClipSide(p, 0, 0, 1);
            p = ClipSide(p, 0, MAP_W, -1);
            p = ClipSide(p, 1, 0, 1);
            p = ClipSide(p, 1, MAP_H, -1);
         }
         return p.length < 6 ? null : p;
      }

      // Keeps the part of a closed outline on one side of x = v (axis 0) or y = v
      // (axis 1): dir 1 keeps >= v, -1 keeps <= v.
      private static function ClipSide(param1:Array, param2:int, param3:Number, param4:int) : Array
      {
         var out:Array = [];
         var n:int = param1.length / 2;
         if (n < 3)
         {
            return out;
         }
         var px:Number = param1[(n - 1) * 2];
         var py:Number = param1[(n - 1) * 2 + 1];
         var pIn:Boolean = ((param2 == 0 ? px : py) - param3) * param4 >= 0;
         var i:int = 0;
         while (i < n)
         {
            var cx:Number = param1[i * 2];
            var cy:Number = param1[i * 2 + 1];
            var cIn:Boolean = ((param2 == 0 ? cx : cy) - param3) * param4 >= 0;
            if (cIn != pIn)
            {
               var t:Number = param2 == 0 ? (param3 - px) / (cx - px) : (param3 - py) / (cy - py);
               out.push(px + (cx - px) * t, py + (cy - py) * t);
            }
            if (cIn)
            {
               out.push(cx, cy);
            }
            px = cx;
            py = cy;
            pIn = cIn;
            i++;
         }
         return out;
      }

      // A line through texture xy points, cut to the view piece by piece.
      private function StrokeLine(param1:Graphics, param2:Array, param3:Array, param4:Boolean) : void
      {
         if (this.BoxSeen(param3) == 0)
         {
            return;
         }
         var s:Number = this.mapScale;
         var n:int = param2.length / 2;
         var last:int = param4 ? n : n - 1;
         var penX:Number = NaN;
         var penY:Number = NaN;
         var i:int = 0;
         while (i < last)
         {
            var j:int = (i + 1) % n;
            var seg:Array = ClipSeg(this.offX + param2[i * 2] * s, this.offY + param2[i * 2 + 1] * s, this.offX + param2[j * 2] * s, this.offY + param2[j * 2 + 1] * s);
            if (seg != null)
            {
               if (seg[0] != penX || seg[1] != penY)
               {
                  param1.moveTo(seg[0], seg[1]);
               }
               param1.lineTo(seg[2], seg[3]);
               penX = seg[2];
               penY = seg[3];
            }
            i++;
         }
      }

      // The part of a segment inside the view (Liang-Barsky), or null.
      private static function ClipSeg(param1:Number, param2:Number, param3:Number, param4:Number) : Array
      {
         var t0:Number = 0;
         var t1:Number = 1;
         var dx:Number = param3 - param1;
         var dy:Number = param4 - param2;
         var p:Array = [-dx, dx, -dy, dy];
         var q:Array = [param1, MAP_W - param1, param2, MAP_H - param2];
         var i:int = 0;
         while (i < 4)
         {
            if (p[i] == 0)
            {
               if (q[i] < 0)
               {
                  return null;
               }
            }
            else
            {
               var t:Number = q[i] / p[i];
               if (p[i] < 0)
               {
                  if (t > t1) return null;
                  if (t > t0) t0 = t;
               }
               else
               {
                  if (t < t0) return null;
                  if (t < t1) t1 = t;
               }
            }
            i++;
         }
         return [param1 + dx * t0, param2 + dy * t0, param1 + dx * t1, param2 + dy * t1];
      }

      private function DashedLine(param1:Graphics, param2:Number, param3:Number, param4:Number, param5:Number, param6:Number) : void
      {
         var full:Array = ClipSeg(param2, param3, param4, param5);
         if (full == null)
         {
            return;
         }
         var x0:Number = Number(full[0]);
         var y0:Number = Number(full[1]);
         var dx:Number = Number(full[2]) - x0;
         var dy:Number = Number(full[3]) - y0;
         var len:Number = Math.sqrt(dx * dx + dy * dy);
         if (len < 0.5)
         {
            return;
         }
         var t:Number = 0;
         while (t < len)
         {
            var t2:Number = Math.min(len, t + param6 * 0.6);
            param1.moveTo(x0 + dx * t / len, y0 + dy * t / len);
            param1.lineTo(x0 + dx * t2 / len, y0 + dy * t2 / len);
            t += param6;
         }
      }

      private function Ring(param1:Graphics, param2:Number, param3:Number, param4:Number) : void
      {
         if (param2 < param4 || param3 < param4 || param2 > MAP_W - param4 || param3 > MAP_H - param4)
         {
            return;
         }
         param1.moveTo(param2 + param4, param3);
         var k:int = 1;
         while (k <= 16)
         {
            var a:Number = k / 16 * Math.PI * 2;
            param1.lineTo(param2 + Math.cos(a) * param4, param3 + Math.sin(a) * param4);
            k++;
         }
      }

      // The key, over the map's lower left corner, one a row: the sides in view, each its
      // colour and its name, then the front, ground only claimed and the roads' colours.
      private function DrawKey() : void
      {
         if (this.mapKey == null)
         {
            return;
         }
         // the sides on screen only, each once (it has many outlines); a player asked
         // 2026-11-15: the key covered too much of the map
         var rows:Array = [];
         var r:int = 0;
         while (r < this.regions.length)
         {
            if (rows.indexOf(this.regions[r].faction) < 0 && this.BoxSeen(this.regions[r].b) > 0)
            {
               rows.push(this.regions[r].faction);
            }
            r++;
         }
         rows.sort(Array.NUMERIC);
         var drawn:String = (this.keyOpen ? "open:" : "shut:") + (this.easy ? "easy:" : "") + rows.join(",") + ":" + this.factions.join(",") + ":" +
                            this.roadsColoured + ":" + this.borders.length;
         if (drawn == this.keyDrawn)
         {
            return;  // the same rows (it is drawn after every move)
         }
         this.keyDrawn = drawn;
         while (this.mapKey.numChildren > 0)
         {
            this.mapKey.removeChildAt(0);
         }
         var g:Graphics = this.mapKey.graphics;
         g.clear();
         if (rows.length == 0)
         {
            return;  // nothing coloured in view
         }
         var w:Number;
         var h:Number = 24;
         if (!this.keyOpen)
         {
            // shut: a small tab (K, or a click on it, opens it)
            var tab:TextField = this.KeyText(6, 1, 24, "K) Key", this.easy ? 16 : 14);
            w = Math.max(90, tab.textWidth + 18);
            FillPaths(g, [[0, 0, w, 0, w, h, 0, h]], 0, 0.8, null, null);
         }
         else
         {
            var labels:Array = [];
            r = 0;
            while (r < rows.length)
            {
               labels.push(this.FactionName(int(rows[r])));
               r++;
            }
            var front:int = -1;  // the rows after the sides, -1 when there is none
            var pale:int = -1;
            var roads:int = -1;
            r = 0;
            while (r < this.borders.length && front < 0)
            {
               if (this.borders[r].kind == 2)
               {
                  front = labels.push("The front") - 1;
               }
               r++;
            }
            r = 0;
            while (r < this.regions.length && pale < 0)
            {
               if (this.regions[r].pale == true)
               {
                  pale = labels.push("Claimed, not held") - 1;
               }
               r++;
            }
            if (this.roadsColoured)
            {
               roads = labels.push("Our roads / dangerous") - 1;
            }
            // lower rows when there are so many that they would not fit the map
            var lineH:Number = Math.min(this.easy ? 24 : 20, Math.floor((MAP_H - 26) / labels.length));
            var size:Number = Math.min(this.easy ? 16 : 14, lineH - 5);
            h = labels.length * lineH + 10;
            w = 90;
            r = 0;
            while (r < labels.length)
            {
               var t:TextField = this.KeyText(28, 5 + r * lineH + (lineH - size * 1.2) / 2 - 2, lineH + 4, String(labels[r]), size);
               w = Math.max(w, t.textWidth + 42);
               r++;
            }
            FillPaths(g, [[0, 0, w, 0, w, h, 0, h]], 0, 0.8, null, null);
            var side:Number = Math.min(14, lineH - 4);
            r = 0;
            while (r < labels.length)
            {
               var y:Number = 5 + r * lineH + (lineH - side) / 2;
               var box:Array = [[8, y, 8 + side, y, 8 + side, y + side, 8, y + side]];
               if (r == front)
               {
                  g.lineStyle(2.5, this.hud, 1, false, "none");
                  g.moveTo(8, y + side / 2);
                  g.lineTo(8 + side, y + side / 2);
               }
               else if (r == pale)
               {
                  g.lineStyle(1, this.hud, 0.5, false, "none");
                  FillPaths(g, box, this.hud, PALE_ALPHA, null, null);
               }
               else if (r == roads)
               {
                  g.lineStyle(2.5, ROAD_OURS, 1, false, "none");
                  g.moveTo(8, y + side * 0.25);
                  g.lineTo(8 + side, y + side * 0.25);
                  g.lineStyle(2.5, ROAD_DANGER, 1, false, "none");
                  g.moveTo(8, y + side * 0.8);
                  g.lineTo(8 + side, y + side * 0.8);
               }
               else
               {
                  var f:int = int(rows[r]);
                  g.lineStyle(1.5, this.FactionColour(f), 1, false, "none");
                  FillPaths(g, box, this.FactionColour(f), FILL_ALPHA + 0.2, null, null);
               }
               r++;
            }
            g.lineStyle();
         }
         this.mapKey.x = MAP_X + 8;
         this.mapKey.y = MAP_Y + MAP_H - 8 - h;
      }

      private function KeyText(param1:Number, param2:Number, param3:Number, param4:String, param5:Number) : TextField
      {
         var t:TextField = this.MakeText(param1, param2, 240, param3, false, param5);
         if (!this.easy)
         {
            t.textColor = this.hud;  // the key is not tinted as a whole (the sides' colours)
         }
         GlobalFunc.SetText(t, param4, false);
         this.mapKey.addChild(t);
         return t;
      }

      // K or a click on the key: shut it to a tab, or open it again.
      private function ToggleKey() : void
      {
         this.keyOpen = !this.keyOpen;
         this.DrawKey();
         this.SendOptions();
      }

      // ---- markers

      // The game's markers (or plain shapes if the Pip-Boy's page did not load), names
      // over the sectors when close enough, and you.
      private function DrawMarks() : void
      {
         while (this.mapIcons.numChildren > 0)
         {
            this.mapIcons.removeChildAt(0);
         }
         this.marks = [];
         this.clearOrder = null;
         this.pulse = [];
         var zones:Array = this.layers[0];
         var i:int = 0;
         while (i < zones.length)
         {
            var z:Array = zones[i];
            var flags:int = int(z[6]);
            var name:String = this.Caps(String(z[1]));
            if ((flags & 1) && Number(z[7]) >= 1)
            {
               name += "  (" + Math.round(Number(z[7])) + ")";
            }
            // a settlement of the same name has it written already (a sector with men shows their number)
            var named:Boolean = false;
            var sn:int = 0;
            while (sn < this.layers[1].length && !named)
            {
               named = PlainName(String(this.layers[1][sn][1])) == PlainName(String(z[1]));
               sn++;
            }
            if (!named || (flags & 1) != 0 || this.selected == "0:" + i)
            {
               this.AddLabel(0, i, Number(z[2]), Number(z[3]), name, this.selected == "0:" + i, this.sectorUnderIcon[PlainName(String(z[1]))] == true ? 14 : 0, (flags & 9) != 0 ? 2 : 4, 0);
            }
            if (flags & (4 | 64))  // under attack or fighting
            {
               this.AddMark(0, i, Number(z[2]), Number(z[3]), "", String(z[1]) + ((flags & 4) ? ": under attack" : ": fighting"), 0.6, true);
            }
            i++;
         }
         var s:Array = this.layers[1];
         i = 0;
         while (i < s.length)
         {
            var f:int = int(s[i][4]);
            this.AddMark(1, i, Number(s[i][2]), Number(s[i][3]), (f & 2) ? "RaiderSettlementMarker" : (f & 1) ? "SettlementMarker" : "PotentialVassalSettlementMarker", String(s[i][1]), SETTLEMENT_ICON, (f & 4) != 0);
            this.AddLabel(1, i, Number(s[i][2]), Number(s[i][3]), String(s[i][1]), this.selected == "1:" + i, 20, (f & 1) ? 1 : 3, 0);
            i++;
         }
         var p:Array = this.layers[4];
         i = 0;
         while (i < p.length)
         {
            // ours under the Minutemen's own icon (as You and What Army 2's camps), theirs
            // by who they are (the Pip-Boy has no Gunner icon: a military base); seen in
            // game 2026-11-15: the small icons read as a dot
            var who:String = String(p[i][4]);
            var ours:Boolean = who == "";
            var icon:String = ours ? "MinutemenMarker" : who == "gunners" ? "MilitaryBaseMarker" : who == "raiders" || who == "forged" ? "RaiderSettlementMarker" : "EncampmentMarker";
            this.AddMark(4, i, Number(p[i][2]), Number(p[i][3]), icon, String(p[i][1]) + (ours ? "" : " (" + this.NiceFaction(who) + ")"), SITE_ICON, false);
            i++;
         }
         var r:Array = this.layers[3];
         i = 0;
         while (i < r.length)
         {
            var type:int = int(r[i][6]);
            this.AddMark(3, i, Number(r[i][1]), Number(r[i][2]), type == 1 ? "MinutemenMarker" : type == 2 ? "JunkyardMarker" : "FarmMarker",
               type == 1 ? "Army #" + r[i][0] : type == 2 ? "Construction convoy" : "Convoy #" + r[i][0], type == 1 ? 0.85 : 0.6, false);
            i++;
         }
         var b:Array = this.layers[2];
         i = 0;
         while (i < b.length)
         {
            this.AddMark(2, i, Number(b[i][1]), Number(b[i][2]), "", "Battle at " + String(b[i][7]), 0.6, true);
            i++;
         }
         this.AddRestoreMarks();
         this.AddMark(-1, 0, this.playerX, this.playerY, "PlayerLocMarker", "You", 0.9, false);
         i = 0;
         while (this.easy && i < this.marks.length)  // the names are cream: the icons tinted one by one
         {
            if (!this.marks[i].label)
            {
               this.Paint(this.marks[i].clip as Sprite, this.Tint(1));
            }
            i++;
         }
         this.PlaceMarks();
      }

      // Places being restored (SetRestoreMarks "x,y,state;..." in world units, sent after
      // ShowMap): a word under the place's name, and the pulsing ring while the crew is
      // at work. Kept here so they come back with every rebuild of the markers; not
      // clickable (layer -3: PickAt takes layers 0 and up only).
      private var restoreRows:Array = [];
      private var restoreKey:String = "";
      private static const RESTORE_WORDS:Array = ["", "Restoring", "Needs materials", "Restored"];

      public function SetRestoreMarks(param1:String) : void
      {
         var src:String = param1 == null ? "" : param1;
         if (src == this.restoreKey)
         {
            return;  // nothing new: the markers stay as they are
         }
         this.restoreKey = src;
         this.restoreRows = [];
         var rows:Array = src == "" ? [] : src.split(";");
         var k:int = 0;
         while (k < rows.length)
         {
            var n:Array = String(rows[k]).split(",");
            if (n.length >= 3)
            {
               var x:Number = Number(n[0]);
               var y:Number = Number(n[1]);
               var st:int = int(Number(n[2]));
               if (isFinite(x) && isFinite(y) && st >= 1 && st <= 3)
               {
                  this.restoreRows.push([x, y, st]);
               }
            }
            k++;
         }
         if (this.mapMode && this.mapIcons != null)
         {
            this.DrawMarks();
         }
      }

      private function AddRestoreMarks() : void
      {
         var i:int = 0;
         while (i < this.restoreRows.length)
         {
            var r:Array = this.restoreRows[i];
            var st:int = int(r[2]);
            // under the place's name (names sit 20 px below the point), always shown, a
            // high rank so other names give way to it
            this.AddLabel(-3, i, Number(r[0]), Number(r[1]), String(RESTORE_WORDS[st]), st == 1, 34, 1, 0);
            if (st == 1)
            {
               var clip:Sprite = new Sprite();
               var ring:Shape = new Shape();
               ring.graphics.lineStyle(2, 0xFFFFFF, 1);
               this.Ring(ring.graphics, 16, 16, 16);
               ring.x = -16;
               ring.y = -16;
               clip.addChild(ring);
               clip.mouseEnabled = false;
               clip.mouseChildren = false;
               this.pulse.push(ring);
               this.mapIcons.addChild(clip);
               var at:Point = this.W2T(Number(r[0]), Number(r[1]));
               this.marks.push({"layer": -3, "index": i, "tx": at.x, "ty": at.y, "clip": clip, "label": false});
            }
            i++;
         }
      }

      // The game's places (DPLC:Plugin.MapSites "name|x|y|kind|holder|role|stage") with
      // the Pip-Boy's own icon for each, and their names when close enough. Built again
      // only when the list changes (param1 null: again as it is, once the icons load).
      // A place on one of our settlements is left to the settlement's marker; a name
      // already on the map (a sector, a settlement) is not written twice.
      private function BuildSites(param1:Array) : void
      {
         if (this.mapSiteIcons == null)
         {
            return;
         }
         if (param1 != null)
         {
            var rows:Array = [];
            var k:int = 0;
            while (k < param1.length)
            {
               rows.push(Str(param1[k]));
               k++;
            }
            var key:String = rows.join("\n");
            if (key == this.siteKey)
            {
               return;
            }
            this.siteKey = key;
            this.sites = [];
            k = 0;
            while (k < rows.length)  // 25 places a line, joined by ';'
            {
               var group:Array = String(rows[k]).split(";");
               var gi:int = 0;
               while (gi < group.length)
               {
                  if (String(group[gi]) != "")
                  {
                     this.sites.push(String(group[gi]).split("|"));
                  }
                  gi++;
               }
               k++;
            }
         }
         while (this.mapSiteIcons.numChildren > 0)
         {
            this.mapSiteIcons.removeChildAt(0);
         }
         // Seen in game 2026-11-14: "Starlight Drive-In" and "Starlight Drive In", Jamaica
         // Plain twice: names are compared without spaces and marks, and a place near a
         // settlement of the same name or within SITE_ON_SETTLEMENT is the settlement.
         var sectorNames:Object = {};
         var settlementNames:Object = {};
         var rowsL:Array = this.layers[0];
         var r:int = 0;
         while (r < rowsL.length)
         {
            sectorNames[PlainName(String(rowsL[r][1]))] = true;
            r++;
         }
         var settlements:Array = this.layers[1];
         r = 0;
         while (r < settlements.length)
         {
            settlementNames[PlainName(String(settlements[r][1]))] = true;
            r++;
         }
         this.sectorUnderIcon = {};
         this.mapStatSites = 0;
         // AddMark and AddLabel fill the marker list in use: the places' own, for now
         var keepIcons:Sprite = this.mapIcons;
         var keepMarks:Array = this.marks;
         this.mapIcons = this.mapSiteIcons;
         this.siteMarks = [];
         this.clearOrder = null;
         this.marks = this.siteMarks;
         var i:int = 0;
         while (i < this.sites.length)
         {
            var s:Array = this.sites[i];
            i++;
            if (s.length < 5)
            {
               continue;
            }
            var x:Number = Number(s[1]);
            var y:Number = Number(s[2]);
            var name:String = String(s[0]);
            var plain:String = PlainName(name);
            var onSettlement:Boolean = plain != "" && settlementNames[plain] == true;
            var n:int = 0;
            while (n < settlements.length && !onSettlement)
            {
               var dx:Number = Number(settlements[n][2]) - x;
               var dy:Number = Number(settlements[n][3]) - y;
               onSettlement = dx * dx + dy * dy < SITE_ON_SETTLEMENT * SITE_ON_SETTLEMENT;
               n++;
            }
            if (onSettlement)
            {
               continue;
            }
            var kind:int = int(s[3]);
            var holder:String = String(s[4]);
            var role:String = s.length > 5 ? String(s[5]) : "";
            var fog:Boolean = holder == "unknown" || name == "?";
            var tip:String = fog ? "Unknown territory" : name + ": " + (holder == "" ? "nobody holds it" : this.NiceFaction(holder)) + (role != "" && role != "none" ? " (" + role + ")" : "");
            this.AddMark(-2, i - 1, x, y, fog ? "__FOG__" : (kind >= 0 && kind < MARKER_TYPES.length ? String(MARKER_TYPES[kind]) : ""), tip, SITE_ICON, false);
            this.mapStatSites++;
            this.marks[this.marks.length - 1].sec = plain != "" && sectorNames[plain] == true;
            if (!fog)
            {
               if (plain != "" && sectorNames[plain] == true)
               {
                  this.sectorUnderIcon[plain] = true;  // the sector's own name goes under the icon
               }
               else
               {
                  this.AddLabel(-2, i - 1, x, y, name, false, 14, 6, SITE_NAMES_FROM);
               }
            }
         }
         this.mapIcons = keepIcons;
         this.marks = keepMarks;
      }

      private function FindSiteByName(param1:String) : int
      {
         if (param1 == "" || param1 == "?")
         {
            return -1;
         }
         var i:int = 0;
         while (i < this.sites.length)
         {
            if (String(this.sites[i][0]) == param1)
            {
               return i;
            }
            i++;
         }
         return -1;
      }

      private function RenderSiteCard(param1:int) : void
      {
         if (param1 < 0 || param1 >= this.sites.length)
         {
            return;
         }
         var s:Array = this.sites[param1];
         var name:String = String(s[0]);
         var holder:String = s.length > 4 ? String(s[4]) : "";
         var role:String = s.length > 5 ? String(s[5]) : "";
         var stageNum:int = s.length > 6 ? int(s[6]) : 0;
         var text:String;
         if (holder == "unknown" || name == "?")
         {
            text = "Unknown territory\nScout nearby, build a watchpost or send spies.\n";
         }
         else
         {
            text = name + "\nHeld by: " + (holder == "" ? "nobody" : this.NiceFaction(holder)) + "\n";
            if (role == "camp")
            {
               text += "A Minutemen camp (You and What Army 2).\n";
            }
            else if (role != "" && role != "none")
            {
               if (stageNum == 0)
               {
                  text += "Could be: " + role + "\n";
               }
               else
               {
                  text += "Role: " + role + "\nBuilt up: stage " + stageNum + "\n";
               }
            }
         }
         if (s.length > 7 && String(s[7]) != "")
         {
            text += String(s[7]) + "\n";
         }
         this.FillInfo(text + "\nPick ground or a marker to see it.");
      }

      // A place's card in the info panel, from what MapSites said of it; notifies Papyrus
      // to clear stale selection / Enter button and keeps the site across async redraws.
      private function ShowSiteCard(param1:int) : void
      {
         if (param1 < 0 || param1 >= this.sites.length)
         {
            return;
         }
         this.viewedSite = param1;
         this.viewedSiteName = String(this.sites[param1][0]);
         var hadSel:Boolean = this.selected != "" || this.selBorders.length > 0;
         this.selected = "";
         this.selBorders = [];
         this.RenderSiteCard(param1);
         if (hadSel)
         {
            this.marksKey = "";
            this.DrawMarks();
            this.Redraw();
         }
         this.Send(15, Math.min(998, param1));
      }

      private var sectorUnderIcon:Object = {};
      private static const SITE_ON_SETTLEMENT:Number = 2500;
      private static const ICON_CLEAR:Number = 16;  // the one step aside for a pair that never separates
      // icon size: seen in game 2026-11-14, they looked small beside the Pip-Boy's own
      private static const SITE_ICON:Number = 0.85;
      private static const SETTLEMENT_ICON:Number = 1.0;

      private static function PlainName(param1:String) : String  // "Starlight Drive-In" -> "STARLIGHTDRIVEIN"
      {
         var up:String = param1.toUpperCase();
         var out:String = "";
         var i:int = 0;
         while (i < up.length)
         {
            var c:Number = up.charCodeAt(i);
            if ((c >= 65 && c <= 90) || (c >= 48 && c <= 57))
            {
               out += up.charAt(i);
            }
            i++;
         }
         return out;
      }

      private function NiceFaction(param1:String) : String
      {
         if (NAMES.hasOwnProperty(param1))
         {
            return String(NAMES[param1]);
         }
         return param1.length > 0 ? param1.charAt(0).toUpperCase() + param1.substr(1) : "";
      }

      // A name on the map: param7 = pixels below the point, param8 = rank when names
      // would overlap (lower wins), param9 = the zoom it shows from. Easy reading: bigger, on
      // a dark plate of its own, a little lower so that the plate clears the icon (and the
      // word under a place being restored clears the place's name).
      private function AddLabel(param1:int, param2:int, param3:Number, param4:Number, param5:String, param6:Boolean, param7:Number, param8:int, param9:Number) : void
      {
         var wide:Number = this.easy ? 320 : 220;
         var high:Number = this.easy ? 22 : 18;
         var below:Number = this.easy && param7 > 0 ? param7 + (param1 == -3 ? 15 : 6) : param7;
         var t:TextField = this.MakeText(0, 0, wide, high + 4, false, (param1 == 0 ? 13 : 12) + (this.easy ? 2 : 0));
         GlobalFunc.SetText(t, param1 == 0 ? param5 : this.Caps(param5), false);
         t.alpha = param6 || this.easy ? 1 : param1 == 0 ? 0.85 : 0.7;
         var holder:Sprite = new Sprite();
         t.x = -wide / 2;
         t.y = -9 + below;
         var fmt:TextFormat = t.defaultTextFormat;
         fmt.align = "center";
         t.defaultTextFormat = fmt;
         t.setTextFormat(fmt);
         var w:Number = Math.min(wide, t.textWidth + (this.easy ? 12 : 8));
         if (this.easy)
         {
            var plate:Shape = new Shape();
            FillShape(plate, [[-w / 2, below - 9, w / 2, below - 9, w / 2, below - 9 + high, -w / 2, below - 9 + high]], 0, 0.7, null, null);
            holder.addChild(plate);
         }
         holder.addChild(t);
         holder.mouseChildren = false;
         holder.mouseEnabled = false;
         this.mapIcons.addChild(holder);
         var at:Point = this.W2T(param3, param4);
         this.marks.push({"layer": param1, "index": param2, "tx": at.x, "ty": at.y, "clip": holder, "label": true,
                          "w": w, "h": high, "dy": below, "rank": param6 ? 0 : param8, "zoom": param6 ? 0 : param9});
      }

      private function AddMark(param1:int, param2:int, param3:Number, param4:Number, param5:String, param6:String, param7:Number, param8:Boolean) : void
      {
         var clip:Sprite = new Sprite();
         var icon:DisplayObject = null;
         if (param5 == "__FOG__")
         {
            var fsh:Shape = new Shape();
            FillPaths(fsh.graphics, [[-4, -8, 4, -8, 8, -4, 8, 4, 4, 8, -4, 8, -8, 4, -8, -4]], 0x38383C, 0.95, null, null);
            fsh.graphics.lineStyle(1.5, 0x6E6E74, 0.95, false, "none");
            fsh.graphics.moveTo(-4, -8);
            fsh.graphics.lineTo(4, -8);
            fsh.graphics.lineTo(8, -4);
            fsh.graphics.lineTo(8, 4);
            fsh.graphics.lineTo(4, 8);
            fsh.graphics.lineTo(-4, 8);
            fsh.graphics.lineTo(-8, 4);
            fsh.graphics.lineTo(-8, -4);
            fsh.graphics.lineTo(-4, -8);
            var ft:TextField = this.MakeText(-10, -10, 20, 20, false, 14);
            var ffmt:TextFormat = ft.defaultTextFormat;
            ffmt.align = "center";
            ffmt.color = 0xD0D0D8;
            ft.defaultTextFormat = ffmt;
            ft.setTextFormat(ffmt);
            GlobalFunc.SetText(ft, "?", false);
            ft.textColor = 0xD0D0D8;
            var fsp:Sprite = new Sprite();
            fsp.addChild(fsh);
            fsp.addChild(ft);
            fsp.mouseEnabled = false;
            fsp.mouseChildren = false;
            icon = fsp;
         }
         else if (param5 != "" && this.iconDomain != null && this.iconDomain.hasDefinition(param5))
         {
            try
            {
               var cls:Class = this.iconDomain.getDefinition(param5) as Class;
               var mc:MovieClip = new cls() as MovieClip;
               try
               {
                  mc.gotoAndStop("Discovered");
               }
               catch (e1:Error)
               {
                  mc.gotoAndStop(1);
               }
               mc.scaleX = mc.scaleY = param7;
               icon = mc;
            }
            catch (e2:Error)
            {
               icon = null;
            }
         }
         if (icon == null)  // a plain shape: a cross for a battle, a triangle for an attack, else a diamond
         {
            var sh:Shape = new Shape();
            var g:Graphics = sh.graphics;
            g.lineStyle(param1 == 2 ? 3 : 2, 0xFFFFFF, 1);
            if (param1 == 2)
            {
               g.moveTo(-8, -8);
               g.lineTo(8, 8);
               g.moveTo(8, -8);
               g.lineTo(-8, 8);
            }
            else if (param1 == 0)
            {
               g.moveTo(0, -9);
               g.lineTo(9, 7);
               g.lineTo(-9, 7);
               g.lineTo(0, -9);
               g.moveTo(0, -3);
               g.lineTo(0, 2);
            }
            else
            {
               FillPaths(g, [[0, -7, 7, 0, 0, 7, -7, 0]], 0xFFFFFF, param1 == -1 ? 1 : 0.4, null, null);
            }
            icon = sh;
         }
         clip.addChild(icon);
         if (param8)  // under attack, a battle: a ring that pulses
         {
            var ring:Shape = new Shape();
            ring.graphics.lineStyle(2, 0xFFFFFF, 1);
            this.Ring(ring.graphics, 16, 16, 16);
            ring.x = -16;
            ring.y = -16;
            clip.addChild(ring);
            this.pulse.push(ring);
         }
         if (this.selected == param1 + ":" + param2 && param1 != 0)
         {
            var box:Shape = new Shape();
            box.graphics.lineStyle(2, 0xFFFFFF, 1);
            box.graphics.moveTo(-15, -15);
            box.graphics.lineTo(15, -15);
            box.graphics.lineTo(15, 15);
            box.graphics.lineTo(-15, 15);
            box.graphics.lineTo(-15, -15);
            clip.addChild(box);
         }
         clip.buttonMode = param1 >= 0 || param1 == -2;
         var me:Workshop_CaravanMenu = this;
         var tip:String = param6;
         clip.addEventListener(MouseEvent.ROLL_OVER, function(e:MouseEvent):void { me.ShowTip(tip, clip); });
         clip.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.mapTip.visible = false; });
         this.mapIcons.addChild(clip);
         var at:Point = this.W2T(param3, param4);
         this.marks.push({"layer": param1, "index": param2, "tx": at.x, "ty": at.y, "clip": clip, "label": false, "fog": param5 == "__FOG__", "sec": false});
      }

      private function ShowTip(param1:String, param2:Sprite) : void
      {
         GlobalFunc.SetText(this.mapTip, param1, false);
         this.mapTip.x = Math.min(MAP_W - 300, param2.x + 14);
         this.mapTip.y = Math.max(0, param2.y - 26);
         this.mapTip.visible = true;
      }

      // Fixed icons (settlements 1, posts 4, places -2) compete for room; moving or special
      // marks (you -1, sectors 0, battles 2, convoys 3, restore rings -3) neither hide nor
      // are hidden. Two fixed icons closer than ICON_HIDE_DIST pixels at this zoom: the
      // better ranked stays, the other is hidden (its name too). Rank, lower wins: picked,
      // settlement, post, place named like a sector, other place, unknown place; a tie
      // goes by list order. Pair that still overlap at MAX_SCALE: from SITE_NAMES_FROM the
      // second stands one ICON_CLEAR step to the right. The result depends on the zoom
      // only, so it is worked out again only when the zoom or the marks change.
      private function ClearIcons(param1:Array) : void
      {
         if (this.clearOrder != null && this.clearScale == this.mapScale)
         {
            return;
         }
         var s:Number = this.mapScale;
         var i:int;
         if (this.clearOrder == null)
         {
            this.clearOrder = [];
            i = 0;
            while (i < param1.length)
            {
               var c:Object = param1[i];
               if (!c.label && (c.layer == 1 || c.layer == 4 || c.layer == -2))
               {
                  var rank:int = 1;
                  if (this.selected == c.layer + ":" + c.index)
                  {
                     rank = 0;
                  }
                  else if (c.layer == 4)
                  {
                     rank = 2;
                  }
                  else if (c.layer == -2)
                  {
                     rank = c.fog ? 5 : c.sec ? 3 : 4;
                  }
                  this.clearOrder.push({"m": c, "key": rank * 10000 + i});
               }
               i++;
            }
            this.clearOrder.sortOn("key", Array.NUMERIC);
         }
         this.clearScale = s;
         this.clearState = {};
         var kept:Array = [];  // [x, y, isAside, hasAside]
         var half:Number = ICON_HIDE_DIST * ICON_HIDE_DIST;
         i = 0;
         while (i < this.clearOrder.length)
         {
            var e:Object = this.clearOrder[i].m;
            var px:Number = e.tx * s;
            var py:Number = e.ty * s;
            var hit:int = -1;
            var j:int = 0;
            while (j < kept.length && hit < 0)
            {
               var dx:Number = px - Number(kept[j][0]);
               var dy:Number = py - Number(kept[j][1]);
               if (dx * dx + dy * dy < half)
               {
                  hit = j;
               }
               j++;
            }
            var key:String = e.layer + ":" + e.index;
            if (hit < 0)
            {
               kept.push([px, py, 0, 0]);
            }
            else
            {
               var ok:Boolean = false;
               var ex:Number = px - Number(kept[hit][0]);
               var ey:Number = py - Number(kept[hit][1]);
               // still on top of each other at the closest zoom: one step aside, never more
               if (s >= SITE_NAMES_FROM && kept[hit][2] == 0 && kept[hit][3] == 0
                  && Math.sqrt(ex * ex + ey * ey) * MAX_SCALE / s < ICON_HIDE_DIST)
               {
                  ok = true;
                  j = 0;
                  while (j < kept.length && ok)
                  {
                     var fx:Number = px + ICON_CLEAR - Number(kept[j][0]);
                     var fy:Number = py - Number(kept[j][1]);
                     ok = fx * fx + fy * fy >= half;
                     j++;
                  }
               }
               if (ok)
               {
                  kept[hit][3] = 1;
                  kept.push([px + ICON_CLEAR, py, 1, 0]);
                  this.clearState[key] = 2;
               }
               else
               {
                  this.clearState[key] = 1;
               }
            }
            i++;
         }
      }

      private var clearOrder:Array = null;  // fixed icons by rank; null: marks changed
      private var clearScale:Number = -1;
      private var clearState:Object = {};  // "layer:index" -> 1 hidden, 2 one step aside
      private static const ICON_HIDE_DIST:Number = 20;  // icons that only touch are fine, a pile is not

      // Markers follow the map and hide outside it. Names show from their zoom (a
      // picked one always); where two would overlap, the better ranked one stays
      // (picked, our settlements, held or front sectors, other settlements, sectors).
      private function PlaceMarks() : void
      {
         var names:Array = [];
         var all:Array = CopyOf(this.marks);
         var sm:int = 0;
         while (sm < this.siteMarks.length)
         {
            all.push(this.siteMarks[sm]);
            sm++;
         }
         // an icon always stands at its own place; where two fixed icons overlap at this zoom
         // the better ranked one is shown (see ClearIcons)
         this.ClearIcons(all);
         var k:int = 0;
         while (k < all.length)
         {
            var m:Object = all[k];
            var clip:Sprite = m.clip as Sprite;
            var cst:int = int(this.clearState[m.layer + ":" + m.index]);  // 0 shown, 1 hidden, 2 one step aside
            clip.x = this.offX + m.tx * this.mapScale + (cst == 2 ? ICON_CLEAR : 0);
            clip.y = this.offY + m.ty * this.mapScale;
            var inside:Boolean = clip.x >= 6 && clip.y >= 6 && clip.x <= MAP_W - 6 && clip.y <= MAP_H - 6;
            if (cst == 1)
            {
               inside = false;  // the icon and its name give way
            }
            if (m.label)
            {
               if (inside && this.mapScale >= m.zoom)
               {
                  names.push(m);
               }
               inside = false;
            }
            clip.visible = inside;
            k++;
         }
         if (this.lowDetail)
         {
            return;  // no names while it is dragged
         }
         names.sortOn("rank", Array.NUMERIC);
         var taken:Array = [];
         k = 0;
         while (k < names.length)
         {
            var n:Object = names[k];
            var c:Sprite = n.clip as Sprite;
            var x0:Number = c.x - n.w / 2;
            var y0:Number = c.y - 9 + n.dy;
            // the whole name inside the view
            var free:Boolean = x0 >= 0 && y0 >= 0 && x0 + n.w <= MAP_W && y0 + n.h <= MAP_H;
            var j:int = 0;
            while (j < taken.length && free)
            {
               var r:Array = taken[j];
               free = x0 + n.w < r[0] || x0 > r[2] || y0 + n.h < r[1] || y0 > r[3];
               j++;
            }
            if (free)
            {
               taken.push([x0, y0, x0 + n.w, y0 + n.h]);
               c.visible = true;
            }
            k++;
         }
      }

      // ---- moving round

      // The Commonwealth on the texture (texture pixels): the texture's dashed frame,
      // widened south and west to the last map markers (the Glowing Sea runs past the
      // frame: seen in game 2026-11-14, it could not be reached). Seen the same day:
      // zoomed out, black stood either side of the map; the view now stays inside this.
      private static const AREA_X0:Number = 140;
      private static const AREA_Y0:Number = 38;
      private static const AREA_X1:Number = 2010;
      private static const AREA_Y1:Number = 1960;

      private function MinScale() : Number
      {
         return Math.max(MAP_W / (AREA_X1 - AREA_X0), MAP_H / (AREA_Y1 - AREA_Y0));
      }

      private function ApplyView() : void
      {
         var s:Number = this.mapScale;
         this.offX = Math.min(-AREA_X0 * s, Math.max(MAP_W - AREA_X1 * s, this.offX));
         this.offY = Math.min(-AREA_Y0 * s, Math.max(MAP_H - AREA_Y1 * s, this.offY));
         this.mapDirty = true;
         this.viewMovedAt = getTimer();
      }

      private function ZoomAt(param1:Number, param2:Number, param3:Number) : void
      {
         var before:Number = this.mapScale;
         this.mapScale = Math.min(MAX_SCALE, Math.max(this.MinScale(), this.mapScale * param1));
         var f:Number = this.mapScale / before;
         this.offX = param2 - (param2 - this.offX) * f;
         this.offY = param3 - (param3 - this.offY) * f;
         this.ApplyView();
         // Seen in game 2026-11-14: zooming out showed black round what was drawn until
         // it was drawn again. A zoom step is drawn at once; only dragging moves the layer.
         this.viewMovedAt = -100000;
      }

      public function MapZoom(param1:Number) : void
      {
         if (this.planMode)
         {
            this.PlanZoomAt(param1 > 0 ? 1.4 : 1 / 1.4, MAP_W / 2, MAP_H / 2);
            return;
         }
         this.ZoomAt(param1 > 0 ? 1.4 : 1 / 1.4, MAP_W / 2, MAP_H / 2);
      }

      public function MapCentre() : void
      {
         if (this.planMode)  // the whole plan again
         {
            if (!this.planInside)
            {
               this.PlanFitAll();
            }
            return;
         }
         var at:Point = this.W2T(this.playerX, this.playerY);
         this.offX = MAP_W / 2 - at.x * this.mapScale;
         this.offY = MAP_H / 2 - at.y * this.mapScale;
         this.ApplyView();
         this.viewMovedAt = -100000;
      }

      private function MapPan(param1:Number, param2:Number) : void
      {
         this.offX += param1;
         this.offY += param2;
         this.ApplyView();
      }

      private function OnMapDrag(param1:MouseEvent) : void
      {
         if (this.dragFrom == null || !param1.buttonDown)
         {
            return;
         }
         var dx:Number = param1.stageX - this.dragFrom.x;
         var dy:Number = param1.stageY - this.dragFrom.y;
         if (Math.abs(dx) + Math.abs(dy) > 3)
         {
            if (!this.dragged)
            {
               this.mapLightMs = 0;  // timed afresh for each drag (DPLC.log)
            }
            this.dragged = true;
         }
         if (this.dragged)
         {
            this.dragFrom = new Point(param1.stageX, param1.stageY);
            this.MapPan(dx, dy);
         }
      }

      // A click on the map: what is there.
      private function OnMapUp(param1:MouseEvent) : void
      {
         var was:Boolean = this.dragged;
         var down:Boolean = this.dragFrom != null;  // pressed on the map, not on the key over it
         this.dragFrom = null;
         if (was || !down)
         {
            return;
         }
         this.PickAt(this.mapView.mouseX, this.mapView.mouseY);
      }

      private function SiteMatchesSector(param1:Array, param2:String, param3:Number, param4:Number) : Boolean
      {
         if (param2 != "" && PlainName(String(param1[1])) == param2)
         {
            return true;
         }
         var dx:Number = Number(param1[2]) - param3;
         var dy:Number = Number(param1[3]) - param4;
         return dx * dx + dy * dy <= 1000 * 1000;
      }

      private function SectorForSite(param1:int, param2:int) : int
      {
         if (param1 < 0 || param1 >= this.sites.length)
         {
            return -1;
         }
         var s:Array = this.sites[param1];
         var splain:String = PlainName(String(s[0]));
         var sx:Number = Number(s[1]);
         var sy:Number = Number(s[2]);
         var zones:Array = this.layers[0];
         if (param2 >= 0 && param2 < zones.length && this.SiteMatchesSector(zones[param2], splain, sx, sy))
         {
            return param2;
         }
         var zi:int = 0;
         while (zi < zones.length)
         {
            if (this.SiteMatchesSector(zones[zi], splain, sx, sy))
            {
               return zi;
            }
            zi++;
         }
         return -1;
      }

      // A marker close to the point first, then a place icon (deferring to its
      // sector when it sits on a sector centre), then the sector holding the ground
      // there, then a sector whose reach covers it.
      private function PickAt(param1:Number, param2:Number) : void
      {
         var k:int = 0;
         var pick:Object = null;
         var near:Number = 18;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            if (!m.label && m.layer >= 0 && m.clip.visible)  // a hidden icon cannot be picked
            {
               var mx:Number = m.clip.x - param1;  // where it is drawn (an icon moved aside included)
               var my:Number = m.clip.y - param2;
               var md:Number = Math.sqrt(mx * mx + my * my);
               if (md < near)
               {
                  near = md;
                  pick = m;
               }
            }
            k++;
         }
         if (pick != null)
         {
            this.viewedSite = -1;
            this.viewedSiteName = "";
            this.Send(10 + int(pick.layer), int(pick.index));
            return;
         }
         var w:Point = this.T2W((param1 - this.offX) / this.mapScale, (param2 - this.offY) / this.mapScale);
         var item:int = -1;
         if (this.provSide > 0)
         {
            var cx:int = Math.floor((w.x - this.provMin.x) / (this.provMax.x - this.provMin.x) * this.provSide);
            var cy:int = Math.floor((w.y - this.provMin.y) / (this.provMax.y - this.provMin.y) * this.provSide);
            item = this.Cell(this.provItem, cx, cy);
         }
         // a place's icon (seen 2026-11-15: many could not be clicked): its card here
         k = 0;
         near = 16;
         while (k < this.siteMarks.length)
         {
            var sm:Object = this.siteMarks[k];
            if (!sm.label && sm.clip != null && sm.clip.visible)
            {
               var sx:Number = sm.clip.x - param1;
               var sy:Number = sm.clip.y - param2;
               var sd:Number = Math.sqrt(sx * sx + sy * sy);
               if (sd < near)
               {
                  near = sd;
                  pick = sm;
               }
            }
            k++;
         }
         if (pick != null)
         {
            var siteIdx:int = int(pick.index);
            var sectorIdx:int = this.SectorForSite(siteIdx, item);
            if (sectorIdx >= 0)
            {
               this.viewedSite = -1;
               this.viewedSiteName = "";
               this.Send(10, sectorIdx);
               return;
            }
            if (this.viewedSite == siteIdx)
            {
               this.viewedSite = -1;
               this.viewedSiteName = "";
               if (this.lastSummary != "")
               {
                  this.FillInfo(this.lastSummary);
               }
               this.Send(15, Math.min(998, siteIdx));
               return;
            }
            this.ShowSiteCard(siteIdx);
            return;
         }
         if (item >= 0)
         {
            this.viewedSite = -1;
            this.viewedSiteName = "";
            this.Send(10, item);
            return;
         }
         var best:int = -1;
         var bestD:Number = 1e12;
         var zones:Array = this.layers[0];
         var i:int = 0;
         while (i < zones.length)
         {
            var dx:Number = Number(zones[i][2]) - w.x;
            var dy:Number = Number(zones[i][3]) - w.y;
            var d:Number = Math.sqrt(dx * dx + dy * dy);
            if (d <= Number(zones[i][4]) && d < bestD)
            {
               best = i;
               bestD = d;
            }
            i++;
         }
         if (best >= 0)
         {
            this.viewedSite = -1;
            this.viewedSiteName = "";
            this.Send(10, best);
         }
      }

      // Controller and keys on the map: d-pad or arrows pan, A picks what is under the
      // cross in the middle, LT/RT or Q/E zoom (as their button hints say).
      private function MapPad(param1:String) : Boolean
      {
         if (this.planMode)
         {
            return this.PlanPad(param1);
         }
         if (!this.mapMode)
         {
            return false;
         }
         this.mapCross.visible = this.onPad;
         var step:Number = 60;
         if (param1 == "UP")
         {
            this.MapPan(0, step);
         }
         else if (param1 == "DOWN")
         {
            this.MapPan(0, -step);
         }
         else if (param1 == "LEFT")
         {
            this.MapPan(step, 0);
         }
         else if (param1 == "RIGHT")
         {
            this.MapPan(-step, 0);
         }
         else if (param1 == "A")
         {
            this.PickAt(MAP_W / 2, MAP_H / 2);
         }
         else
         {
            return false;
         }
         return true;
      }

      // ---- place plan
      //   root1.ShowPlan(title, info, walls, streets, items, selected, buttons)
      //     a place the Minutemen are restoring, seen from above like a blueprint, from
      //     the game's own data. walls, streets = "cx,cy,hx,hy,h;..." boxes in game units
      //     round the plan's centre (x east, y north; hx, hy half sizes; h the heading in
      //     degrees clockwise from north, the box's own +y along it); streets drawn
      //     fainter, under the walls; both may be empty (an interior: a grid only).
      //     items = "x,y,kind,state;..." (kind 0 a flag by a statue, 1 boards over a
      //     floor hole, 2 a lamp, 3 a painting; state 0 still to do, 1 the crew's job
      //     now, 2 done). selected = an item to zoom on and mark, -1 none. info and
      //     buttons as Show's; the tabs stay.
      //   The whole plan fits the view when it is first shown or the place changes; a
      //   new selected item zooms on it. The wheel, MapZoom(steps) and drag move it;
      //   MapCentre() shows the whole plan again; arrows / d-pad pan, A picks under the
      //   cross. A click on an item zooms on it and sends ("DPLC_Menu", 20, item index);
      //   a click elsewhere zooms in there.
      private static const PLAN_LIST:int = 20;
      //   Doors (ShowPlan's 8th argument, "x,y,things to do inside;"): a click sets the plan's
      //   box (insideX0..Y1) and sends ("DPLC_Menu", 21, door index); Papyrus has the DLL open
      //   the room in the game's UI 3D renderer in that box. Inside, the DLL reads the camera
      //   moves summed here (insideDYaw...) and sends the crew's things' marks back each frame
      //   (InsideMarks); a drag turns the view, the wheel zooms, arrows / d-pad pan; a click on
      //   a thing sends (20, index).
      //   root1.ShowInside(title, info, selected, buttons) draws the page round the room;
      //   ShowPlan or any other page closes it.
      private static const PLAN_DOOR:int = 21;
      // the Pip-Boy map's own icons: a minuteman statue, pick and shovel, a lantern,
      // a framed screen (debris and furniture: a plain sign)
      private static const PLAN_ICONS:Array = ["SancHillsMarker", "QuarryMarker", "RailroadFactionMarker", "DriveInMarker"];
      private static const PLAN_KINDS:Array = ["Flag by the statue", "Hole to board or patch", "Lamp lit (shows at night)", "Painting", "Debris", "Broken fitting"];
      private static const PLAN_STATES:Array = ["to do", "the crew's job now", "done", "left", "ordered first"];
      private var planDoors:Array = [];        // {x, y, todo, clip}
      private var planInside:Boolean = false;  // a room open in 3D
      private var keepInside:Boolean = false;
      // Read and reset by the DLL each frame while a room is open (F4SE's object never reaches
      // this window, so nothing here calls into it): the plan's box on the stage, the camera's
      // moves summed since the last frame, a close request. The marks come back through
      // InsideMarks.
      public var insideX0:Number = 0;
      public var insideY0:Number = 0;
      public var insideX1:Number = 0;
      public var insideY1:Number = 0;
      public var insideDYaw:Number = 0;
      public var insideDPitch:Number = 0;
      public var insideZoom:Number = 1;
      public var insidePanX:Number = 0;
      public var insidePanY:Number = 0;
      public var insideClose:Boolean = false;
      public var insideU0:Number = 0;  // the same box as fractions of the stage (0..1)
      public var insideV0:Number = 0;
      public var insideU1:Number = 1;
      public var insideV1:Number = 1;
      private var insideLast:Array = [];
      private static const PLAN_MAX_SCALE:Number = 2.5;  // view pixels a game unit, closest
      private static const PLAN_FOCUS_SPAN:Number = 700; // game units seen top to bottom on a picked item
      private static const PLAN_ICON:Number = 0.85;
      private var planMode:Boolean = false;
      private var planView:Sprite;
      private var planGrid:Shape;
      private var planStreets:Sprite;   // street fills, a shape each (the fill rule, see FillShape)
      private var planWalls:Shape;      // street edges and walls
      private var planIcons:Sprite;
      private var planTip:TextField;
      private var planCross:Shape;
      private var planWallBoxes:Array = [];    // corners [x0 y0 .. x3 y3], game units
      private var planStreetBoxes:Array = [];
      private var planItems:Array = [];        // {x, y, kind, state, clip, box}
      private var planShapes:Array = [];
      private var planPulse:Array = [];
      private var planSel:int = -1;
      private var planScale:Number = 0.2;      // view pixels a game unit
      private var planFit:Number = 0.2;        // the scale the whole plan fits at
      private var planOffX:Number = 0;         // the plan's centre in the view
      private var planOffY:Number = 0;
      private var planBox:Array = [-512, -512, 512, 512];  // x0 y0 x1 y1, game units
      private var planKey:String = "";
      private var planDirty:Boolean = false;
      private var planDragFrom:Point;
      private var planDragged:Boolean = false;

      private function PlanSetup() : void
      {
         this.planView = new Sprite();
         this.planView.x = MAP_X;
         this.planView.y = MAP_Y;
         var back:Shape = new Shape();
         back.graphics.beginFill(0, 0);  // only to catch the mouse
         back.graphics.drawRect(0, 0, MAP_W, MAP_H);
         back.graphics.endFill();
         this.planView.addChild(back);
         this.planGrid = new Shape();
         this.planView.addChild(this.planGrid);
         this.planStreets = new Sprite();
         this.planStreets.mouseEnabled = false;
         this.planStreets.mouseChildren = false;
         this.planView.addChild(this.planStreets);
         this.planWalls = new Shape();
         this.planView.addChild(this.planWalls);
         this.planIcons = new Sprite();
         this.planView.addChild(this.planIcons);
         this.planCross = new Shape();
         this.planCross.graphics.lineStyle(1, 0xFFFFFF, 0.8);
         this.planCross.graphics.moveTo(MAP_W / 2 - 10, MAP_H / 2);
         this.planCross.graphics.lineTo(MAP_W / 2 + 10, MAP_H / 2);
         this.planCross.graphics.moveTo(MAP_W / 2, MAP_H / 2 - 10);
         this.planCross.graphics.lineTo(MAP_W / 2, MAP_H / 2 + 10);
         this.planCross.visible = false;
         this.planView.addChild(this.planCross);
         this.planTip = this.Shrinks(this.MakeText(0, 0, 300, 26, false, 16));
         this.planTip.visible = false;
         this.planView.addChild(this.planTip);
         this.planView.scrollRect = new Rectangle(0, 0, MAP_W, MAP_H);  // where the game honours it
         this.planView.visible = false;
         this.addChild(this.planView);
         this.planView.transform.colorTransform = this.easy ? new ColorTransform() : this.Tint(1);  // white lines in the HUD colour
         this.TintPlan();
         var me:Workshop_CaravanMenu = this;
         this.planView.addEventListener(MouseEvent.MOUSE_DOWN, function(e:MouseEvent):void { me.planDragFrom = new Point(e.stageX, e.stageY); me.planDragged = false; });
         this.planView.addEventListener(MouseEvent.MOUSE_MOVE, function(e:MouseEvent):void { me.OnPlanDrag(e); });
         this.planView.addEventListener(MouseEvent.MOUSE_UP, function(e:MouseEvent):void { me.OnPlanUp(e); });
         this.planView.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.planDragFrom = null; me.planTip.visible = false; });
         this.planView.addEventListener(MouseEvent.MOUSE_WHEEL, function(e:MouseEvent):void { me.PlanZoomAt(e.delta > 0 ? 1.25 : 0.8, me.planView.mouseX, me.planView.mouseY); });
         this.addEventListener(Event.ENTER_FRAME, this.OnPlanFrame);
      }

      public function ShowPlan(param1:String, param2:String, param3:String, param4:String, param5:String, param6:Number, param7:Array, param8:String = null) : void
      {
         this.ParsePlanDoors(param8 == null ? "" : param8);
         this.shownOnce = true;
         var first:Boolean = !this.planMode;
         this.SetMapMode(false);  // the map off (sets up the icons on a first show)
         if (this.planView == null)
         {
            this.PlanSetup();
         }
         this.planMode = true;
         this.planView.visible = true;
         var i:int = 0;
         while (i < 3)
         {
            (this.lists[i] as BSScrollingList).visible = false;
            (this.heads[i] as TextField).visible = false;
            i++;
         }
         this.PlaceInfo(false, true);  // the card in its column beside the plan
         var title:String = param1 == null ? "" : param1;
         this.SetTitle(title);
         this.FillInfo(param2 == null ? "" : param2);
         var walls:String = param3 == null ? "" : param3;
         var streets:String = param4 == null ? "" : param4;
         this.planWallBoxes = PlanBoxes(walls);
         this.planStreetBoxes = PlanBoxes(streets);
         this.ParsePlanItems(param5 == null ? "" : param5);
         var sel:int = isNaN(param6) ? -1 : int(param6);
         if (sel < 0 || sel >= this.planItems.length)
         {
            sel = -1;
         }
         // the view fits again only for a new place or a new pick; the same page drawn
         // again (after a button) keeps where the player dragged and zoomed to
         var key:String = title + "#" + walls + "#" + streets + "#" + this.planItems.length;
         var newPlace:Boolean = first || key != this.planKey;
         var newPick:Boolean = sel >= 0 && sel != this.planSel;
         this.planKey = key;
         this.planSel = sel;
         this.PlanBounds();
         this.BuildPlanIcons();
         if (newPlace || newPick)
         {
            if (sel >= 0)
            {
               this.PlanFocus(sel, false);
            }
            else
            {
               this.PlanFitAll();
            }
         }
         else
         {
            this.PlanClamp();
         }
         this.RedrawPlan();
         this.DrawFrames();
         this.SetButtons(param7);
         if (stage != null)
         {
            stage.focus = this;
         }
      }

      // "cx,cy,hx,hy,h;..." -> each box's four corners (game units).
      private static function PlanBoxes(param1:String) : Array
      {
         var out:Array = [];
         if (param1 == "")
         {
            return out;
         }
         var rows:Array = param1.split(";");
         var k:int = 0;
         while (k < rows.length)
         {
            var n:Array = String(rows[k]).split(",");
            if (n.length >= 5)
            {
               var cx:Number = Number(n[0]);
               var cy:Number = Number(n[1]);
               var hx:Number = Math.abs(Number(n[2]));
               var hy:Number = Math.abs(Number(n[3]));
               var h:Number = Number(n[4]) * Math.PI / 180;
               if (isFinite(cx) && isFinite(cy) && isFinite(hx) && isFinite(hy) && isFinite(h))
               {
                  var fx:Number = Math.sin(h);   // the box's own +y (along the heading)
                  var fy:Number = Math.cos(h);
                  var rx:Number = Math.cos(h);   // its own +x (to the right of it)
                  var ry:Number = -Math.sin(h);
                  out.push([cx - rx * hx - fx * hy, cy - ry * hx - fy * hy,
                            cx + rx * hx - fx * hy, cy + ry * hx - fy * hy,
                            cx + rx * hx + fx * hy, cy + ry * hx + fy * hy,
                            cx - rx * hx + fx * hy, cy - ry * hx + fy * hy]);
               }
            }
            k++;
         }
         return out;
      }

      private function ParsePlanItems(param1:String) : void
      {
         this.planItems = [];
         if (param1 == "")
         {
            return;
         }
         var rows:Array = param1.split(";");
         var k:int = 0;
         while (k < rows.length)
         {
            var n:Array = String(rows[k]).split(",");
            if (n.length >= 2 && String(rows[k]) != "")
            {
               var x:Number = Number(n[0]);
               var y:Number = Number(n[1]);
               if (!isFinite(x) || !isFinite(y))
               {
                  x = 0;  // kept (indices must match Papyrus's), at the centre
                  y = 0;
               }
               var kind:int = n.length > 2 ? int(Number(n[2])) : -1;
               var st:int = n.length > 3 ? int(Number(n[3])) : 0;
               this.planItems.push({"x": x, "y": y, "kind": kind, "state": Math.max(0, Math.min(4, st)), "clip": null, "box": null});
            }
            k++;
         }
      }

      // "x,y,todo;..." -> the place's doors (game units round the plan's centre).
      private function ParsePlanDoors(param1:String) : void
      {
         this.planDoors = [];
         var rows:Array = param1 == "" ? [] : param1.split(";");
         var k:int = 0;
         while (k < rows.length)
         {
            var n:Array = String(rows[k]).split(",");
            if (n.length >= 2 && String(rows[k]) != "" && isFinite(Number(n[0])) && isFinite(Number(n[1])))
            {
               this.planDoors.push({"x": Number(n[0]), "y": Number(n[1]), "todo": n.length > 2 ? int(Number(n[2])) : 0, "clip": null});
            }
            k++;
         }
      }

      // The F4SE plugin object (f4se.plugins.DPLC), null without F4SE.
      private function Plugin() : Object
      {
         var f:Object = this.F4SE();
         try
         {
            return f != null && f.plugins != null ? f.plugins.DPLC : null;
         }
         catch (e:Error)
         {
         }
         return null;
      }

      // A door: a doorway with an arrow into it.
      // Damage nothing can be laid over, in a precombined mesh the game never lets us change.
      private function StuckText(param1:Object) : String
      {
         return "Rubble and damage built into the place (" + int(param1.pieces) + " pieces): it cannot be cleared or covered";
      }

      // A crossed circle: nothing to be done here.
      private function StuckIcon() : Shape
      {
         var sh:Shape = new Shape();
         var g:Graphics = sh.graphics;
         g.lineStyle(2, 0xFFFFFF, 1);
         this.Ring(g, 0, 0, 8);
         g.moveTo(-5.5, -5.5);
         g.lineTo(5.5, 5.5);
         return sh;
      }

      private function DoorIcon() : Shape
      {
         var sh:Shape = new Shape();
         var g:Graphics = sh.graphics;
         g.beginFill(0, 0.5);
         g.lineStyle(2, 0xFFFFFF, 1);
         g.drawRect(-8, -11, 16, 22);
         g.endFill();
         g.lineStyle(2, 0xFFFFFF, 1);
         g.moveTo(-4, 0);
         g.lineTo(4, 0);
         g.moveTo(1, -3);
         g.lineTo(4, 0);
         g.lineTo(1, 3);
         return sh;
      }

      // Asks for the room behind door i: the plan's box set for the DLL, the click sent (Papyrus
      // has the DLL open it, then draws the page round it with ShowInside).
      private function OpenInside(param1:int) : void
      {
         var tl:Point = this.planView.localToGlobal(new Point(0, 0));
         var br:Point = this.planView.localToGlobal(new Point(MAP_W, MAP_H));
         this.insideX0 = tl.x;
         this.insideY0 = tl.y;
         this.insideX1 = br.x;
         this.insideY1 = br.y;
         this.SetInsideFractions(tl, br);
         this.insideDYaw = 0;
         this.insideDPitch = 0;
         this.insideZoom = 1;
         this.insidePanX = 0;
         this.insidePanY = 0;
         this.insideClose = false;
         this.insideLast = [];
         this.PlanSay("Opening the room...");
         this.Send(PLAN_DOOR, param1);
      }

      // While a 3D view is open the game draws it under this whole window, over the full screen:
      // the backdrop goes solid round the plan's box and leaves the box open, so the 3D shows
      // only there and undimmed; the box's clip (scrollRect) is taken off meanwhile (the box
      // showed a red fill over the 3D, 2026-12-05). Closed: the backdrop and the clip as before.
      private function InsideBackdrop(param1:Boolean) : void
      {
         var g:Graphics = this.backdrop.graphics;
         g.clear();
         if (!param1)
         {
            g.beginFill(0, this.easy ? 0.92 : 0.72);  // easy reading: the game's picture not behind the text
            g.drawRect(0, 0, 1280, 720);
            g.endFill();
            if (this.planView != null)
            {
               this.planView.scrollRect = new Rectangle(0, 0, MAP_W, MAP_H);
            }
            return;
         }
         g.beginFill(0, 1);
         g.drawRect(0, 0, 1280, MAP_Y);
         g.drawRect(0, MAP_Y + MAP_H, 1280, 720 - MAP_Y - MAP_H);
         g.drawRect(0, MAP_Y, MAP_X, MAP_H);
         g.drawRect(MAP_X + MAP_W, MAP_Y, 1280 - MAP_X - MAP_W, MAP_H);
         g.endFill();
         if (this.planView != null)
         {
            this.planView.scrollRect = null;
         }
      }

      private function CloseInside() : void
      {
         this.insideClose = true;  // the DLL takes the room away on its next frame
         this.InsideBackdrop(false);
         this.planInside = false;
         this.insideLast = [];
         this.planItems = [];
         this.BuildPlanIcons();
      }

      private function SetInsideFractions(param1:Point, param2:Point) : void
      {
         if (stage == null || stage.stageWidth <= 0 || stage.stageHeight <= 0)
         {
            return;
         }
         this.insideU0 = param1.x / stage.stageWidth;
         this.insideV0 = param1.y / stage.stageHeight;
         this.insideU1 = param2.x / stage.stageWidth;
         this.insideV1 = param2.y / stage.stageHeight;
      }

      // The DLL's marks for the open room, each frame: [u, v, shown, kind, state, ...].
      public function InsideMarks(param1:Array) : void
      {
         this.insideLast = param1 == null ? [] : param1;
      }

      private function PlanSay(param1:String) : void
      {
         GlobalFunc.SetText(this.planTip, param1, false);
         this.planTip.x = 12;
         this.planTip.y = MAP_H - 34;
         this.planTip.visible = true;
      }

      // The room's things from the plugin: [u, v, shown, kind, state] each, u / v across /
      // down the plan's box. Icons built again when their number or a state changes.
      private function InsideRefresh(param1:Boolean) : void
      {
         var m:Array = this.insideLast;
         if (m == null)
         {
            m = [];
         }
         var n:int = int(m.length / 5);
         var rebuild:Boolean = param1 || n != this.planItems.length;
         var i:int = 0;
         while (!rebuild && i < n)
         {
            rebuild = int(m[i * 5 + 3]) >= 0 && int(m[i * 5 + 4]) != this.planItems[i].state;  // doors / stuck damage: no state
            i++;
         }
         if (rebuild)
         {
            this.planItems = [];
            i = 0;
            while (i < n)
            {
               var mkind:int = int(m[i * 5 + 3]);
               // kind -2: a door (its number in place of a state), a click goes in
               this.planItems.push({"x": 0, "y": 0, "kind": mkind, "state": mkind < 0 ? 0 : Math.max(0, Math.min(4, int(m[i * 5 + 4]))),
                                    "door": mkind == -2 ? int(m[i * 5 + 4]) : -1, "pieces": mkind == -3 ? int(m[i * 5 + 4]) : 0,
                                    "clip": null, "box": null});
               i++;
            }
            this.BuildPlanIcons();
         }
         i = 0;
         while (i < n)
         {
            var it:Object = this.planItems[i];
            it.u = Number(m[i * 5]);
            it.v = Number(m[i * 5 + 1]);
            it.shown = Number(m[i * 5 + 2]) > 0.5;
            i++;
         }
         this.planDirty = true;
      }

      // The page round an open room: title, info, the thing picked (-1 none), buttons.
      public function ShowInside(param1:String, param2:String, param3:Number, param4:Array) : void
      {
         this.shownOnce = true;
         this.keepInside = true;
         this.SetMapMode(false);
         this.keepInside = false;
         if (this.planView == null)
         {
            this.PlanSetup();
         }
         this.planMode = true;
         this.planView.visible = true;
         var i:int = 0;
         while (i < 3)
         {
            (this.lists[i] as BSScrollingList).visible = false;
            (this.heads[i] as TextField).visible = false;
            i++;
         }
         this.PlaceInfo(false, true);
         this.SetTitle(param1);
         this.FillInfo(param2 == null ? "" : param2);
         this.planWallBoxes = [];
         this.planStreetBoxes = [];
         this.planDoors = [];
         this.planInside = true;   // the DLL has the room open (Papyrus asked it before this)
         this.insideClose = false;
         this.InsideBackdrop(true);
         var tl:Point = this.planView.localToGlobal(new Point(0, 0));
         var br:Point = this.planView.localToGlobal(new Point(MAP_W, MAP_H));
         this.insideX0 = tl.x;  // the DLL moves the 3D into this box on its next frame
         this.insideY0 = tl.y;
         this.insideX1 = br.x;
         this.insideY1 = br.y;
         this.SetInsideFractions(tl, br);
         this.planTip.visible = false;
         this.InsideRefresh(true);
         var sel:int = isNaN(param3) ? -1 : int(param3);
         this.planSel = sel >= 0 && sel < this.planItems.length ? sel : -1;
         this.PlanMarkPick(this.planSel);
         this.RedrawPlan();
         this.DrawFrames();
         this.SetButtons(param4);
         if (stage != null)
         {
            stage.focus = this;
         }
      }

      // The box round everything, with a margin; the scale the whole of it fits at.
      private function PlanBounds() : void
      {
         var x0:Number = Infinity;
         var y0:Number = Infinity;
         var x1:Number = -Infinity;
         var y1:Number = -Infinity;
         var sets:Array = [this.planWallBoxes, this.planStreetBoxes];
         var s:int = 0;
         while (s < 2)
         {
            var boxes:Array = sets[s];
            var b:int = 0;
            while (b < boxes.length)
            {
               var c:Array = boxes[b];
               var k:int = 0;
               while (k < 8)
               {
                  x0 = Math.min(x0, c[k]);
                  x1 = Math.max(x1, c[k]);
                  y0 = Math.min(y0, c[k + 1]);
                  y1 = Math.max(y1, c[k + 1]);
                  k += 2;
               }
               b++;
            }
            s++;
         }
         var i:int = 0;
         while (i < this.planItems.length)
         {
            var it:Object = this.planItems[i];
            x0 = Math.min(x0, it.x);
            x1 = Math.max(x1, it.x);
            y0 = Math.min(y0, it.y);
            y1 = Math.max(y1, it.y);
            i++;
         }
         i = 0;
         while (i < this.planDoors.length)
         {
            x0 = Math.min(x0, this.planDoors[i].x);
            x1 = Math.max(x1, this.planDoors[i].x);
            y0 = Math.min(y0, this.planDoors[i].y);
            y1 = Math.max(y1, this.planDoors[i].y);
            i++;
         }
         if (!(x1 >= x0))  // nothing at all
         {
            x0 = y0 = -512;
            x1 = y1 = 512;
         }
         var w:Number = Math.max(512, (x1 - x0) * 1.1);  // a lone item is not shown huge
         var hgt:Number = Math.max(512, (y1 - y0) * 1.1);
         var mx:Number = (x0 + x1) / 2;
         var my:Number = (y0 + y1) / 2;
         this.planBox = [mx - w / 2, my - hgt / 2, mx + w / 2, my + hgt / 2];
         this.planFit = Math.min(PLAN_MAX_SCALE, Math.min(MAP_W / w, MAP_H / hgt));
      }

      private function PlanMaxScale() : Number
      {
         return Math.max(PLAN_MAX_SCALE, this.planFit);
      }

      // The view stays on the plan: its box always covers the middle of the view.
      private function PlanClamp() : void
      {
         var s:Number = this.planScale;
         this.planOffX = Math.max(MAP_W / 2 - this.planBox[2] * s, Math.min(MAP_W / 2 - this.planBox[0] * s, this.planOffX));
         this.planOffY = Math.max(MAP_H / 2 + this.planBox[1] * s, Math.min(MAP_H / 2 + this.planBox[3] * s, this.planOffY));
         this.planDirty = true;
      }

      private function PlanCentreOn(param1:Number, param2:Number, param3:Number) : void
      {
         this.planScale = Math.max(this.planFit * 0.5, Math.min(this.PlanMaxScale(), param3));
         this.planOffX = MAP_W / 2 - param1 * this.planScale;
         this.planOffY = MAP_H / 2 + param2 * this.planScale;
         this.PlanClamp();
      }

      private function PlanFitAll() : void
      {
         this.PlanCentreOn((this.planBox[0] + this.planBox[2]) / 2, (this.planBox[1] + this.planBox[3]) / 2, this.planFit);
      }

      // param2: never zoom out from a closer view
      private function PlanFocus(param1:int, param2:Boolean) : void
      {
         var it:Object = this.planItems[param1];
         var s:Number = Math.max(this.planFit * 2, MAP_H / PLAN_FOCUS_SPAN);
         if (param2)
         {
            s = Math.max(s, this.planScale);
         }
         this.PlanCentreOn(it.x, it.y, s);
      }

      private function PlanZoomAt(param1:Number, param2:Number, param3:Number) : void
      {
         if (this.planInside)
         {
            this.insideZoom *= param1;  // read by the DLL next frame
            this.planDirty = true;
            return;
         }
         var before:Number = this.planScale;
         this.planScale = Math.max(this.planFit * 0.5, Math.min(this.PlanMaxScale(), this.planScale * param1));
         var f:Number = this.planScale / before;
         this.planOffX = param2 - (param2 - this.planOffX) * f;
         this.planOffY = param3 - (param3 - this.planOffY) * f;
         this.PlanClamp();
      }

      private function PlanPan(param1:Number, param2:Number) : void
      {
         if (this.planInside)  // the camera slides over the room
         {
            this.insidePanX += -param1 / MAP_W;
            this.insidePanY += param2 / MAP_H;
            this.planDirty = true;
            return;
         }
         this.planOffX += param1;
         this.planOffY += param2;
         this.PlanClamp();
      }

      private function OnPlanDrag(param1:MouseEvent) : void
      {
         if (this.planDragFrom == null || !param1.buttonDown)
         {
            return;
         }
         var dx:Number = param1.stageX - this.planDragFrom.x;
         var dy:Number = param1.stageY - this.planDragFrom.y;
         if (Math.abs(dx) + Math.abs(dy) > 3)
         {
            this.planDragged = true;
         }
         if (this.planDragged)
         {
            this.planDragFrom = new Point(param1.stageX, param1.stageY);
            // The 3D: a drag moves over the place as on the 2D plan and the War Map (the ground
            // follows the mouse); with Shift or Ctrl held it turns and tilts (a drag that turned
            // was hard to steer, 2026-12-05).
            if (this.planInside && (param1.shiftKey || param1.ctrlKey))
            {
               this.insideDYaw += -dx * 0.35;
               this.insideDPitch += dy * 0.25;
               this.planDirty = true;
               return;
            }
            this.PlanPan(dx, dy);
         }
      }

      private function OnPlanUp(param1:MouseEvent) : void
      {
         var was:Boolean = this.planDragged;
         var down:Boolean = this.planDragFrom != null;  // pressed on the plan, not elsewhere
         this.planDragFrom = null;
         this.planDragged = false;
         if (down && !was)
         {
            this.PlanPickAt(this.planView.mouseX, this.planView.mouseY);
         }
      }

      // An item near the point: picked, zoomed on, sent; else a closer look there.
      private function PlanPickAt(param1:Number, param2:Number) : void
      {
         var best:int = -1;
         var near:Number = this.planInside ? 28 : 18;  // the 3D's marks: a wider reach (hard to hit, 2026-12-05)
         var i:int = 0;
         if (this.planInside)  // a thing's mark under the point
         {
            while (i < this.planItems.length)
            {
               var mk:Object = this.planItems[i];
               if (mk.shown == true)
               {
                  var mdx:Number = Number(mk.u) * MAP_W - param1;
                  var mdy:Number = Number(mk.v) * MAP_H - param2;
                  var md:Number = Math.sqrt(mdx * mdx + mdy * mdy);
                  if (md < near)
                  {
                     near = md;
                     best = i;
                  }
               }
               i++;
            }
            if (best >= 0)
            {
               if (int(this.planItems[best].kind) == -2)  // a door: in we go
               {
                  this.OpenInside(int(this.planItems[best].door));
                  return;
               }
               if (int(this.planItems[best].kind) == -3)  // nothing the crew can do there: said so
               {
                  this.PlanSay(this.StuckText(this.planItems[best]));
                  return;
               }
               this.PlanMarkPick(best);
               this.Send(PLAN_LIST, best);
            }
            return;
         }
         // a door first: in we go
         while (i < this.planDoors.length)
         {
            var ddx:Number = this.planOffX + this.planDoors[i].x * this.planScale - param1;
            var ddy:Number = this.planOffY - this.planDoors[i].y * this.planScale - param2;
            if (Math.sqrt(ddx * ddx + ddy * ddy) < 16)
            {
               this.OpenInside(i);
               return;
            }
            i++;
         }
         i = 0;
         while (i < this.planItems.length)
         {
            var it:Object = this.planItems[i];
            var dx:Number = this.planOffX + it.x * this.planScale - param1;
            var dy:Number = this.planOffY - it.y * this.planScale - param2;
            var d:Number = Math.sqrt(dx * dx + dy * dy);
            if (d < near)
            {
               near = d;
               best = i;
            }
            i++;
         }
         if (best >= 0)
         {
            this.PlanMarkPick(best);
            this.PlanFocus(best, true);
            this.Send(PLAN_LIST, best);
            return;
         }
         var wx:Number = (param1 - this.planOffX) / this.planScale;
         var wy:Number = (this.planOffY - param2) / this.planScale;
         this.PlanCentreOn(wx, wy, this.planScale * 1.6);
      }

      private function PlanMarkPick(param1:int) : void
      {
         this.planSel = param1;
         var i:int = 0;
         while (i < this.planItems.length)
         {
            var box:Shape = this.planItems[i].box as Shape;
            if (box != null)
            {
               box.visible = i == param1;
            }
            i++;
         }
      }

      private function PlanPad(param1:String) : Boolean
      {
         this.planCross.visible = this.onPad;
         var step:Number = 60;
         if (param1 == "UP")
         {
            this.PlanPan(0, step);
         }
         else if (param1 == "DOWN")
         {
            this.PlanPan(0, -step);
         }
         else if (param1 == "LEFT")
         {
            this.PlanPan(step, 0);
         }
         else if (param1 == "RIGHT")
         {
            this.PlanPan(-step, 0);
         }
         else if (param1 == "A")
         {
            this.PlanPickAt(MAP_W / 2, MAP_H / 2);
         }
         else
         {
            return false;
         }
         return true;
      }

      // An item's icon: the Pip-Boy map's own marker for its kind, or a plain line
      // sign while that page has not loaded.
      private function PlanIcon(param1:int) : DisplayObject
      {
         var name:String = param1 >= 0 && param1 < PLAN_ICONS.length ? String(PLAN_ICONS[param1]) : "";
         if (name != "" && this.iconDomain != null && this.iconDomain.hasDefinition(name))
         {
            try
            {
               var cls:Class = this.iconDomain.getDefinition(name) as Class;
               var mc:MovieClip = new cls() as MovieClip;
               try
               {
                  mc.gotoAndStop("Discovered");
               }
               catch (e1:Error)
               {
                  mc.gotoAndStop(1);
               }
               mc.scaleX = mc.scaleY = PLAN_ICON;
               mc.mouseEnabled = false;
               mc.mouseChildren = false;
               return mc;
            }
            catch (e2:Error)
            {
            }
         }
         var sh:Shape = new Shape();
         var g:Graphics = sh.graphics;
         g.lineStyle(2, 0xFFFFFF, 1);
         if (param1 == 0)  // a pole and a pennant
         {
            g.moveTo(-4, 9);
            g.lineTo(-4, -9);
            g.lineTo(7, -5);
            g.lineTo(-4, -1);
         }
         else if (param1 == 1)  // boards
         {
            g.moveTo(-8, -5);
            g.lineTo(8, -5);
            g.moveTo(-8, 0);
            g.lineTo(8, 0);
            g.moveTo(-8, 5);
            g.lineTo(8, 5);
         }
         else if (param1 == 2)  // a light
         {
            g.moveTo(5, 0);
            var k:int = 1;
            while (k <= 12)
            {
               var a:Number = k / 12 * Math.PI * 2;
               g.lineTo(Math.cos(a) * 5, Math.sin(a) * 5);
               k++;
            }
            g.moveTo(0, -9);
            g.lineTo(0, -7);
            g.moveTo(0, 7);
            g.lineTo(0, 9);
            g.moveTo(-9, 0);
            g.lineTo(-7, 0);
            g.moveTo(7, 0);
            g.lineTo(9, 0);
         }
         else if (param1 == 3)  // a frame
         {
            g.moveTo(-9, -7);
            g.lineTo(9, -7);
            g.lineTo(9, 7);
            g.lineTo(-9, 7);
            g.lineTo(-9, -7);
            g.moveTo(-5, -3);
            g.lineTo(5, -3);
            g.lineTo(5, 3);
            g.lineTo(-5, 3);
            g.lineTo(-5, -3);
         }
         else
         {
            FillPaths(g, [[0, -7, 7, 0, 0, 7, -7, 0]], 0xFFFFFF, 0.6, null, null);
         }
         return sh;
      }

      private function BuildPlanIcons() : void
      {
         if (this.planIcons == null)
         {
            return;
         }
         while (this.planIcons.numChildren > 0)
         {
            this.planIcons.removeChildAt(0);
         }
         this.planPulse = [];
         var me:Workshop_CaravanMenu = this;
         var i:int = 0;
         while (i < this.planItems.length)
         {
            var it:Object = this.planItems[i];
            var clip:Sprite = new Sprite();
            if (int(it.kind) == -3)  // damage nothing can cover: shown faint, said so on a click
            {
               clip.addChild(this.StuckIcon());
               clip.alpha = 0.55;
               clip.mouseChildren = false;
               clip.addEventListener(MouseEvent.ROLL_OVER, this.PlanTipOn(this.StuckText(it), clip));
               clip.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.planTip.visible = false; });
               it.clip = clip;
               it.box = null;
               this.planIcons.addChild(clip);
               i++;
               continue;
            }
            if (int(it.kind) == -2)  // a door in the 3D view
            {
               clip.addChild(this.DoorIcon());
               clip.mouseChildren = false;
               clip.buttonMode = true;
               clip.addEventListener(MouseEvent.ROLL_OVER, this.PlanTipOn("Door: click to go in", clip));
               clip.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.planTip.visible = false; });
               it.clip = clip;
               it.box = null;
               this.planIcons.addChild(clip);
               i++;
               continue;
            }
            clip.addChild(this.PlanIcon(int(it.kind)));
            if (it.state == 1)  // the crew's job now: the war map's pulsing ring
            {
               var ring:Shape = new Shape();
               ring.graphics.lineStyle(2, 0xFFFFFF, 1);
               this.Ring(ring.graphics, 16, 16, 16);
               ring.x = -16;
               ring.y = -16;
               clip.addChild(ring);
               this.planPulse.push(ring);
            }
            var box:Shape = new Shape();  // picked: the war map's square
            box.graphics.lineStyle(2, 0xFFFFFF, 1);
            box.graphics.moveTo(-15, -15);
            box.graphics.lineTo(15, -15);
            box.graphics.lineTo(15, 15);
            box.graphics.lineTo(-15, 15);
            box.graphics.lineTo(-15, -15);
            box.visible = i == this.planSel;
            clip.addChild(box);
            it.box = box;
            if (it.state == 4)  // ordered first: a second, steady ring
            {
               var first:Shape = new Shape();
               first.graphics.lineStyle(1.5, 0xFFFFFF, 0.9);
               this.Ring(first.graphics, 12, 12, 12);
               first.x = -12;
               first.y = -12;
               clip.addChild(first);
            }
            clip.alpha = it.state == 3 ? 0.25 : (it.state == 0 ? GlobalFunc.DIMMED_ALPHA : 1);
            clip.mouseChildren = false;
            clip.buttonMode = true;
            var kind:int = int(it.kind);
            var tip:String = (kind >= 0 && kind < PLAN_KINDS.length ? String(PLAN_KINDS[kind]) : "Job") + ": " + String(PLAN_STATES[int(it.state)]);
            clip.addEventListener(MouseEvent.ROLL_OVER, this.PlanTipOn(tip, clip));
            clip.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.planTip.visible = false; });
            it.clip = clip;
            this.planIcons.addChild(clip);
            i++;
         }
         // the doors (outside only): a click goes in
         i = 0;
         while (!this.planInside && i < this.planDoors.length)
         {
            var d:Object = this.planDoors[i];
            var dc:Sprite = new Sprite();
            dc.addChild(this.DoorIcon());
            dc.mouseChildren = false;
            dc.buttonMode = true;
            var dtip:String = "Door: " + (d.todo > 0 ? d.todo + " to put back inside" : "nothing to do inside") + " (click to go in)";
            dc.addEventListener(MouseEvent.ROLL_OVER, this.PlanTipOn(dtip, dc));
            dc.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.planTip.visible = false; });
            d.clip = dc;
            this.planIcons.addChild(dc);
            i++;
         }
         this.planDirty = true;
      }

      private function PlanTipOn(param1:String, param2:Sprite) : Function
      {
         var me:Workshop_CaravanMenu = this;
         return function(e:MouseEvent):void {
            GlobalFunc.SetText(me.planTip, param1, false);
            me.planTip.x = Math.min(MAP_W - 300, param2.x + 14);
            me.planTip.y = Math.max(0, param2.y - 26);
            me.planTip.visible = true;
         };
      }

      private function OnPlanFrame(param1:Event) : void
      {
         if (!this.planMode)
         {
            return;
         }
         if (this.planInside)  // the marks follow the camera (and the crew's states)
         {
            this.InsideRefresh(false);
         }
         if (this.planDirty)
         {
            this.RedrawPlan();
         }
         if (this.planPulse.length > 0)
         {
            var a:Number = 0.35 + 0.65 * Math.abs(Math.sin(getTimer() / 350));
            var k:int = 0;
            while (k < this.planPulse.length)
            {
               (this.planPulse[k] as DisplayObject).alpha = a;
               k++;
            }
         }
      }

      // A box's corners in view space, cut to the view; null when none of it shows.
      private function PlanViewPoly(param1:Array) : Array
      {
         var s:Number = this.planScale;
         var p:Array = [];
         var x0:Number = Infinity;
         var y0:Number = Infinity;
         var x1:Number = -Infinity;
         var y1:Number = -Infinity;
         var k:int = 0;
         while (k < 8)
         {
            var vx:Number = this.planOffX + param1[k] * s;
            var vy:Number = this.planOffY - param1[k + 1] * s;
            p.push(vx, vy);
            x0 = Math.min(x0, vx);
            x1 = Math.max(x1, vx);
            y0 = Math.min(y0, vy);
            y1 = Math.max(y1, vy);
            k += 2;
         }
         if (x1 < 0 || y1 < 0 || x0 > MAP_W || y0 > MAP_H)
         {
            return null;
         }
         if (x0 < 0 || y0 < 0 || x1 > MAP_W || y1 > MAP_H)
         {
            p = ClipSide(p, 0, 0, 1);
            p = ClipSide(p, 0, MAP_W, -1);
            p = ClipSide(p, 1, 0, 1);
            p = ClipSide(p, 1, MAP_H, -1);
         }
         return p.length < 6 ? null : p;
      }

      // Everything in view space, cut to the view (this menu clips nothing: see the war
      // map's notes): a grid, the streets, the walls, then the items moved to their spots.
      private function RedrawPlan() : void
      {
         this.planDirty = false;
         if (this.planView == null)
         {
            return;
         }
         if (this.planInside)  // the room's 3D shows through: only the things' marks
         {
            this.planGrid.graphics.clear();
            this.planWalls.graphics.clear();
            var q:int = 0;
            while (q < this.planShapes.length)
            {
               (this.planShapes[q] as Shape).visible = false;
               q++;
            }
            q = 0;
            while (q < this.planItems.length)
            {
               var mk:Object = this.planItems[q];
               var mc:Sprite = mk.clip as Sprite;
               if (mc != null)
               {
                  mc.x = Number(mk.u) * MAP_W;
                  mc.y = Number(mk.v) * MAP_H;
                  mc.visible = mk.shown == true;
               }
               q++;
            }
            return;
         }
         var s:Number = this.planScale;
         var empty:Boolean = this.planWallBoxes.length == 0 && this.planStreetBoxes.length == 0;
         // the grid: lines at least 36 px apart, every fourth one stronger
         var g:Graphics = this.planGrid.graphics;
         g.clear();
         var step:Number = 64;
         while (step * s < 36)
         {
            step *= 2;
         }
         var faint:Number = empty ? 0.12 : 0.06;
         var gx:Number = Math.ceil(-this.planOffX / s / step) * step;
         var gxEnd:Number = (MAP_W - this.planOffX) / s;
         while (gx <= gxEnd)
         {
            var vx:Number = this.planOffX + gx * s;
            g.lineStyle(1, 0xFFFFFF, Math.round(gx / step) % 4 == 0 ? faint * 2 : faint);
            g.moveTo(vx, 0);
            g.lineTo(vx, MAP_H);
            gx += step;
         }
         var gy:Number = Math.ceil((this.planOffY - MAP_H) / s / step) * step;
         var gyEnd:Number = this.planOffY / s;
         while (gy <= gyEnd)
         {
            var vy:Number = this.planOffY - gy * s;
            g.lineStyle(1, 0xFFFFFF, Math.round(gy / step) % 4 == 0 ? faint * 2 : faint);
            g.moveTo(0, vy);
            g.lineTo(MAP_W, vy);
            gy += step;
         }
         // the streets: a faint fill each (a shape each: fills start at the shape's corner
         // in this menu, and overlapping streets in one fill would cancel out)
         var used:int = 0;
         var i:int = 0;
         var w:Graphics = this.planWalls.graphics;
         w.clear();
         w.lineStyle(1, 0xFFFFFF, 0.3);
         while (i < this.planStreetBoxes.length)
         {
            var sp:Array = this.PlanViewPoly(this.planStreetBoxes[i]);
            if (sp != null)
            {
               var sh:Shape;
               if (used < this.planShapes.length)
               {
                  sh = this.planShapes[used] as Shape;
               }
               else
               {
                  sh = new Shape();
                  this.planShapes.push(sh);
                  this.planStreets.addChild(sh);
               }
               FillShape(sh, [sp], 0xFFFFFF, 0.1, null, null);
               sh.visible = true;
               used++;
               this.PlanEdges(w, this.planStreetBoxes[i], true);
            }
            i++;
         }
         while (used < this.planShapes.length)
         {
            (this.planShapes[used] as Shape).graphics.clear();
            (this.planShapes[used] as Shape).visible = false;
            used++;
         }
         // the walls: outlines, like a blueprint
         w.lineStyle(1.5, 0xFFFFFF, 0.95);
         i = 0;
         while (i < this.planWallBoxes.length)
         {
            this.PlanEdges(w, this.planWallBoxes[i], false);
            i++;
         }
         // the items
         i = 0;
         while (i < this.planItems.length)
         {
            var it:Object = this.planItems[i];
            var clip:Sprite = it.clip as Sprite;
            if (clip != null)
            {
               clip.x = this.planOffX + it.x * s;
               clip.y = this.planOffY - it.y * s;
               clip.visible = clip.x >= 6 && clip.y >= 6 && clip.x <= MAP_W - 6 && clip.y <= MAP_H - 6;
            }
            i++;
         }
         i = 0;
         while (i < this.planDoors.length)
         {
            var dclip:Sprite = this.planDoors[i].clip as Sprite;
            if (dclip != null)
            {
               dclip.x = this.planOffX + this.planDoors[i].x * s;
               dclip.y = this.planOffY - this.planDoors[i].y * s;
               dclip.visible = dclip.x >= 6 && dclip.y >= 6 && dclip.x <= MAP_W - 6 && dclip.y <= MAP_H - 6;
            }
            i++;
         }
      }

      // A box's four sides, cut to the view; param3: dashed
      private function PlanEdges(param1:Graphics, param2:Array, param3:Boolean) : void
      {
         var s:Number = this.planScale;
         var k:int = 0;
         while (k < 4)
         {
            var j:int = (k + 1) % 4;
            var ax:Number = this.planOffX + param2[k * 2] * s;
            var ay:Number = this.planOffY - param2[k * 2 + 1] * s;
            var bx:Number = this.planOffX + param2[j * 2] * s;
            var by:Number = this.planOffY - param2[j * 2 + 1] * s;
            if (param3)
            {
               this.DashedLine(param1, ax, ay, bx, by, 10);
            }
            else
            {
               var seg:Array = ClipSeg(ax, ay, bx, by);
               if (seg != null)
               {
                  param1.moveTo(seg[0], seg[1]);
                  param1.lineTo(seg[2], seg[3]);
               }
            }
            k++;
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
         // Seen in game 2026-11-14 (no controller plugged in): the game sends these for
         // keys too (E is Accept, A and D strafe...), so the window switched to
         // controller hints and keys acted twice (here and in onKey). Only once a real
         // controller button came in (Pad, F4SE codes 266-281) do they count.
         if (!this.onPad)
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
         if (this.MapPad(param1))
         {
            return;
         }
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
               this.Pick(this.focusList, list.selectedIndex);
            }
            return;
         }
         var i:int = this.pads.indexOf(param1);
         if (i >= 0)
         {
            this.Send(0, i);
         }
         else if (param1 == "START" && this.tabNames.length > 0)  // the next tab
         {
            this.Send(-3, (this.tabCur + 1) % this.tabNames.length);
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
            stage.focus = this;
         }
      }

      // Controller button hints while the controller is used, keys after the mouse
      // or keyboard.
      private function UsePad(param1:Boolean) : void
      {
         if (this.mapCross != null)
         {
            this.mapCross.visible = param1 && this.mapMode;  // the cross A picks under
         }
         if (this.planCross != null)
         {
            this.planCross.visible = param1 && this.planMode;
         }
         if (param1 != this.onPad)
         {
            this.onPad = param1;
            this.SetPlatform(param1 ? PlatformChangeEvent.PLATFORM_PC_GAMEPAD : PlatformChangeEvent.PLATFORM_PC_KB_MOUSE, false);
            this.fitBarPending = true;
         }
      }
   }
}
