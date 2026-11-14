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
   import flash.utils.getDefinitionByName;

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
            if (child != this.mapView)
            {
               child.transform.colorTransform = ct;
            }
            i++;
         }
         if (this.mapView != null)
         {
            this.mapDirty = true;  // the map's colours are made from the HUD colour (Redraw)
            this.mapLines.transform.colorTransform = ct;
            this.mapIcons.transform.colorTransform = ct;
            this.mapTip.transform.colorTransform = ct;
            this.mapCross.transform.colorTransform = ct;
            this.DrawKey();
         }
      }

      public function Show(param1:String, param2:String, param3:String, param4:Array, param5:Number, param6:String, param7:Array, param8:Number, param9:String, param10:Array, param11:Number, param12:Array) : void
      {
         this.shownOnce = true;
         this.SetMapMode(false);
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
         if (this.mapMode)  // one frame round the map, one round the card
         {
            this.Bracket(g, MAP_X - 8, MAP_X + MAP_W + 8, FRAME_TOP, 8);
            this.Bracket(g, MAP_X - 8, MAP_X + MAP_W + 8, FRAME_BOTTOM, -8);
         }
         var i:int = this.mapMode ? 3 : 0;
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
         if (this.mapMode && code >= 37 && code <= 40)
         {
            this.lastNative = getTimer();
            this.MapPad(code == 37 ? "LEFT" : code == 38 ? "UP" : code == 39 ? "RIGHT" : "DOWN");
            return;
         }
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
      private static const GUT_L:Number = 0.02685546875;
      private static const GUT_R:Number = 0.0283203125;
      private static const GUT_T:Number = 0.02685546875;
      private static const GUT_B:Number = 0.0283203125;
      private static const MAP_BRIGHT:Number = 2.2;    // the grey picture (very dark in game at 1.1)
      private static const MAP_HUE:Number = 0.3;       // how much HUD colour it takes
      private static const FILL_ALPHA:Number = 0.5;    // the coloured ground over the picture
      private static const SMOOTH:int = 3;           // corner cutting passes on province borders
      private static const MAX_SCALE:Number = 2.5;
      // flat map colours (without the picture), each mixed with some of the HUD colour
      private static const LAND:uint = 0x45453F;
      private static const SEA:uint = 0x101826;
      private static const SHORE:uint = 0x9A9A90;
      // who holds the ground, in colours that read on the dark map
      private static const COLOURS:Object = {"minutemen": 0x2F78FF, "gunners": 0x3E9B3A, "raiders": 0xC0392B,
         "supermutants": 0xD4A72C, "ghouls": 0x9A6FD0, "mirelurks": 0x1FB5AD, "deathclaws": 0xB86A2C,
         "forged": 0xFF6A1A, "cultists": 0x7FF0FF, "synths": 0xF0F0F5};
      private static const SPARE_COLOURS:Array = [0xE05AA8, 0x8FD14F, 0x5A7FBF, 0xD08A5A, 0xA0A0A0];
      private static const NAMES:Object = {"minutemen": "Minutemen (us)", "supermutants": "Super mutants",
         "cultists": "Children of Atom", "forged": "The Forged", "mirelurks": "Mirelurks", "deathclaws": "Deathclaws"};

      // ---- water: generated by tools/map/worldmap.py, do not edit
      private static const WATER:String = "1755.2 0 1746.1 8.4 1745.9 13.6 1744.1 14.4 1741.9 21.6 1738.1 24.4 1738.1 29.6 1789.2 30 1792 32.8 1789.6 35.9 1734.8 36 1723.6 47.9 1718.4 48.1 1715.6 51.9 1704.8 52 1703.2 54 1700.4 53.9 1699.2 52 1690.4 52.1 1686.1 56.4 1685.9 61.6 1680.4 62.1 1676 66.8 1676 73.2 1677.9 74.4 1678.1 79.6 1681.9 82.4 1682 85.2 1678.1 88.4 1680 95.2 1674.1 100.4 1674 103.2 1675.9 104.4 1676.1 109.6 1686 118.8 1686 127.2 1680 136.8 1681.9 141.6 1676 146.8 1676 151.2 1677.9 152.4 1678.1 155.6 1682.8 160 1685.6 159.9 1687.9 157.6 1688 150.8 1690 149.2 1689.9 144.4 1684 143.2 1684.1 140.4 1688 137.2 1688.1 128.4 1691.9 125.6 1692.1 122.4 1698.4 116.1 1701.6 115.9 1704.4 112.1 1711.6 109.9 1715.9 105.6 1714 88.8 1715.9 87.6 1716.1 84.4 1718 83.2 1718.1 78.4 1720.4 76.1 1731.2 76 1732.4 74.1 1735.6 73.9 1739.9 69.6 1740.1 66.4 1743.2 64 1744.4 65.9 1749.6 66.1 1756.4 73.9 1759.6 74.1 1760.4 75.9 1767.6 76.1 1771.9 80.4 1772.1 85.6 1774.8 88 1777.6 86.1 1780 88.8 1778 90.8 1777.9 95.6 1775.6 97.9 1770.4 98.1 1768.1 100.4 1767.9 103.6 1762.1 108.4 1762 117.2 1758.1 120.4 1755.9 127.6 1749.6 133.9 1744.8 134 1743.6 135.9 1740.4 136.1 1736.1 140.4 1735.9 145.6 1733.6 147.9 1730.1 148.4 1729.9 151.6 1728 152.8 1727.9 169.6 1725.6 171.9 1722.4 172.1 1721.9 175.6 1720 176.8 1726.4 183.9 1729.6 184.1 1732.4 187.9 1739.2 188 1740.4 189.9 1746 190.8 1744 192.8 1744 209.2 1742.1 210.4 1741.9 213.6 1734.4 216.1 1728 222.8 1728 235.2 1724 241.2 1727.9 246.4 1728.1 251.6 1730.8 254 1747.2 254 1752.8 250 1755.6 250.1 1756.8 252 1761.6 251.9 1767.9 243.6 1768.1 236.4 1773.9 231.6 1774 224.8 1777.9 221.6 1778.1 218.4 1782.4 214.1 1785.6 213.9 1787.9 211.6 1788 206.8 1790.4 204.1 1793.6 203.9 1795.9 201.6 1794 199.2 1794 190.8 1795.9 189.6 1796 184.8 1797.9 183.6 1798.1 180.4 1801.9 177.6 1802.1 174.4 1805.6 173.9 1806.1 170.4 1809.6 169.9 1810.8 168 1819.2 168 1820.8 166 1829.2 166 1830.4 167.9 1833.6 167.9 1835.9 165.6 1836.1 160.4 1838.8 158 1843.6 158.1 1847.9 162.4 1844 173.2 1848.4 177.9 1851.6 178.1 1853.9 180.4 1854 187.2 1856.4 189.9 1859.6 190.1 1860.8 192 1881.6 192.1 1883.9 194.4 1884.1 197.6 1885.9 198.4 1886 201.2 1883.2 204 1866.8 204 1864.1 206.4 1866.4 209.9 1873.2 210 1876 212.8 1875.9 217.6 1872.4 218.1 1868 222.8 1868.1 229.6 1873.9 234.4 1873.9 237.6 1871.6 239.9 1866.4 240.1 1862 246.8 1862.1 253.6 1865.9 254.4 1867.9 261.6 1865.6 263.9 1860.8 264 1857.6 260.1 1854.8 262 1851.6 258.1 1848.8 258 1844.1 262.4 1843.9 265.6 1841.6 267.9 1838.4 268.1 1834.1 272.4 1833.9 275.6 1832 276.8 1832 281.2 1834 282.8 1834 287.2 1832 288.8 1832 299.2 1837.9 300.4 1837.9 305.6 1836.1 306.4 1835.9 309.6 1828.1 316.4 1827.9 319.6 1819.6 327.9 1814.1 328.4 1813.9 335.6 1808.4 336.1 1806.1 338.4 1806 351.2 1802.1 354.4 1800 361.2 1801.9 362.4 1804.1 373.6 1808 376.8 1808 385.2 1806.1 386.4 1804 393.2 1810.4 399.9 1813.6 400.1 1815.9 402.4 1813.9 409.6 1808.4 409.9 1807.9 406.4 1803.6 402.1 1800.4 402.1 1798 404.8 1799.9 409.6 1792.1 414.4 1792 421.2 1789.6 423.9 1778.4 424.1 1776.1 426.4 1775.6 429.9 1768.4 430.1 1761.6 437.9 1744.8 440 1741.6 443.9 1738.4 444.1 1737.2 446 1732.4 445.9 1731.9 442.4 1729.6 440.1 1726.4 440.1 1718.1 446.4 1717.9 451.6 1715.2 454 1712.1 451.6 1711.9 448.4 1706.4 444.1 1694.1 456.4 1693.9 459.6 1687.6 465.9 1684.4 466.1 1682.1 468.4 1682.1 471.6 1685.9 474.4 1685.9 477.6 1682.4 478.1 1681.9 481.6 1674.1 488.4 1674 497.2 1672 498.8 1672 519.2 1674 520.8 1674 529.2 1672.1 530.4 1672 533.2 1673.9 534.4 1674.1 537.6 1675.9 538.4 1676.1 541.6 1677.9 542.4 1682.4 553.9 1685.6 554.1 1686.8 556 1689.6 555.9 1690.8 554 1697.2 554 1698.8 556 1707.2 556 1710.4 559.9 1717.6 560.1 1721.9 564.4 1721.9 567.6 1720.1 568.4 1719.9 571.6 1718.1 572.4 1717.9 575.6 1714 580.8 1714.1 585.6 1716.8 588 1729.6 587.9 1736.4 580.1 1739.6 579.9 1740.8 578 1745.6 577.9 1746.1 574.4 1750.4 570.1 1759.2 570 1764.4 566.1 1767.6 565.9 1768.4 562.1 1779.2 562 1784.4 558.1 1787.6 557.9 1788 550.8 1790.8 548 1809.6 548.1 1817.9 554.4 1818.4 561.9 1821.6 562.1 1824.4 565.9 1829.2 566 1830.8 568 1833.6 567.9 1834.4 566.1 1837.6 565.9 1839.2 564 1848.8 570 1850.8 568 1855.2 568 1856.8 570 1871.2 570 1874.8 574 1876.8 572 1881.6 572.1 1885.9 576.4 1886.1 579.6 1896 586.8 1895.9 601.6 1893.6 603.9 1888.4 604.1 1888.1 607.6 1893.2 608 1894.4 609.9 1897.9 610.4 1898.1 613.6 1900 614.8 1898 616.8 1898.4 619.9 1900.8 618 1905.2 618 1906.4 619.9 1910 620.8 1910 625.2 1907.6 627.9 1902.4 627.9 1897.2 622 1894.1 622.4 1894.1 627.6 1899.6 628.1 1901.9 630.4 1900.4 637.9 1905.2 638 1906.8 636 1913.6 636.1 1919.9 642.4 1920 647.2 1918.1 649.6 1926.4 655.9 1931.6 656.1 1933.9 661.6 1931.2 664 1926.8 664 1925.2 662 1918.4 662.1 1917.9 665.6 1914.4 666.1 1913.9 669.6 1910.4 670.1 1907.6 673.9 1898.8 674 1897.6 675.9 1894.4 676.1 1892 678.8 1891.9 687.6 1887.6 691.9 1882.4 691.9 1877.2 688 1870.4 687.9 1866 683.2 1866 674.8 1867.9 673.6 1869.9 664.4 1860.4 663.9 1858.1 660.4 1862.8 656 1871.2 656 1874.4 659.9 1879.2 660 1883.9 655.6 1883.9 652.4 1878.8 648 1877.6 649.9 1874.1 650.4 1873.6 653.9 1870.4 653.9 1869.9 650.4 1866.4 649.9 1865.9 646.4 1864.1 645.6 1863.9 638.4 1859.2 634 1856.4 634.1 1852.1 638.4 1851.6 641.9 1848.1 642.4 1847.9 647.6 1843.6 651.9 1840.4 651.9 1839.9 648.4 1838 647.2 1838 642.8 1839.9 641.6 1840.1 636.4 1843.9 633.6 1843.9 626.4 1841.6 624.1 1838.4 623.9 1837.6 622.1 1834.4 621.9 1833.2 620 1830.4 620.1 1829.2 622 1824.8 622 1821.2 618 1806.8 618 1805.2 620 1794.4 620.1 1791.6 623.9 1786.4 624.1 1781.6 631.9 1776.8 630 1773.6 633.9 1770.4 634.1 1767.6 637.9 1760.1 638.4 1760.1 641.6 1764 646.8 1764.1 653.6 1765.9 654.4 1766.1 657.6 1770 660.8 1765.6 665.9 1762.4 665.9 1761.2 664 1750.4 664.1 1748.1 666.4 1748 671.2 1745.6 673.9 1740.8 674 1739.6 675.9 1736.8 676 1734 673.2 1736 671.2 1735.9 666.4 1730.4 664.1 1728 666.8 1728 683.2 1730.4 685.9 1733.6 686.1 1735.9 688.4 1736 691.2 1731.6 695.9 1728.4 695.9 1721.6 688.1 1718 687.2 1718.1 682.4 1724 677.2 1723.9 666.4 1719.2 662 1704.8 666 1698 661.2 1700 659.2 1700.1 652.4 1702 651.2 1701.6 648.1 1698.1 647.6 1698.1 644.4 1700.4 642.1 1703.6 641.9 1708 637.2 1704 631.2 1704 620.8 1707.9 615.6 1708 604.8 1709.9 603.6 1711.9 598.4 1702.4 595.9 1695.6 588.1 1686.4 587.9 1684.1 585.6 1683.9 580.4 1680.1 577.6 1679.9 574.4 1675.6 570.1 1668.4 567.9 1664.1 563.6 1664 556.8 1662 555.2 1662 548.8 1663.9 547.6 1664 542.8 1660.1 539.6 1660 522.8 1656 519.2 1655.9 494.4 1653.6 492.1 1648.8 492 1645.6 495.9 1634.8 498 1629.2 494 1620.8 494 1615.6 497.9 1612.4 498.1 1608.1 502.4 1608.1 521.6 1617.6 522.1 1623.9 528.4 1621.9 537.6 1614.1 544.4 1613.9 549.6 1604.1 558.4 1603.6 561.9 1596.4 562.1 1586.1 572.4 1585.9 575.6 1576.1 584.4 1575.9 587.6 1574 588.8 1573.9 595.6 1566.4 598.1 1565.9 601.6 1562.1 604.4 1561.9 607.6 1558.1 610.4 1556.1 621.6 1558.4 623.9 1561.6 624.1 1562.4 625.9 1565.6 626.1 1566.8 628 1568.4 626.1 1571.6 626.1 1575.9 630.4 1576 635.2 1573.6 637.9 1564.8 638 1561.6 641.9 1558.4 642.1 1557.9 645.6 1554.1 646.4 1554 653.2 1552.1 654.4 1552 657.2 1556.8 662 1559.6 661.9 1560.8 660 1565.2 660 1566.8 662 1573.2 662 1574.8 660 1587.2 660 1589.9 662.4 1589.9 665.6 1588 667.2 1589.9 668.4 1590 671.2 1588.1 672.4 1587.9 675.6 1570.1 692.4 1570.4 705.9 1577.6 705.9 1578.1 702.4 1583.9 697.6 1584.1 694.4 1586.4 692.1 1589.6 691.9 1592.4 688.1 1597.2 688 1598.8 686 1605.2 686 1611.9 690.4 1612 695.2 1610 696.8 1610 705.2 1613.9 708.4 1614.1 711.6 1616 712.8 1616 725.2 1614.1 726.4 1612 733.2 1615.9 736.4 1616.1 741.6 1619.9 744.4 1620 753.2 1623.9 756.4 1624 761.2 1626.4 763.9 1637.2 764 1638.4 765.9 1645.2 766 1646.8 768 1667.2 768 1672.8 764 1677.2 764 1679.9 766.4 1680 771.2 1677.6 773.9 1670.4 774.1 1663.6 781.9 1656.4 782.1 1655.6 785.9 1648.8 784 1646.1 786.4 1645.9 793.6 1642.1 794.4 1641.9 797.6 1638.1 800.4 1637.9 803.6 1636 804.8 1636 823.2 1639.9 828.4 1640.1 831.6 1641.9 832.4 1642.1 835.6 1643.9 836.4 1644 843.2 1645.9 844.4 1646.1 847.6 1659.9 860.4 1660.1 865.6 1668 870.8 1668 893.2 1666.1 894.4 1665.9 897.6 1654.1 908.4 1654 917.2 1652 918.8 1652 923.2 1655.9 928.4 1656.1 933.6 1658.8 936 1660.4 934.1 1663.6 933.9 1670.8 926 1681.2 926 1682.4 927.9 1687.6 928.1 1695.9 936.4 1696 943.2 1697.9 944.4 1698.1 947.6 1702.4 951.9 1709.2 952 1711.9 954.4 1712 959.2 1709.6 961.9 1707.2 960 1704 960.8 1706 962.8 1704 964.8 1704 969.2 1708 974.8 1708 999.2 1703.2 1004 1684.4 1003.9 1680.1 999.6 1680 990.8 1676.1 987.6 1673.9 980.4 1669.6 976.1 1666.4 977.9 1664.1 975.6 1663.6 972.1 1658.1 971.6 1657.9 964.4 1654 961.2 1655.9 952.4 1653.6 950.1 1650.4 949.9 1643.6 942.1 1634.1 941.6 1636 939.2 1636.1 926.4 1640.4 922.1 1643.9 921.6 1644 916.8 1642 914.8 1648 905.2 1647.9 902.4 1646 901.2 1646 894.8 1644 893.2 1643.9 878.4 1641.2 876 1612.4 875.9 1607.6 870.1 1604.4 869.9 1601.6 866.1 1598.4 865.9 1597.9 862.4 1594.4 861.9 1584.1 851.6 1583.9 848.4 1574.1 839.6 1574.1 836.4 1576 835.2 1576 826.8 1572.1 823.6 1571.9 820.4 1568 815.2 1570.1 808.4 1573.9 805.6 1573.9 800.4 1568.4 799.9 1565.2 796 1563.6 797.9 1560.4 798.1 1551.6 807.9 1546.8 808 1545.2 810 1538.8 810 1537.6 808.1 1532.8 808 1531.6 806.1 1528.4 805.9 1527.6 804.1 1520.4 803.9 1509.6 792.1 1504.8 792 1502.4 790.1 1502 793.2 1503.9 794.4 1504 797.2 1498.1 802.4 1500 804.8 1500 809.2 1494.1 814.4 1494 821.2 1492 822.8 1493.9 833.6 1491.6 835.9 1488.8 836 1484.4 832.1 1482.1 834.4 1482.1 837.6 1484.8 840 1493.2 840 1494.4 838.1 1505.6 835.9 1510.4 832.1 1521.2 832 1522.4 830.1 1525.6 829.9 1528.4 826.1 1533.6 826.1 1537.9 830.4 1538 835.2 1533.6 841.9 1530.4 842.1 1528 844.8 1528.1 847.6 1532 850.8 1532 863.2 1528.1 866.4 1527.9 875.6 1524.1 878.4 1523.9 881.6 1522.1 882.4 1520.1 887.6 1524.8 892 1529.2 892 1531.9 889.6 1532 872.8 1533.9 871.6 1534.1 866.4 1535.9 865.6 1536.1 862.4 1538.4 860.1 1545.6 860.1 1547.9 862.4 1548.1 867.6 1550 868.8 1550.1 877.6 1551.9 878.4 1552.1 881.6 1554.4 883.9 1557.6 884.1 1562.8 888 1565.6 887.9 1566.8 886 1571.2 886 1572.8 888 1579.2 888 1580.4 889.9 1591.6 892.1 1592.4 893.9 1595.6 894.1 1603.9 902.4 1604.8 906 1607.9 905.6 1608.4 902.1 1611.6 902.1 1613.9 904.4 1614 907.2 1610 913.2 1613.9 918.4 1613.9 923.6 1611.6 925.9 1608.8 926 1605.6 922.1 1602.4 921.9 1601.6 918.1 1598.4 917.9 1595.6 914.1 1592.4 913.9 1590.1 911.6 1592 909.2 1591.9 904.4 1586.4 904.1 1584 906.8 1584.1 909.6 1588 912.8 1587.9 915.6 1586 916.8 1586 921.2 1591.9 926.4 1592 931.2 1594 933.2 1590.4 934.1 1586.1 938.4 1585.9 941.6 1577.6 949.9 1574.4 950.1 1569.2 958 1566.4 957.9 1565.9 954.4 1562.4 953.9 1561.2 952 1557.2 956 1555.2 954 1550.4 953.9 1548.1 951.6 1547.9 948.4 1545.6 946.1 1542.4 945.9 1541.6 944.1 1536.8 944 1535.2 942 1522.8 942 1521.9 949.6 1516.1 954.4 1515.9 957.6 1513.6 959.9 1508.8 960 1507.6 958.1 1502.4 957.9 1496.1 951.6 1498 944.8 1495.6 942.1 1492.4 941.9 1491.2 940 1476.4 939.9 1472 935.2 1471.9 924.4 1464.1 925.6 1463.9 920.4 1462.1 919.6 1461.9 916.4 1458.1 913.6 1457.9 908.4 1448.1 899.6 1447.9 896.4 1436.1 885.6 1435.9 882.4 1430.1 877.6 1429.9 872.4 1426.1 869.6 1426 864.8 1427.9 863.6 1428.1 860.4 1432.4 856.1 1435.9 855.6 1435.9 852.4 1428.4 851.9 1419.6 842.1 1416.4 841.9 1413.6 838.1 1410.4 837.9 1405.9 824.4 1394.1 813.6 1393.9 810.4 1392 809.2 1392.1 800.4 1399.9 793.6 1400.1 786.4 1402.4 784.1 1405.2 784 1407.9 786.4 1408.4 789.9 1412 789.2 1412 778.8 1408.1 775.6 1408 770.8 1406 769.2 1406.1 766.4 1409.9 763.6 1410 760.8 1404.1 755.6 1404 748.8 1400.1 743.6 1400 736.8 1398.1 735.6 1398 728.8 1396.1 727.6 1396 724.8 1400.4 720.1 1405.2 720 1407.9 717.6 1408.1 710.4 1411.9 707.6 1412.1 704.4 1414 703.2 1413.9 696.4 1403.2 686 1380.8 686 1379.2 684 1368.8 684 1363.6 687.9 1360.4 688.1 1359.6 689.9 1356.4 690.1 1353.2 694 1346.8 694 1341.6 688.1 1336.1 688.4 1335.9 691.6 1334.1 692.4 1333.9 695.6 1332.1 696.4 1331.9 699.6 1328 704.8 1328.1 707.6 1329.9 708.4 1330.1 711.6 1332 713.2 1328.1 718.4 1328 723.2 1326 724.8 1325.9 731.6 1316.8 732 1316 733.2 1317.9 734.4 1318.8 738 1323.2 738 1324.8 736 1333.2 736 1334.4 737.9 1337.6 738.1 1338.1 741.6 1340 742.8 1339.9 751.6 1329.6 761.9 1326.4 762.1 1324.1 764.4 1321.9 771.6 1317.6 775.9 1294.4 778.1 1294 783.2 1296 785.2 1291.2 790 1286.8 790 1285.2 788 1276.8 788 1272.4 784.1 1265.6 791.9 1258.4 792.1 1252.1 798.4 1252.1 805.6 1258.4 813.9 1263.2 814 1265.2 812 1266.4 813.9 1273.2 816 1274.8 814 1283.6 813.9 1287.9 809.6 1288.4 804.1 1295.2 806 1300.8 800 1311.2 800 1314.8 804 1321.2 804 1322.8 802 1325.6 802.1 1326.8 804 1337.2 804 1342.8 800 1344.8 802 1349.6 800.1 1352 802.8 1352.1 813.6 1356 816.8 1356.1 825.6 1359.6 826.1 1360.8 828 1365.6 828.1 1368 830.8 1367.9 839.6 1365.6 841.9 1362.4 842.1 1360 845.2 1364.4 849.9 1367.6 850.1 1369.9 852.4 1368 857.2 1369.9 858.4 1370 863.2 1366.1 864.4 1365.9 869.6 1362.1 872.4 1362.1 875.6 1379.9 892.4 1378 899.2 1383.9 902.4 1384 909.2 1386.4 911.9 1411.2 912 1414.4 908.1 1417.6 908.1 1418.4 909.9 1421.6 910.1 1423.9 912.4 1422 919.2 1423.9 920.4 1424 925.2 1415.6 931.9 1404.8 932 1399.2 936 1390.8 936 1389.6 937.9 1386.4 938.1 1383.6 941.9 1376.8 942 1374.1 944.4 1373.9 953.6 1371.6 955.9 1368.4 956.1 1366.1 959.6 1374.4 967.9 1385.6 972.1 1388 975.2 1383.2 982 1378.8 982 1377.2 980 1370.1 980.4 1374.4 985.9 1377.6 986.1 1379.9 988.4 1379.9 991.6 1375.6 995.9 1372.4 995.9 1367.2 992 1360.8 992 1356.1 998.4 1356.1 1009.6 1367.6 1010.1 1369.9 1012.4 1369.9 1015.6 1365.2 1020 1356.8 1020 1355.6 1018.1 1352.8 1018 1351.2 1020 1344.1 1020.4 1346.4 1023.9 1349.9 1024.4 1350.1 1029.6 1352.4 1031.9 1355.9 1032.4 1355.9 1041.6 1353.2 1044 1348.4 1043.9 1347.6 1040.1 1342.4 1039.9 1334.8 1032 1333.6 1033.9 1330.1 1034.4 1329.6 1037.9 1326.1 1038.4 1325.6 1041.9 1322.1 1042.4 1321.6 1045.9 1318.4 1045.9 1314.4 1042.1 1312 1044.8 1313.9 1051.6 1312.1 1052.4 1307.9 1063.6 1304.1 1066.4 1304 1071.2 1300.1 1074.4 1299.9 1079.6 1294.1 1084.4 1293.9 1087.6 1292 1088.8 1291.9 1095.6 1288.4 1095.9 1285.2 1090 1280.1 1094.4 1279.9 1101.6 1272.1 1106.4 1271.9 1109.6 1270 1110.8 1269.9 1115.6 1268 1116.8 1268.1 1119.6 1270 1120.8 1269.9 1127.6 1264.8 1128 1262.4 1126.1 1260 1133.2 1262.8 1136 1264.8 1134 1269.2 1134 1270.8 1136 1285.6 1135.9 1287.9 1133.6 1288.1 1128.4 1290.8 1126 1293.2 1128 1294.4 1126.1 1297.6 1125.9 1298.1 1122.4 1301.6 1121.9 1302.1 1118.4 1307.9 1113.6 1308.1 1108.4 1312 1105.2 1312.1 1096.4 1317.9 1091.6 1316 1086.8 1320.4 1082.1 1329.2 1082 1330.4 1080.1 1335.6 1079.9 1336.4 1078.1 1339.6 1077.9 1340.4 1076.1 1343.6 1075.9 1348.8 1072 1351.6 1072.1 1352.8 1074 1355.6 1073.9 1357.2 1072 1359.9 1074.4 1360 1079.2 1361.9 1080.4 1362 1085.2 1364.4 1087.9 1369.6 1085.9 1372.4 1082.1 1375.2 1082 1387.9 1094.4 1387.9 1101.6 1385.6 1103.9 1382.1 1104.4 1382.4 1107.9 1385.6 1107.9 1390.4 1102.1 1393.6 1102.1 1398.4 1107.9 1401.6 1108.1 1406.4 1113.9 1409.6 1114.1 1411.9 1116.4 1412 1121.2 1414.4 1123.9 1421.6 1120.1 1423.9 1122.4 1424.1 1127.6 1426.4 1129.9 1429.9 1130.4 1432 1137.2 1429.2 1140 1416 1140.8 1418.8 1144 1427.9 1144.4 1428 1151.2 1430 1153.2 1427.6 1155.9 1386.8 1156 1385.2 1154 1378.4 1154.1 1369.6 1163.9 1366.4 1164.1 1361.6 1169.9 1354.4 1172.1 1352.1 1174.4 1351.9 1177.6 1344.1 1182.4 1346.4 1185.9 1351.6 1185.9 1358.4 1178.1 1361.6 1177.9 1362.8 1176 1409.2 1176 1414.8 1172 1416.8 1174 1423.2 1174 1424.8 1170 1429.2 1170 1431.2 1172 1432.8 1170 1441.2 1170 1442.4 1168.1 1445.2 1168 1448 1170.8 1446 1172.8 1446.1 1177.6 1449.6 1178.1 1454.4 1183.9 1461.2 1184 1466.8 1180 1473.6 1180.1 1475.9 1182.4 1476.1 1185.6 1482.4 1191.9 1487.2 1192 1488.4 1193.9 1493.2 1194 1494.4 1195.9 1497.6 1196.1 1501.9 1200.4 1502 1205.2 1500.1 1206.4 1499.9 1211.6 1496 1214.8 1496.1 1217.6 1498 1218.8 1498 1225.2 1499.9 1227.6 1493.6 1233.9 1490.4 1233.9 1489.2 1232 1482.8 1232 1477.6 1237.9 1474.1 1238.4 1473.9 1241.6 1468.1 1246.4 1467.9 1249.6 1462.1 1254.4 1461.9 1257.6 1460.1 1258.4 1460 1267.2 1458 1268.8 1458.1 1271.6 1460 1272.8 1459.9 1277.6 1451.2 1286 1450 1285.2 1449.9 1280.4 1445.6 1276.1 1436.8 1276 1431.6 1272.1 1424.8 1272 1419.6 1268.1 1414.4 1267.9 1413.6 1262.1 1411.6 1263.9 1408.4 1263.9 1405.6 1260.1 1398.4 1257.9 1393.2 1252 1382.4 1252.1 1377.6 1257.9 1374.1 1258.4 1373.9 1261.6 1367.6 1267.9 1358.8 1268 1357.2 1270 1350.8 1270 1347.6 1266.1 1338.8 1266 1337.6 1264.1 1332.4 1263.9 1328 1259.2 1328.1 1256.4 1332 1251.2 1331.2 1246 1322.1 1246.4 1324 1253.2 1321.6 1255.9 1312.8 1256 1307.6 1259.9 1304.4 1260.1 1303.6 1261.9 1298.1 1262.4 1297.9 1269.6 1294 1272.8 1294.1 1279.6 1307.2 1280 1309.2 1278 1311.9 1280.4 1312 1303.2 1307.2 1308 1292.8 1308 1291.2 1310 1284.1 1310.4 1284 1335.2 1289.2 1336 1291.2 1334 1292.8 1336 1297.6 1335.9 1301.9 1331.6 1302.1 1328.4 1308.4 1322.1 1311.6 1322.1 1313.9 1324.4 1313.9 1327.6 1312.1 1328.4 1311.9 1331.6 1308 1336.8 1308 1355.2 1306 1356.8 1306 1365.2 1302.1 1368.4 1301.9 1371.6 1300 1372.8 1300 1385.2 1303.9 1390.4 1304 1395.2 1300.1 1400.4 1299.9 1407.6 1294.4 1408.1 1288.1 1416.4 1292 1420.8 1292 1431.2 1290.1 1432.4 1289.9 1435.6 1287.2 1438 1285.6 1436.1 1282.4 1436.1 1281.6 1437.9 1278.4 1438.1 1276.1 1440.4 1275.9 1445.6 1271.6 1449.9 1268.4 1450.1 1266.1 1452.4 1266 1461.2 1270.8 1468 1273.6 1467.9 1276.8 1462 1289.2 1462 1292.8 1466 1303.2 1464 1306.8 1468 1309.6 1467.9 1311.9 1465.6 1311.9 1460.4 1308 1455.2 1307.9 1446.4 1304.1 1443.6 1303.9 1440.4 1302.1 1439.6 1300.1 1434.4 1302.4 1432.1 1305.6 1431.9 1309.9 1427.6 1310.1 1424.4 1313.9 1419.6 1312 1406.8 1315.9 1401.6 1316.1 1398.4 1317.9 1397.6 1318.1 1394.4 1325.6 1391.9 1328.8 1388 1333.6 1388.1 1335.9 1390.4 1336.4 1393.9 1339.9 1393.6 1340 1382.8 1338 1381.2 1338 1374.8 1341.9 1371.6 1342 1368.8 1338.1 1365.6 1338.1 1362.4 1342.4 1358.1 1345.6 1357.9 1352.4 1350.1 1355.6 1349.9 1356.8 1348 1359.6 1348.1 1360.8 1350 1363.6 1349.9 1364.8 1348 1371.2 1348 1374 1350.8 1374 1361.2 1371.6 1363.9 1360.8 1364 1358.1 1366.4 1362.8 1372 1369.2 1372 1374.8 1368 1383.2 1368 1384.4 1369.9 1387.2 1370 1398.4 1362.1 1403.2 1362 1404.4 1360.1 1407.6 1359.9 1410.4 1356.1 1415.6 1356.1 1418 1358.8 1416.1 1367.6 1417.9 1368.4 1418.1 1371.6 1421.9 1374.4 1422.1 1377.6 1425.9 1380.4 1426.1 1385.6 1434 1396.8 1432 1407.2 1436 1413.2 1433.6 1415.9 1430.4 1416.1 1427.6 1419.9 1420.8 1420 1419.6 1418.1 1416.8 1418 1415.2 1420 1402.8 1420 1401.2 1422 1392.8 1422 1391.6 1423.9 1386.8 1424 1385.2 1426 1370.8 1426 1368.8 1424 1366.1 1426.4 1368.4 1429.9 1373.6 1430.1 1377.9 1434.4 1378 1437.2 1370.1 1448.4 1369.9 1453.6 1365.6 1457.9 1362.1 1458.4 1362.1 1465.6 1365.6 1466.1 1370.4 1471.9 1381.2 1472 1386.8 1476 1397.6 1471.9 1398.4 1470.1 1403.2 1470 1404 1471.2 1402.1 1473.6 1408 1476.8 1407.6 1479.9 1404.4 1480.1 1401.6 1483.9 1398.4 1484.1 1397.2 1486 1392.4 1485.9 1391.9 1482.4 1389.2 1480 1386.4 1480.1 1384.1 1482.4 1386 1491.2 1384.1 1492.4 1384 1495.2 1387.9 1498.4 1388.1 1501.6 1390.8 1504 1401.6 1499.9 1403.9 1497.6 1404.1 1492.4 1410.4 1486.1 1413.6 1485.9 1414.8 1484 1416.8 1486 1441.2 1486 1446.8 1482 1459.6 1481.9 1460.4 1478.1 1463.6 1477.9 1464.8 1476 1471.2 1476 1472.8 1474 1475.6 1474.1 1476.8 1476 1485.2 1476 1486.8 1478 1495.2 1478 1496.8 1476 1505.6 1475.9 1508.4 1472.1 1511.6 1471.9 1515.9 1467.6 1516 1460.8 1517.9 1459.6 1518 1456.8 1515.6 1454.1 1510.4 1453.9 1506.1 1449.6 1506.1 1444.4 1513.6 1444.1 1514.1 1447.6 1517.6 1448.1 1518.8 1450 1524 1447.2 1523.6 1444.1 1516.8 1444 1514 1441.2 1514.1 1438.4 1517.9 1435.6 1518 1432.8 1512.1 1429.6 1512 1424.8 1517.9 1419.6 1518 1414.8 1512.1 1409.6 1512.1 1402.4 1514.8 1400 1525.2 1400 1526.4 1398.1 1531.2 1398 1532.8 1396 1543.6 1396.1 1553.9 1406.4 1556 1421.2 1560 1424.8 1559.9 1429.6 1556.4 1430.1 1556.4 1431.9 1559.6 1432.1 1560.8 1434 1567.2 1434 1570.4 1428.1 1575.2 1428 1581.9 1432.4 1581.9 1435.6 1580 1437.2 1583.9 1442.4 1583.9 1445.6 1581.6 1447.9 1574.8 1448 1572.1 1450.4 1572.1 1457.6 1575.6 1457.9 1578.8 1454 1585.6 1455.9 1588.8 1452 1591.6 1452.1 1593.9 1454.4 1593.9 1457.6 1589.6 1461.9 1586.4 1462.1 1585.2 1464 1578.4 1464.1 1577.6 1465.9 1574.4 1466.1 1569.2 1470 1564.8 1470 1562.4 1468.1 1560.1 1470.4 1560 1473.2 1569.2 1474 1571.9 1476.4 1569.9 1485.6 1568 1486.8 1568.1 1493.6 1569.9 1494.4 1570.1 1497.6 1576.4 1503.9 1579.6 1504.1 1584.4 1509.9 1587.6 1509.9 1589.2 1508 1591.9 1510.4 1590 1513.2 1591.9 1514.4 1596 1525.2 1588.8 1526 1586.1 1528.4 1586.1 1531.6 1592 1537.2 1590.1 1538.4 1589.9 1541.6 1586.1 1544.4 1585.9 1547.6 1583.6 1549.9 1578.8 1550 1577.6 1551.9 1574.4 1552.1 1573.2 1554 1564.8 1554 1563.6 1555.9 1560.4 1555.9 1556.1 1551.6 1555.9 1542.4 1553.2 1540 1546.4 1540.1 1540.1 1546.4 1539.9 1549.6 1537.6 1551.9 1534.4 1552.1 1533.9 1555.6 1532.1 1556.4 1534 1558.8 1534 1571.2 1532.4 1571.9 1530.8 1570 1528.1 1572.4 1528 1579.2 1526 1580.8 1527.6 1585.9 1518.8 1586 1516 1583.2 1516.1 1578.4 1517.9 1577.6 1518.4 1574.1 1521.9 1573.6 1523.9 1566.4 1520.4 1566.1 1514.1 1572.4 1513.9 1575.6 1512.1 1576.4 1511.9 1579.6 1508 1584.8 1506 1599.2 1514 1606.8 1514 1611.2 1512 1613.2 1515.9 1618.4 1516 1625.2 1518 1626.8 1518 1631.2 1515.6 1633.9 1512.4 1633.9 1511.6 1630.1 1506.8 1630 1505.9 1633.6 1502.4 1634.1 1500.8 1636 1497.6 1632.1 1494.4 1631.9 1492.1 1629.6 1492.1 1618.4 1496.4 1614.1 1502 1613.2 1501.9 1606.4 1498.4 1605.9 1496.1 1603.6 1496 1596.8 1494 1595.2 1494.1 1592.4 1495.9 1591.6 1496.1 1588.4 1499.9 1585.6 1500 1580.8 1502 1578.8 1499.2 1576 1497.2 1578 1492.4 1578.1 1486.1 1584.4 1486 1589.2 1487.9 1590.4 1490 1597.2 1486.1 1600.4 1486 1603.2 1489.9 1607.6 1486.1 1610.4 1485.9 1613.6 1479.6 1619.9 1474.4 1619.9 1473.2 1616 1468 1616.8 1468 1621.2 1470.4 1623.9 1479.2 1624 1480.4 1622.1 1483.2 1622 1487.9 1626.4 1487.9 1629.6 1485.2 1632 1468 1630.8 1468.1 1635.6 1472.4 1639.9 1479.2 1640 1480.4 1641.9 1483.6 1642.1 1485.9 1644.4 1485.9 1647.6 1481.6 1651.9 1474.4 1652.1 1471.2 1656 1468.1 1655.6 1465.2 1646 1458.4 1646.1 1456.1 1648.4 1456.1 1651.6 1461.6 1652.1 1463.9 1654.4 1464.1 1657.6 1467.9 1660.4 1468.1 1663.6 1469.9 1664.4 1470.4 1671.9 1473.6 1671.9 1475.9 1669.6 1474 1666.8 1478.4 1662.1 1483.2 1662 1489.9 1666.4 1488.1 1669.6 1490.4 1671.9 1493.2 1672 1496 1668.8 1494.1 1667.6 1493.6 1664.1 1490.1 1663.6 1489.9 1660.4 1488 1659.2 1488 1652.8 1489.9 1651.6 1490.1 1648.4 1492 1647.2 1492.1 1642.4 1494.4 1640.1 1497.6 1640.1 1499.9 1642.4 1500 1649.2 1501.9 1650.4 1502.8 1656 1505.9 1655.6 1506.1 1652.4 1510.4 1648.1 1525.2 1644 1526.4 1645.9 1529.6 1646.1 1537.9 1654.4 1538.1 1657.6 1542 1662.8 1542 1667.2 1538.4 1668.1 1537.2 1670 1535.2 1668 1528.4 1668.1 1526 1670.8 1527.9 1672.4 1527.9 1675.6 1525.6 1677.9 1522.1 1678.4 1524 1683.2 1521.6 1685.9 1516.4 1685.9 1515.2 1682 1502.4 1684.1 1500 1686.8 1500 1693.2 1505.9 1698.4 1505.9 1703.6 1498.4 1704.1 1496.1 1706.4 1495.9 1711.6 1491.6 1715.9 1484.4 1718.1 1480.1 1722.4 1482.4 1725.9 1497.2 1726 1504.4 1718.1 1507.6 1717.9 1508.8 1716 1515.2 1716 1524.4 1725.9 1539.6 1726.1 1542 1729.2 1537.6 1733.9 1524.8 1734 1522.1 1736.4 1524 1738.8 1524.1 1743.6 1529.9 1744.4 1530.1 1751.6 1545.9 1764.4 1548.4 1773.9 1553.2 1774 1554.4 1772.1 1557.2 1772 1559.9 1774.4 1560 1779.2 1563.9 1784.4 1564.1 1789.6 1569.9 1794.4 1570.1 1797.6 1572.8 1800 1578 1799.2 1577.9 1796.4 1572 1791.2 1572 1784.8 1576 1779.2 1576 1760.8 1579.9 1757.6 1580.1 1752.4 1584 1747.2 1584 1740.8 1586 1739.2 1585.9 1736.4 1584 1734.8 1585.9 1733.6 1586.1 1728.4 1588.4 1726.1 1591.6 1725.9 1592.4 1724.1 1607.2 1724 1608.8 1726 1663.2 1726 1664.4 1724.1 1667.6 1724.1 1667.9 1727.6 1664.1 1730.4 1663.2 1734 1618.1 1734.4 1618.1 1737.6 1622.4 1741.9 1625.6 1742.1 1631.9 1748.4 1632 1753.2 1633.9 1754.4 1634.8 1758 1639.6 1757.9 1643.9 1753.6 1646.1 1746.4 1649.6 1745.9 1650.8 1744 1654.8 1748 1661.2 1748 1662.8 1746 1665.6 1746.1 1666.8 1748 1673.2 1748 1674.4 1746.1 1677.6 1745.9 1678.1 1742.4 1681.6 1741.9 1682.1 1738.4 1685.9 1737.6 1686.1 1734.4 1688 1733.2 1686.1 1728.4 1691.9 1723.6 1692.1 1720.4 1696.8 1716 1705.2 1716 1706.8 1714 1715.2 1714 1716.4 1715.9 1719.2 1716 1720.4 1714.1 1723.2 1714 1726.4 1717.9 1729.6 1718.1 1738.8 1728 1740.8 1726 1789.2 1726 1792 1729.2 1787.2 1734 1744.8 1734 1742.1 1737.6 1745.6 1738.1 1750.4 1743.9 1753.6 1744.1 1755.9 1746.4 1756.1 1749.6 1766.4 1759.9 1771.6 1760.1 1774.4 1763.9 1779.6 1764.1 1782.4 1767.9 1789.2 1768 1790.4 1769.9 1797.2 1772 1802.8 1768 1821.2 1768 1822.4 1766.1 1827.2 1766 1832.4 1769.9 1835.6 1770.1 1836.4 1771.9 1839.6 1772.1 1846.4 1779.9 1850 1780.8 1850 1785.2 1848 1786.8 1848 1793.2 1846 1794.8 1846.4 1799.9 1849.6 1799.9 1851.9 1797.6 1852 1792.8 1855.9 1787.6 1856.1 1784.4 1858.4 1782.1 1863.2 1782 1864.4 1783.9 1869.6 1784.1 1872 1786.8 1870.1 1788.4 1870 1793.2 1868.1 1794.4 1867.9 1797.6 1864 1800.8 1864 1805.2 1866.4 1807.9 1869.6 1807.9 1875.9 1801.6 1876.1 1798.4 1879.6 1797.9 1880.4 1796.1 1893.6 1796.1 1894.4 1797.9 1897.9 1798.4 1898.1 1801.6 1901.9 1804.4 1902.1 1807.6 1905.9 1810.4 1906.1 1813.6 1913.9 1816.4 1914 1823.2 1916.4 1825.9 1923.6 1826.1 1928.8 1832 1947.6 1832.1 1956.4 1841.9 1959.6 1842.1 1960.8 1844 1973.2 1844 1976.4 1840.1 1985.2 1840 1986.8 1838 2001.2 1838 2002.8 1840 2045.2 1840 2048 1837.2 2048 2.8 2045.2 0;1854.8 30 1913.2 30 1915.9 32.4 1916 35.2 1852.8 36 1852 32.8;1978.8 30 2017.2 30 2019.9 32.4 2019.6 99.9 2016.4 100.1 2014.8 102 2012 99.2 2011.9 38.4 2009.2 36 1978.8 36 1976 33.2;1501.2 50 1499.6 51.9 1496.4 52.1 1495.6 53.9 1492.1 54.4 1492.4 59.9 1503.2 62 1506.8 58 1509.6 58.1 1510.8 60 1521.9 59.6 1521.2 58 1512.4 57.9 1511.6 54.1;1213.2 66 1209.6 69.9 1204.1 70.4 1204.4 75.9 1208.8 72 1217.9 71.6 1217.9 66.4;1143.2 92 1141.6 93.9 1138.4 94.1 1137.6 95.9 1134.4 96.1 1131.6 99.9 1120.4 102.1 1115.6 107.9 1112.4 108.1 1111.9 113.6 1106.1 118.4 1104 125.2 1110.4 131.9 1115.6 132.1 1120.4 137.9 1125.2 138 1127.9 140.4 1127.9 145.6 1125.6 147.9 1122.1 148.4 1122.1 153.6 1129.6 156.1 1135.9 162.4 1134.1 165.6 1139.9 170.4 1140.1 173.6 1151.2 184 1152.8 182 1159.6 181.9 1160.1 178.4 1166 173.2 1166 166.8 1162 161.2 1164 159.2 1164 146.8 1162.1 145.6 1162 140.8 1166 138.8 1164 137.2 1163.9 130.4 1161.6 128.1 1158.4 127.9 1157.6 126.1 1154.4 125.9 1153.9 122.4 1149.6 118.1 1146.4 117.9 1144.1 115.6 1144.1 110.4 1148 107.2 1148 100.8 1146.1 99.6 1145.9 94.4;621.2 96 615.6 103.9 610.4 104.1 605.6 109.9 602.4 110.1 601.2 112 588.8 112 585.2 108 562.8 108 560.1 110.4 560.1 113.6 562.4 115.9 567.6 116.1 570.4 119.9 575.6 120.1 579.9 124.4 580 129.2 582 130.8 582 141.2 580.1 142.4 579.9 147.6 576.1 150.4 576 155.2 574 156.8 575.9 161.6 568.1 166.4 567.9 179.6 560.4 180.1 559.6 181.9 556.4 182.1 551.6 187.9 544.4 190.1 540 194.8 540.1 197.6 542.4 199.9 547.2 200 548.8 198 561.6 199.9 563.9 197.6 564.1 194.4 568.4 190.1 575.6 189.9 578.4 186.1 581.6 185.9 584.8 182 593.6 181.9 599.9 175.6 600.1 170.4 602.4 168.1 605.6 167.9 610.4 160.1 633.2 160 634.4 158.1 637.6 157.9 638.1 154.4 640 153.2 638.1 151.6 638.1 148.4 646.4 140.1 649.6 139.9 659.9 129.6 660 122.8 656.1 117.6 656 110.8 653.6 108.1 644.8 108 639.2 104 637.2 106 632.4 105.9 631.9 102.4 627.6 98.1;523.2 102 520.1 104.4 520.4 107.9 533.9 107.6 533.9 104.4 531.6 102.1;543.2 104 542 104.8 542.4 107.9 547.6 108.1 552.8 112 555.9 109.6 555.9 106.4 553.6 104.1;493.2 112 486.1 116.4 488.4 119.9 492.4 116.1 495.9 115.6 495.9 112.4;1321.2 130 1318.1 132.4 1318 141.2 1314.1 144.4 1314.4 145.9 1321.9 145.6 1324 130.8;469.2 138 464.1 142.4 464.4 145.9 467.6 145.9 471.9 141.6 471.9 138.4;2016.8 160 2020 162.8 2020 225.2 2017.2 228 2012 225.2 2012 162.8 2015.6 161.9;1317.2 160 1314.1 162.4 1313.9 165.6 1310.1 168.4 1309.9 171.6 1308 172.8 1309.9 174.4 1310.1 177.6 1311.9 178.4 1312.1 181.6 1313.9 182.4 1314.1 187.6 1316 188.8 1312 201.2 1318.4 205.9 1325.6 206.1 1330.4 211.9 1333.6 212.1 1335.9 214.4 1335.9 217.6 1332 220.8 1334.4 223.9 1345.6 223.9 1349.9 219.6 1350.4 216.1 1353.6 215.9 1356.4 212.1 1361.6 211.9 1364.8 208 1383.6 212.1 1386.8 216 1397.6 216.1 1401.9 220.4 1402.4 223.9 1409.2 224 1411.9 226.4 1412 233.2 1415.9 236.4 1416 247.2 1417.9 248.4 1418.1 251.6 1422.4 255.9 1431.6 256.1 1435.9 260.4 1436.1 267.6 1446.4 275.9 1453.6 276.1 1458.4 283.9 1463.6 283.9 1465.9 281.6 1466.1 276.4 1470.8 272 1475.6 272.1 1480.4 277.9 1483.6 278.1 1484.8 280 1489.6 280.1 1490.8 282 1495.6 281.9 1496.4 278.1 1503.2 278 1504.8 276 1509.6 276.1 1514.8 280 1519.6 279.9 1520.4 278.1 1523.6 277.9 1525.2 276 1526.8 278 1541.2 278 1542.4 279.9 1547.6 280.1 1550 282.8 1550 291.2 1548 292.8 1548 297.2 1550 298.8 1550 303.2 1548 304.8 1548 315.2 1551.9 315.6 1552.1 308.4 1556 305.2 1555.9 302.4 1554 301.2 1554 292.8 1555.9 291.6 1556.1 286.4 1557.9 285.6 1558.1 282.4 1560 280.8 1550.1 273.6 1549.9 270.4 1545.6 266.1 1542.1 265.6 1541.9 262.4 1540 261.2 1539.6 252.1 1532.8 252 1531.2 250 1528.4 250.1 1527.2 252 1518.4 251.9 1516 249.2 1517.9 247.6 1518 244.8 1515.6 242.1 1512.4 242.1 1509.6 245.9 1506.8 246 1499.2 238 1496.4 238.1 1495.2 240 1490.4 240.1 1485.2 248 1480.8 248 1479.6 246.1 1476.4 245.9 1471.2 240 1460.4 239.9 1457.2 236 1454.4 236.1 1449.6 241.9 1444.4 241.9 1441.6 238.1 1436.8 238 1434.1 235.6 1434 228.8 1432 227.2 1433.9 225.6 1434 222.8 1430.1 219.6 1429.9 216.4 1428 215.2 1428 208.8 1429.9 207.6 1429.9 204.4 1427.6 202.1 1422.8 202 1417.6 207.9 1414.4 207.9 1412.1 205.6 1411.9 202.4 1410.1 201.6 1410 194.8 1408.1 193.6 1407.9 190.4 1399.6 182.1 1394.8 182 1393.2 184 1384.4 183.9 1380.1 179.6 1377.9 172.4 1372.8 168 1370.1 170.4 1369.9 173.6 1363.6 179.9 1356.8 180 1351.2 184 1348.4 183.9 1347.2 182 1340.8 182 1339.6 183.9 1334.4 184.1 1330.8 188 1329.6 186.1 1326.1 185.6 1325.6 182.1 1322.4 181.9 1320.1 179.6 1320 176.8 1324.8 172 1331.2 172 1332.4 173.9 1335.6 173.9 1335.9 170.4 1333.6 168.1 1328.4 167.9 1325.6 164.1 1322.4 163.9 1319.6 160.1;433.2 198 432 198.8 432 209.2 435.2 210 436 198.8;527.2 198 524.1 200.4 523.9 203.6 521.6 205.9 518.4 206.1 516 208.8 517.9 210.4 518.1 213.6 521.6 214.1 522.8 216 525.6 215.9 530 211.2 530 200.8;1940.8 208 1955.6 208.1 1962 216.8 1961.9 221.6 1958.1 224.4 1958.1 227.6 1962.4 231.9 1967.6 232.1 1973.9 238.4 1968.1 246.4 1968 253.2 1965.6 255.9 1962.4 255.9 1957.6 248.1 1950.8 248 1948.1 245.6 1947.9 242.4 1944 237.2 1946 234.8 1944 233.2 1943.9 226.4 1940.1 223.6 1940 218.8 1938 217.2 1938 210.8;749.2 208 744 212.8 744 225.2 747.9 228.4 748.1 233.6 756.4 241.9 759.2 242 764 235.2 764 230.8 762 229.2 762 222.8 765.9 221.6 766.1 218.4 768 217.2 768 212.8 765.2 210;507.2 212 505.6 213.9 502.1 214.4 501.6 217.9 498.1 218.4 498.1 223.6 501.9 224.4 502 229.2 500.1 230.4 499.9 235.6 497.2 238 490.4 237.9 488.1 235.6 488 230.8 486.1 229.6 485.9 226.4 483.2 224 476.8 224 471.2 228 465.2 224 458.8 224 453.2 230 446.8 230 443.6 226.1 440.4 226.1 438.1 229.6 445.9 234.4 446.4 239.9 453.2 240 454.4 238.1 459.2 238 460.1 241.6 462.8 244 465.6 243.9 466.8 242 479.2 242 480.4 240.1 482 240.8 481.9 245.6 474.4 248.1 471.6 251.9 456.8 252 452.8 248 448.1 252.4 448.1 255.6 477.2 256 478.4 254.1 487.2 254 490.4 250.1 495.6 249.9 502.4 242.1 505.9 241.6 506.1 238.4 516 229.2 515.9 220.4;425.2 230 424 230.8 424 235.2 426.4 237.9 435.9 237.6 435.6 234.1;439.2 252 431.2 260 420.4 258.1 418 260.8 418.1 267.6 421.6 267.9 424.8 264 433.6 263.9 436.8 260 441.6 259.9 443.9 257.6 444 254.8 440.4 253.9;1882.8 260 1887.6 260.1 1890 262.8 1890 273.2 1888 274.8 1888 281.2 1891.9 284.4 1892 291.2 1887.2 296 1880.4 293.9 1876 289.2 1876.1 282.4 1884 277.2 1880 271.2 1880 262.8;1169.2 264 1165.6 267.9 1162 268.8 1162.1 275.6 1165.9 278.4 1166.4 281.9 1169.9 282.4 1170 293.2 1172 294.8 1172 301.2 1168.1 306.4 1167.9 313.6 1162 314.8 1162 339.2 1169.6 342.1 1172.4 345.9 1179.2 346 1183.9 341.6 1184.1 336.4 1188 333.2 1187.9 330.4 1186 329.2 1186 320.8 1188 319.2 1188 306.8 1186 305.2 1186 298.8 1188 297.2 1188 270.8 1181.6 264.1 1176.8 264 1175.6 265.9 1172.8 266 1171.6 264.1;1866.8 284 1869.6 284.1 1872 286.8 1871.9 295.6 1867.2 300 1864 297.2 1864 286.8;2014.8 286 2020 288.8 2020 349.2 2017.2 352 2012 351.2 2012 288.8;1912.8 292 1915.9 292.4 1915.9 297.6 1913.2 300 1908.4 299.9 1906.1 296.4;341.2 306 337.6 309.9 334.1 310.4 334.4 313.9 339.6 313.9 343.9 309.6;1795.2 312 1792.1 314.4 1789.9 321.6 1786.1 322.4 1786 327.2 1793.6 330.1 1794.8 332 1801.2 332 1802.4 326.1 1807.2 326 1809.9 323.6 1810 318.8 1806.4 317.9 1801.6 312.1;1267.2 328 1264.1 330.4 1264.1 333.6 1265.9 334.4 1266.4 337.9 1271.6 337.9 1271.9 330.4;1547.2 334 1546 334.8 1545.9 341.6 1544 342.8 1544.8 346 1549.6 345.9 1550.1 342.4 1552 341.2 1551.9 334.4;1854.8 342 1859.9 346.4 1860 349.2 1858.1 350.4 1857.9 353.6 1854.4 354.1 1853.9 357.6 1850.8 360 1847.6 356.1 1844.4 355.9 1840 350.8 1842.8 348 1849.6 347.9;1832.8 352 1835.6 352.1 1838 354.8 1838 361.2 1836.1 362.4 1836 369.2 1834 370.8 1835.2 380 1830.8 380 1828.1 377.6 1828 368.8 1826 367.2 1826.1 364.4 1830 359.2 1830.1 354.4;2014.8 412 2017.6 412.1 2020 414.8 2020 475.2 2016.4 476.1 2015.2 478 2012 475.2 2012 414.8;981.2 422 979.2 424 970.4 424.1 966.1 428.4 966 433.2 964 434.8 964 443.2 960 446.8 960 453.2 961.9 454.4 962.1 457.6 965.9 460.4 966.1 463.6 978 474.8 977.6 477.9 974.1 478.4 971.6 485.9 964.1 486.4 964 491.2 977.2 492 979.9 494.4 980 505.2 981.9 506.4 982 511.2 984 512.8 986 531.2 992 536.8 992 541.2 990 542.8 990.1 549.6 993.6 550.1 1003.9 560.4 1002 562.8 1002 567.2 1005.2 568 1010.4 564.1 1017.6 563.9 1023.9 557.6 1021.9 548.4 1020 547.2 1020 536.8 1024 533.2 1024 510.8 1027.9 505.6 1028 500.8 1026.1 499.6 1025.9 496.4 1022.1 493.6 1022 488.8 1020.1 487.6 1019.9 484.4 1017.6 482.1 1014.4 481.9 1009.6 476.1 1004.1 475.6 1004.1 472.4 1006 471.2 1006 464.8 1008 462.8 1004 457.2 1003.9 448.4 994.1 439.6 993.9 436.4 992 435.2 991.9 430.4 983.6 422.1;447.2 424 445.6 425.9 442.4 426.1 434.1 434.4 436 436.8 435.6 439.9 420.8 440 419.2 438 410.4 438.1 408.1 440.4 407.9 443.6 402.1 448.4 401.9 453.6 399.6 455.9 396.4 456.1 389.6 463.9 384.4 463.9 381.2 460 360.8 460 360.1 465.6 367.6 466.1 366 469.2 368.8 472 381.2 472 382.4 470.1 387.2 470 388.4 471.9 391.6 472.1 391.6 475.9 384.4 478.1 382 480.8 382.1 487.6 388.4 493.9 393.2 494 394.8 492 411.2 492 414.4 495.9 421.6 496.1 422.1 499.6 428.8 504 445.2 504 446.4 502.1 449.2 502 450.8 504 463.2 504 464.8 506 471.6 505.9 471.9 502.4 468 499.2 468 484.8 470 483.2 470.1 476.4 474.4 472.1 481.2 472 482.8 470 487.2 470 492.4 473.9 495.6 473.9 499.9 469.6 500 462.8 498.1 461.6 497.6 458.1 494.1 457.6 489.9 446.4 487.6 444.1 484.4 443.9 480.1 439.6 479.6 432.1 476.4 431.9 474.8 430 469.6 433.9 462.8 434 461.6 432.1 456.8 432 454.1 429.6 453.6 424.1;1559.2 428 1556 430.8 1557.9 443.6 1552 448.8 1552.1 453.6 1554.8 456 1558 453.2 1556.4 450.1 1563.6 449.9 1570 443.2 1570 436.8 1568.1 435.6 1567.9 432.4 1563.6 428.1;1836.8 444 1839.6 444.1 1842.4 447.9 1845.6 448.1 1848.4 451.9 1851.6 452.1 1851.9 457.6 1848.4 456.1 1842.4 461.9 1834 453.2 1834 448.8 1835.9 447.6;1549.2 464 1548 464.8 1548 471.2 1550 473.2 1548 474.8 1548 485.2 1551.9 488.4 1552.1 491.6 1559.9 498.4 1560.1 501.6 1562 502.8 1562 511.2 1560.1 512.4 1559.9 515.6 1550.1 524.4 1547.9 531.6 1540.1 538.4 1539.6 541.9 1536.4 541.9 1535.6 538.1 1532.1 538.4 1532 555.2 1533.6 555.9 1538.8 552 1541.6 553.9 1544.8 550 1549.2 550 1550.8 552 1552.8 550 1559.2 550 1561.9 552.4 1562.1 555.6 1565.6 556.1 1567.2 558 1573.9 551.6 1576.1 544.4 1579.9 541.6 1582.1 534.4 1585.9 531.6 1586.1 524.4 1591.6 523.9 1592.4 522.1 1595.6 521.9 1597.9 519.6 1598 496.8 1593.6 492.1 1588.8 492 1587.2 490 1576.4 489.9 1571.9 478.4 1562.4 477.9 1558.1 473.6 1557.6 470.1 1556.1 470.4 1555.6 473.9 1552.4 473.9 1554 470.8 1552 468.8 1553.9 467.6 1554 464.8;1157.2 484 1154.1 486.4 1154 489.2 1158 492.8 1157.9 507.6 1155.6 509.9 1150.4 510.1 1146.1 514.4 1145.9 517.6 1144 518.8 1144.1 521.6 1146 522.8 1145.9 527.6 1137.6 537.9 1134.1 536.4 1134 541.2 1136 543.2 1132.1 546.4 1129.9 557.6 1127.6 559.9 1124.4 560.1 1120.1 564.4 1120 569.2 1118 570.8 1120.1 581.6 1124 584.8 1124 591.2 1120 596.8 1120 615.2 1118.1 616.4 1118 619.2 1119.9 620.4 1120 625.2 1121.9 626.4 1122.1 629.6 1129.9 636.4 1130.1 645.6 1133.6 644.1 1137.9 648.4 1138 665.2 1136.1 666.4 1136 669.2 1140.8 674 1147.6 671.9 1151.9 667.6 1152.4 664.1 1155.6 663.9 1156.4 662.1 1159.6 661.9 1161.9 659.6 1162 654.8 1160.1 653.6 1160.1 650.4 1161.9 649.6 1162.1 646.4 1165.9 643.6 1166.1 640.4 1168 639.2 1168.1 634.4 1174 631.2 1173.9 628.4 1171.6 626.1 1166.8 626 1159.6 633.9 1154.4 633.9 1144.1 623.6 1143.9 618.4 1142.1 617.6 1141.9 614.4 1138.1 611.6 1137.9 608.4 1136 607.2 1135.9 602.4 1132 597.2 1132.1 594.4 1138.4 588.1 1141.6 587.9 1145.9 583.6 1146.1 580.4 1152.4 574.1 1155.6 573.9 1157.9 571.6 1158 568.8 1156.1 566.4 1158.4 564.1 1163.6 563.9 1168 557.2 1168 552.8 1166.1 551.6 1166 548.8 1168 547.2 1168.1 536.4 1172 533.2 1172 508.8 1174 507.2 1174 500.8 1168.1 495.6 1165.9 488.4 1158.4 485.9;559.2 504 556.1 506.4 556 513.2 562.4 519.9 567.9 519.6 568 512.8 570.8 510 577.6 512.1 581.9 516.4 582.4 519.9 585.6 519.9 587.9 517.6 587.9 512.4 583.6 508.1 572.8 508 567.2 504;581.2 524 577.6 527.9 572.4 528.1 572.1 531.6 581.6 531.9 583.9 529.6 584 524.8;1505.2 534 1503.6 535.9 1500.4 536.1 1499.6 537.9 1496.4 538.1 1495.6 539.9 1484.4 542.1 1482.1 544.4 1482.1 547.6 1483.6 547.9 1484.8 546 1491.6 545.9 1492.8 544 1501.2 544 1502.8 542 1511.6 541.9 1511.9 534.4;2016.8 536 2020 538.8 2020 599.2 2017.6 601.9 2012.8 602 2010.8 604 2008.1 601.6 2008 598.8 2012 593.2 2012 538.8 2015.6 537.9;1075.2 568 1074 568.8 1074.1 573.6 1077.6 574.1 1080.4 577.9 1083.6 577.9 1083.9 574.4 1077.6 568.1;1095.2 584 1092.1 586.4 1092 589.2 1094.4 591.9 1097.2 592 1099.9 589.6 1100 586.8 1097.6 584.1;1015.2 588 1014 591.2 1017.9 594.4 1018.1 597.6 1025.6 599.9 1025.9 596.4 1023.6 594.1 1020.4 593.9 1018.1 591.6 1017.9 588.4;1069.2 592 1066 594.8 1068 601.2 1065.6 603.9 1054.4 604.1 1047.2 612 1044.4 611.9 1043.2 608 1040.1 610.4 1040 621.2 1042.4 623.9 1047.6 623.9 1048.4 620.1 1055.2 620 1056.4 618.1 1059.6 617.9 1064.8 612 1071.2 612 1076.4 615.9 1083.2 616 1084.8 618 1087.9 615.6 1084.1 611.6 1083.9 608.4 1076.1 601.6 1075.9 596.4;1105.2 596 1102.1 598.4 1102 601.2 1104 602.8 1104.1 609.6 1106.4 611.9 1109.2 612 1110 598.8 1106.4 597.9;797.2 608 794.1 610.4 794 615.2 795.9 616.4 796.1 621.6 799.2 622 805.9 615.6 806 612.8 801.6 608.1;1491.2 612 1486.1 616.4 1486 621.2 1484.1 622.4 1483.9 627.6 1480.1 630.4 1479.9 635.6 1470.1 644.4 1469.9 649.6 1466.1 652.4 1466 657.2 1464 658.8 1466 660.8 1466 665.2 1462.1 666.4 1462 673.2 1460 674.8 1459.9 683.6 1451.6 691.9 1446.8 692 1445.2 694 1442.4 693.9 1441.2 692 1430.8 692 1429.2 694 1422.1 694.4 1420.1 701.6 1428.4 709.9 1431.6 709.9 1432.8 708 1453.2 708 1456.4 704.1 1463.2 704 1465.9 701.6 1466.1 698.4 1468 697.2 1468 686.8 1469.9 685.6 1470.1 680.4 1471.9 679.6 1472.1 676.4 1476 671.2 1474.1 662.4 1481.6 659.9 1491.9 649.6 1489.9 640.4 1488 638.8 1489.9 637.6 1490.1 634.4 1497.9 627.6 1498.1 622.4 1502 619.2 1501.9 616.4 1499.6 614.1;811.2 634 807.6 637.9 804.1 638.4 804.4 641.9 809.2 642 810.4 643.9 813.2 644 815.9 641.6 815.9 636.4;1285.2 636 1276.1 644.4 1273.9 651.6 1270.1 654.4 1270 663.2 1267.6 665.9 1258.8 664 1255.6 667.9 1252.4 668.1 1251.2 670 1244.4 669.9 1243.9 666.4 1237.2 662 1232.4 662.1 1228.1 666.4 1227.2 670 1222.8 670 1221.2 668 1212.8 668 1209.2 664 1186.8 664 1185.6 665.9 1180.8 666 1179.2 668 1174.8 668 1173.2 666 1166.8 666 1160.1 670.4 1157.6 677.9 1154.4 678.1 1152.1 680.4 1152.1 685.6 1158.8 692 1163.2 692 1164.8 690 1169.2 690 1170.8 692 1191.2 692 1193.2 690 1200.4 697.9 1207.2 698 1208.4 696.1 1213.2 696 1214.4 697.9 1217.6 698.1 1220.8 702 1223.6 701.9 1224.8 700 1229.6 699.9 1230 694.8 1231.2 694 1232.4 695.9 1237.2 696 1238.4 697.9 1241.6 698.1 1242.4 701.9 1255.2 700 1258.4 703.9 1263.6 704.1 1268.8 708 1273.2 708 1274.4 706.1 1285.6 703.9 1288.8 700 1291.6 700.1 1298.8 708 1313.6 707.9 1319.9 701.6 1320.1 696.4 1323.9 693.6 1324.1 688.4 1327.9 685.6 1327.6 676.1 1324.4 675.9 1323.2 674 1308.8 674 1307.6 675.9 1304.4 676.1 1301.6 679.9 1298.4 680.1 1297.2 682 1292.4 682.1 1291.2 684 1286.8 684 1283.6 680.1 1274.8 680 1272.1 677.6 1274 675.2 1274.1 670.4 1277.9 667.6 1278.1 662.4 1285.9 655.6 1286 650.8 1288 649.2 1288 638.8;2014.8 662 2020 664.8 2020 723.2 2015.2 728 2012 725.2 2012 664.8;1936.8 678 1939.6 678.1 1942 680.8 1941.9 685.6 1939.2 688 1936.4 687.9 1935.9 684.4 1934 683.2;1692.8 692 1697.6 692.1 1700 694.8 1699.9 697.6 1695.2 702 1692.4 701.9 1691.9 698.4 1690 697.2;385.2 702 383.2 704 374.4 704.1 370.1 708.4 370.4 713.9 379.2 714 382.8 718 387.2 718 388.8 716 399.2 716 400.4 717.9 403.9 717.6 401.6 708.1 392.4 707.9 387.6 702.1;1682.8 704 1685.6 704.1 1689.9 708.4 1690 711.2 1688.1 712.4 1687.9 715.6 1684.1 718.4 1683.9 721.6 1680.8 724 1674.1 719.6 1674 716.8 1677.9 711.6 1678.1 708.4;1720.8 704 1731.2 704 1733.9 706.4 1730 729.2 1738 734.8 1737.9 737.6 1736 738.8 1735.9 747.6 1733.6 749.9 1728.4 750.1 1727.2 752 1724.4 751.9 1721.6 748.1 1716.4 747.9 1714 745.2 1714 734.8 1718 729.2 1718 724.8 1716 723.2 1716 708.8;1694.8 718 1696.8 720 1705.6 720.1 1708 722.8 1707.9 727.6 1705.6 729.9 1702.8 730 1701.6 728.1 1696.8 728 1695.6 726.1 1692.4 725.9 1690 722.8;1285.2 728 1280 732.8 1284.4 737.9 1291.2 736 1294.4 739.9 1299.2 740 1303.9 735.6 1297.6 728.1 1294.4 728.1 1291.6 731.9 1288.8 732;1694.8 732 1701.6 732.1 1704 734.8 1704 741.2 1701.6 743.9 1692.8 744 1690.8 746 1692 734.8;1676.8 734 1679.6 734.1 1681.9 736.4 1682.1 739.6 1683.9 740.4 1683.6 747.9 1674.1 747.6 1674 736.8;1581.2 738 1576.1 742.4 1575.9 745.6 1573.6 747.9 1566.8 748 1564.1 750.4 1564 757.2 1565.9 758.4 1566.1 761.6 1569.6 762.1 1570.1 765.6 1572 766.8 1572.1 785.6 1578.4 791.9 1589.2 796 1596 789.2 1596 772.8 1598 771.2 1598 764.8 1594.1 759.6 1593.9 756.4 1586.1 749.6 1585.9 740.4;457.2 752 450 756.8 450.1 763.6 456.8 770 458 769.2 458 764.8 456.1 763.6 456 760.8 460 757.2 459.9 754.4;1686.8 760 1693.6 760.1 1695.9 762.4 1695.9 765.6 1693.6 767.9 1690.4 767.9 1686.1 763.6;561.2 766 558.1 768.4 556.4 777.9 559.6 777.9 560.1 774.4 563.9 771.6 563.9 768.4;751.2 768 742 774.8 742 783.2 744 784.8 744 791.2 748.4 795.9 771.2 796 776.8 800 785.2 800 786.8 798 791.2 798 792.8 800 799.2 800 803.9 795.6 805.9 786.4 803.6 784.1 800.4 783.9 797.6 780.1 786.4 779.9 779.2 772 762.8 772 757.6 768.1;719.2 772 716.1 774.4 715.9 777.6 713.6 779.9 711.6 778.1 708.4 778.1 697.6 789.9 690.1 792.4 689.9 799.6 684.4 800.1 683.9 803.6 680.1 806.4 679.9 815.6 678.1 816.4 677.9 819.6 676.1 820.4 675.9 823.6 672 828.8 672 835.2 674 837.2 672.1 838.4 671.9 841.6 668.1 844.4 668 851.2 666 852.8 666.1 855.6 668 856.8 668 881.2 666 882.8 666 889.2 667.9 890.4 668 895.2 661.6 903.9 658.4 903.9 657.2 902 652.1 902.4 652 921.2 654 922.8 654 929.2 652.1 930.4 652 935.2 653.6 935.9 658.4 932.1 663.2 932 665.6 930.1 668 932.8 668.1 939.6 672.8 944 674.4 942.1 677.6 941.9 678.4 940.1 685.2 940 687.9 937.6 688 930.8 686.1 929.6 686 924.8 687.9 923.6 688 918.8 684.1 915.6 684 912.8 687.6 911.9 691.9 907.6 692 900.8 696 895.2 696 884.8 698 883.2 698 872.8 696 870.8 701.2 870 703.6 871.9 706 869.2 706.1 860.4 709.6 859.9 714 855.2 711.2 852 705.2 858 702.4 857.9 700 855.2 700 848.8 702 847.2 702 832.8 704 831.2 704.1 820.4 711.9 813.6 712.1 808.4 715.9 805.6 716.1 800.4 720.4 796.1 731.2 796 732.4 794.1 736 793.2 735.9 790.4 734 789.2 735.9 776.4 731.2 772 728.4 772.1 727.2 774 722.8 774 721.6 772.1;2008.8 786 2013.6 786.1 2020 790.8 2020 849.2 2017.2 852 2012 851.2 2012 794.8 2008.1 789.6;1083.2 788 1082 788.8 1082.4 791.9 1087.6 792.1 1088.4 795.9 1093.9 797.6 1093.6 792.1;819.2 796 817.6 797.9 814.4 798.1 813.9 801.6 810.1 804.4 810 811.2 811.9 812.4 812.1 817.6 817.9 822.4 818.1 825.6 819.9 826.4 820.1 833.6 824 836.8 824.1 845.6 825.9 846.4 828.1 853.6 832 856.8 831.9 861.6 828 866.8 828 885.2 829.9 886.4 830.1 891.6 846.4 907.9 849.6 906.1 856.4 913.9 867.2 914 870.4 919.9 879.6 920.1 883.9 924.4 884.1 927.6 886.4 929.9 888.4 928.1 891.6 928.1 898.4 935.9 911.6 936.1 913.9 938.4 914.1 943.6 922.4 951.9 927.6 952.1 928.4 955.9 935.6 956.1 938.8 960 949.6 955.9 951.9 953.6 952 948.8 948 943.2 948 934.8 946 933.2 943.9 918.4 938 913.2 938.1 910.4 940 909.2 939.9 904.4 938.1 903.6 937.9 900.4 936.1 899.6 935.9 896.4 933.6 894.1 931.2 896 926.4 896.1 924.1 898.4 923.9 901.6 918.1 906.4 923.9 912.4 923.9 915.6 910.8 918 908 915.2 909.9 906.4 906.4 905.9 905.6 904.1 902.4 904.1 901.2 906 890.8 906 889.2 908 884.8 908 883.2 906 876.8 906 873.6 902.1 870.8 904 868.1 901.6 867.6 896.1 862.4 895.9 857.6 890.1 850.8 890 848.1 887.6 847.9 880.4 842.1 875.6 841.9 872.4 838 867.2 838 856.8 840 855.2 840 832.8 838 831.2 838 816.8 834.1 811.6 833.9 808.4 830.1 805.6 829.9 802.4 826.4 801.9 821.6 796.1;1207.2 800 1202.1 804.4 1201.9 809.6 1197.6 813.9 1192 814.8 1192.1 817.6 1204.4 829.9 1209.9 825.6 1210.1 822.4 1212.4 820.1 1235.2 820 1237.9 817.6 1234.1 813.6 1233.9 810.4 1230.4 809.9 1221.6 800.1;1139.2 802 1138 802.8 1138 809.2 1140.4 811.9 1143.6 812.1 1146.8 816 1153.9 815.6 1154.1 812.4 1156 811.2 1155.6 806.1 1150.8 806 1149.6 804.1;1514.8 818 1519.2 818 1521.9 820.4 1521.9 823.6 1519.6 825.9 1514.8 826 1512.1 823.6 1512.1 820.4;1167.2 824 1164 826.8 1166 828.8 1166 833.2 1164 834.8 1163.9 843.6 1161.2 846 1154.8 844 1152.1 846.4 1151.9 851.6 1148.1 854.4 1144 865.2 1151.2 866 1152.4 867.9 1157.2 868 1158.8 870 1167.2 870 1168.8 872 1170.8 870 1175.2 870 1176.1 873.6 1179.2 874 1185.9 867.6 1186.1 864.4 1189.9 861.6 1190.1 858.4 1191.9 857.6 1192 848.8 1196 843.2 1196 834.8 1185.6 824.1 1182.4 824.1 1179.2 828 1172.8 828 1169.6 824.1;617.2 842 616 842.8 616 847.2 617.9 848.4 618.4 851.9 621.6 852.1 622.8 854 629.2 854 631.9 851.6 631.9 848.4 627.6 844.1 625.2 846 620.8 846 619.9 842.4;639.2 844 636.1 847.6 645.6 855.9 648 853.2 647.9 846.4 640.8 846;627.2 860 624.1 862.4 624 867.2 626.4 869.9 629.2 870 631.9 867.6 632 862.8 629.6 860.1;639.2 864 636.1 866.4 636.1 869.6 638.4 871.9 643.6 872.1 646 874.8 645.9 877.6 640 882.8 643.2 886 651.9 877.6 652 866.8 649.2 864;1139.2 874 1133.2 880 1104.8 880 1103.2 882 1098.8 882 1097.2 880 1086.8 880 1085.2 882 1074.8 882 1073.6 885.9 1070.4 886.1 1065.6 889.9 1060.4 890.1 1055.2 894 1046.8 894 1045.6 895.9 1042.4 896.1 1040 898.8 1040 909.2 1043.9 912.4 1044 915.2 1040 919.2 1043.9 924.4 1044 933.2 1045.9 934.4 1046 939.2 1047.9 940.4 1048.1 943.6 1050.8 946 1055.2 946 1056.8 944 1079.2 944 1084.4 940.1 1089.2 940 1090.8 938 1097.6 937.9 1098.8 934 1103.2 934 1105.2 936 1109.9 931.6 1110.1 926.4 1116.4 920.1 1119.6 919.9 1124.4 912.1 1137.2 912 1142.8 906 1147.2 906 1148.8 908 1151.6 907.9 1152.8 906 1155.6 906.1 1156.8 908 1158.8 906 1165.2 906 1167.2 908 1168.4 906.1 1171.9 905.6 1172.1 902.4 1174.4 900.1 1176.4 901.9 1179.6 901.9 1182 899.2 1182 892.8 1180.1 891.6 1180 886.8 1178.1 885.6 1177.6 882.1 1162.8 882 1159.6 878.1;955.2 884 951.6 887.9 948.1 888.4 948 901.2 950 902.8 950.1 909.6 953.6 910.1 956 912.8 955.9 915.6 954 916.8 954.1 919.6 956 920.8 956 927.2 954 929.2 957.9 932.4 958 939.2 959.9 940.4 962.4 951.9 967.6 951.9 972.8 948 977.6 948.1 982.8 952 989.2 952 990.8 950 1001.2 950 1002.8 948 1004.8 950 1007.6 949.9 1008.8 948 1023.2 948 1026.8 952 1033.2 952 1035.9 949.6 1036 944.8 1037.9 943.6 1038 940.8 1036.1 939.6 1035.9 934.4 1032.4 933.9 1030.1 931.6 1030 926.8 1032 924.8 1030 923.2 1029.9 916.4 1024 915.2 1024.1 912.4 1027.9 909.6 1028 906.8 1021.6 900.1 996.8 900 991.6 896.1 988.4 895.9 987.6 894.1 982.4 893.9 978.1 889.6 977.6 884.1 968.8 886 967.2 884;2014.8 912 2018 914.8 2018 975.2 2015.2 978 2012 975.2 2012 914.8;657.2 944 654 946.8 654 957.2 656.8 960 660 957.2 660 946.8;1586.8 946 1589.6 946.1 1591.9 948.4 1592 951.2 1590 952.8 1589.9 959.6 1587.6 961.9 1582.8 962 1581.6 960.1 1578.4 959.9 1576 956.8;1536.8 948 1540 950.8 1539.9 957.6 1533.6 963.9 1530.4 963.9 1526.1 959.6 1526.1 952.4 1533.6 951.9;679.2 950 677.2 952 670.4 952.1 668.1 954.4 668 969.2 670 970.8 669.6 975.9 664.4 977.9 661.6 970.1 658.4 969.9 657.2 968 650.8 968 649.9 975.6 646.4 976.1 644.1 978.4 644.1 981.6 648 986.8 647.9 989.6 646 990.8 646 995.2 649.9 998.4 650 1007.2 644 1013.2 652.4 1019.9 657.6 1019.9 658.4 1018.1 661.6 1017.9 663.2 1016 668.4 1019.9 673.2 1020 678.4 1016.1 685.6 1015.9 689.9 1011.6 689.9 1008.4 688 1007.2 688 998.8 686 997.2 686 988.8 684 987.2 684 978.8 682 977.2 682 958.8 683.9 957.6 684 952.8 681.6 950.1;1568.8 960 1571.6 960.1 1573.9 962.4 1573.9 965.6 1571.6 967.9 1568.4 967.9 1566.1 965.6 1566.1 962.4;631.2 962 630 962.8 630 967.2 632 968.8 632 983.2 633.2 984 634 974.8 637.9 973.6 638 968.8 634.1 965.6 633.9 962.4;887.2 1016 881.2 1022 878.4 1021.9 877.2 1020 866.8 1020 860.1 1024.4 859.9 1029.6 858.1 1030.4 857.9 1033.6 856 1034.8 855.9 1039.6 854 1040.8 854 1045.2 860.4 1053.9 863.9 1054.4 864.4 1057.9 871.2 1058 873.2 1056 874.4 1057.9 877.6 1058.1 878.8 1060 883.6 1060.1 884.8 1062 895.2 1062 896.1 1058.4 903.9 1051.6 903.9 1034.4 901.6 1032.1 898.4 1031.9 897.6 1030.1 894.4 1029.9 890.1 1025.6 890 1020.8 892 1018.8 889.6 1016.1;693.2 1024 687.6 1029.9 682.4 1030.1 680 1032.8 680 1047.2 682 1048.8 682.1 1057.6 683.9 1058.4 686.1 1065.6 689.9 1066.4 690.4 1069.9 693.6 1070.1 694.8 1072 699.6 1072.1 705.9 1078.4 706.1 1081.6 709.6 1082.1 719.9 1092.4 720.1 1095.6 723.9 1098.4 724.4 1101.9 729.6 1101.9 731.9 1099.6 732.1 1096.4 733.9 1095.6 734.1 1092.4 735.9 1091.6 736.1 1088.4 737.9 1087.6 737.9 1080.4 734.1 1079.6 734 1074.8 731.6 1072.1 724.8 1072 721.6 1068.1 718.4 1067.9 716.1 1065.6 715.9 1062.4 712.1 1059.6 711.9 1054.4 709.6 1052.1 706.4 1051.9 705.6 1050.1 702.4 1049.9 696.1 1043.6 696 1026.8;2012.8 1038 2015.6 1038.1 2018 1040.8 2018 1099.2 2015.2 1102 2012 1099.2;455.2 1104 453.6 1105.9 450.1 1106.4 450 1111.2 453.9 1114.4 455.9 1121.6 449.6 1129.9 446.4 1130.1 444 1132.8 451.9 1140.4 452.1 1145.6 456 1150.8 456.1 1161.6 462 1162.8 460.1 1164.4 459.9 1167.6 456 1170.8 456 1189.2 457.9 1190.4 458 1193.2 456.1 1194.4 456 1199.2 454 1200.8 454 1207.2 463.6 1208.1 464.1 1221.6 466.4 1223.9 469.6 1224.1 470.4 1225.9 473.9 1226.4 471.9 1231.6 470.1 1232.4 469.9 1237.6 468 1238.8 468 1247.2 471.9 1252.4 472.1 1255.6 473.9 1256.4 474.1 1259.6 480.8 1266 483.6 1265.9 488.8 1260 491.6 1260.1 494 1262.8 494 1267.2 490.1 1272.4 487.9 1283.6 485.6 1285.9 482.4 1286.1 481.9 1289.6 480 1290.8 482.1 1307.6 483.9 1308.4 484.4 1311.9 489.2 1312 491.9 1314.4 492 1319.2 495.9 1322.4 496.1 1327.6 499.6 1328.1 501.9 1330.4 504.1 1337.6 508.4 1341.9 511.6 1342.1 512.8 1344 517.6 1343.9 518.4 1342.1 521.9 1341.6 522.1 1338.4 524.8 1336 527.6 1336.1 532.4 1341.9 537.6 1341.9 538.4 1340.1 541.6 1339.9 555.9 1325.6 556 1320.8 558.4 1318.1 563.2 1318 565.9 1315.6 565.9 1310.4 556 1300.8 557.9 1299.6 558.1 1296.4 566.4 1288.1 569.6 1287.9 575.9 1281.6 577.9 1272.4 575.6 1270.1 572.4 1270.1 570.1 1272.4 569.9 1277.6 568.1 1278.4 567.9 1281.6 565.6 1283.9 554.4 1288.1 549.6 1293.9 546.4 1294.1 541.6 1299.9 534.1 1297.6 532 1290.8 535.9 1285.6 536 1280.8 533.6 1278.1 530.8 1280 528.1 1277.6 528 1270.8 531.9 1265.6 532 1258.8 533.9 1257.6 536 1250.8 534.1 1249.6 533.9 1246.4 530.1 1243.6 530 1240.8 531.9 1239.6 532.1 1236.4 535.9 1233.6 536.1 1226.4 541.9 1221.6 542.1 1218.4 543.9 1217.6 544 1208.8 545.9 1207.6 545.9 1204.4 541.6 1200.1 538.4 1199.9 536.1 1197.6 536 1190.8 534.1 1189.6 533.9 1186.4 530.4 1185.9 529.9 1182.4 526.4 1181.9 525.6 1178.1 508.8 1180 500.1 1171.6 499.9 1168.4 498 1167.2 500 1165.2 498 1163.2 498 1156.8 492 1147.2 492 1138.8 490 1137.2 490 1130.8 488.1 1129.6 487.9 1124.4 479.6 1116.1 466.4 1115.9 462.1 1111.6 461.9 1108.4 457.6 1104.1;725.2 1116 723.6 1117.9 720.1 1118.4 719.9 1121.6 712.1 1128.4 711.9 1131.6 707.6 1135.9 704.4 1136.1 703.6 1137.9 692.4 1142.1 688 1146.8 688 1157.2 692 1162.8 690.1 1164.4 690.1 1167.6 704 1180.8 704 1193.2 700 1198.8 702 1200.8 702.1 1207.6 705.9 1210.4 706.4 1213.9 713.6 1216.1 718.4 1223.9 733.6 1224.1 735.9 1226.4 736 1233.2 738.4 1235.9 745.2 1234 746.4 1235.9 751.6 1236.1 756.4 1241.9 759.6 1242.1 764.4 1247.9 773.6 1248.1 774.4 1249.9 777.6 1250.1 780.8 1254 793.2 1254 794.8 1258 801.2 1258 803.6 1256.1 809.9 1262.4 810.1 1265.6 814 1268.8 814 1273.2 812 1275.2 814 1276.8 814 1285.2 815.9 1286.4 816 1289.2 812.1 1294.4 812.1 1297.6 816.8 1302 819.6 1301.9 820.8 1300 829.2 1300 830.4 1298.1 833.6 1297.9 836 1295.2 836 1286.8 837.9 1285.6 838 1280.8 836.1 1279.6 836 1274.8 834.1 1273.6 831.9 1262.4 822.1 1253.6 821.6 1246.1 818.4 1245.9 817.2 1244 808.4 1243.9 802.1 1237.6 801.9 1234.4 798.4 1233.9 797.9 1230.4 794.1 1229.6 793.6 1226.1 786.4 1225.9 785.2 1222 783.2 1224 778.4 1224.1 773.2 1228 758.4 1227.9 751.6 1220.1 744.4 1219.9 736.1 1211.6 736 1206.8 733.6 1204.1 730.4 1204.1 727.6 1207.9 724.8 1208 723.6 1206.1 720.4 1205.9 714.1 1199.6 712.1 1186.4 716.8 1182 721.6 1183.9 722 1178.8 720.1 1177.6 719.9 1174.4 712.1 1167.6 712.1 1160.4 715.9 1157.6 716.1 1154.4 718.4 1152.1 720.8 1154 725.2 1154 726.4 1152.1 729.6 1151.9 733.9 1147.6 734.1 1144.4 736 1143.2 736.1 1138.4 740 1133.2 737.9 1126.4 734.1 1125.6 731.9 1118.4 729.6 1116.1;1411.2 1140 1400.8 1140 1400 1143.2 1409.2 1144 1411.9 1141.6;1243.2 1140 1240.1 1144.4 1240 1147.2 1242.4 1149.9 1245.2 1150 1248 1144.8 1246.1 1143.6 1245.9 1140.4;2012.8 1164 2015.6 1164.1 2018 1166.8 2018 1225.2 2015.2 1228 2012 1225.2;731.2 1172 728 1183.2 731.2 1184 732.4 1182.1 735.2 1182 737.9 1184.4 737.9 1187.6 730 1192.8 732.4 1195.9 735.2 1196 740.4 1190.1 743.6 1189.9 751.9 1181.6 752 1174.8 749.2 1172;1425.2 1212 1423.2 1214 1416.4 1214.1 1415.9 1217.6 1413.6 1219.9 1410.1 1220.4 1410 1225.2 1412 1227.2 1408 1230.8 1408.1 1249.6 1410.8 1252 1412.8 1250 1417.6 1250.1 1418.8 1254 1422.8 1250 1431.2 1250 1435.9 1254.4 1436.4 1259.9 1443.6 1259.9 1446.4 1256.1 1449.6 1255.9 1451.9 1253.6 1452 1242.8 1454 1241.2 1453.9 1236.4 1450.1 1233.6 1450 1228.8 1448 1227.2 1447.9 1218.4 1445.6 1216.1 1442.4 1215.9 1441.6 1214.1 1438.4 1213.9 1437.2 1212;1628.8 1266 1637.2 1266 1638.8 1268 1645.6 1266.1 1649.9 1270.4 1650.1 1273.6 1653.6 1274.1 1654.8 1276 1665.6 1271.9 1666.4 1266.1 1671.2 1266 1672.4 1267.9 1675.2 1268 1676.4 1266.1 1679.2 1266 1684.4 1271.9 1695.6 1272.1 1702.4 1279.9 1711.6 1280.1 1719.9 1288.4 1720 1299.2 1716 1303.2 1718.4 1305.9 1721.6 1306.1 1723.9 1308.4 1724 1311.2 1720 1314.8 1720.1 1317.6 1722 1318.8 1721.9 1325.6 1716 1330.8 1716 1347.2 1718 1348.8 1717.9 1351.6 1716 1352.8 1716 1357.2 1720 1360.8 1719.9 1365.6 1716.1 1368.4 1716 1371.2 1720.8 1376 1731.6 1376.1 1733.9 1378.4 1734 1381.2 1727.6 1385.9 1722.8 1386 1721.2 1388 1714.8 1388 1709.2 1392 1700.8 1392 1697.2 1388 1694.4 1388.1 1692.1 1390.4 1692.4 1401.9 1695.6 1401.9 1696.8 1400 1705.2 1400 1708 1402.8 1705.9 1409.6 1702.4 1410.1 1701.9 1413.6 1698.4 1414.1 1697.9 1417.6 1693.6 1421.9 1688.8 1422 1686.8 1424 1680.1 1419.6 1680.1 1414.4 1682.4 1412.1 1687.6 1411.9 1690 1409.2 1689.9 1406.4 1683.6 1400.1 1674.8 1400 1671.6 1396.1 1668.8 1396 1665.6 1401.9 1662.4 1401.9 1660 1399.2 1660.1 1396.4 1662 1395.2 1662 1390.8 1658.1 1385.6 1657.9 1382.4 1656.1 1381.6 1655.9 1376.4 1653.6 1374.1 1650.8 1374 1647.6 1377.9 1642.4 1377.9 1641.9 1374.4 1638.1 1371.6 1637.9 1368.4 1636.1 1367.6 1636.1 1364.4 1638.4 1362.1 1641.2 1362 1643.9 1364.4 1644.4 1367.9 1647.6 1367.9 1650.1 1360.4 1656 1354.8 1652.1 1351.6 1651.2 1348 1648.1 1348.4 1647.9 1353.6 1645.2 1356 1642.4 1355.9 1638.1 1351.6 1637.9 1348.4 1634.1 1345.6 1634.1 1342.4 1636.8 1340 1643.6 1339.9 1646 1336.8 1640.1 1331.6 1639.9 1328.4 1638.1 1327.6 1637.9 1314.4 1634.4 1313.9 1633.2 1312 1628.4 1311.9 1618 1301.2 1618 1292.8 1616 1291.2 1616 1278.8 1623.6 1277.9 1629.9 1271.6;1360.8 1272 1363.6 1272.1 1366.8 1276 1369.6 1275.9 1370.8 1274 1379.2 1274 1380.8 1272 1385.6 1272.1 1390 1276.8 1389.9 1287.6 1384.4 1285.9 1383.2 1284 1374.4 1285.9 1373.6 1284.1 1370.4 1283.9 1365.2 1278 1363.6 1279.9 1360.4 1279.9 1358.1 1277.6 1358 1274.8;947.2 1274 944 1277.2 945.9 1278.4 946.1 1281.6 949.2 1284 951.9 1281.6 952 1278.8 950.1 1277.6 949.9 1274.4;2014.8 1288 2018 1290.8 2018 1351.2 2015.2 1354 2012 1351.2 2012 1290.8;835.2 1308 833.6 1309.9 830.4 1310.1 827.2 1314 822.8 1314 820.4 1312.1 812.1 1318.4 812 1327.2 808.1 1330.4 805.9 1341.6 802.1 1344.4 801.9 1347.6 794.1 1356.4 793.9 1361.6 792.1 1362.4 791.9 1365.6 788.1 1370.4 786 1385.2 789.6 1386.1 790.1 1389.6 791.9 1390.4 792 1399.2 793.9 1400.4 794.1 1403.6 802.4 1411.9 806 1412.8 805.9 1415.6 803.6 1417.9 800.4 1418.1 798.1 1420.4 798.1 1423.6 802.4 1427.9 807.2 1428 808.4 1429.9 811.6 1430.1 814.4 1433.9 817.6 1434.1 820.8 1438 823.6 1437.9 824.8 1436 829.6 1435.9 832.4 1432.1 837.6 1431.9 840.4 1428.1 843.6 1427.9 847.9 1423.6 848.1 1420.4 851.9 1417.6 850.1 1415.6 850.1 1412.4 852.4 1410.1 855.6 1409.9 856.4 1408.1 861.2 1408 862.8 1406 873.2 1406 874.4 1407.9 879.2 1408 881.9 1410.4 882 1413.2 880.1 1415.6 886 1420.8 885.9 1423.6 884 1424.8 883.9 1431.6 881.6 1433.9 876.4 1434.1 873.6 1437.9 870 1439.2 871.9 1440.4 872.8 1444 879.2 1444 880.4 1442.1 885.2 1442 887.9 1444.4 888 1451.2 890 1452.8 890.1 1461.6 893.9 1464.4 894.1 1467.6 896 1468.8 896.1 1473.6 899.9 1476.4 899.9 1479.6 896 1482.8 896 1493.2 900 1496.8 900 1503.2 902 1504.8 902 1511.2 900.1 1512.4 900 1515.2 902 1517.2 899.2 1520 890.4 1520.1 888.1 1522.4 888 1525.2 889.9 1526.4 890.4 1529.9 893.6 1530.1 894.8 1532 901.2 1532 904 1529.2 904.1 1522.4 909.9 1517.6 910 1508.8 911.9 1507.6 912.1 1502.4 914.4 1500.1 917.6 1500.1 920 1502.8 920.1 1509.6 923.6 1509.9 924.1 1504.4 932.4 1496.1 935.6 1495.9 937.9 1493.6 940 1486.8 937.6 1484.1 932.4 1484.1 930.1 1486.4 929.9 1489.6 928.1 1490.4 927.9 1493.6 925.2 1496 923.6 1494.1 920.4 1493.9 918.1 1491.6 917.9 1488.4 916.1 1487.6 918 1478.8 916.1 1477.6 916 1474.8 919.9 1471.6 920 1466.8 912.1 1459.6 912 1448.8 918.4 1442.1 921.9 1441.6 922 1436.8 918.4 1434.1 916.1 1436.4 915.6 1441.9 910.1 1441.6 911.9 1438.4 910.1 1437.6 909.9 1434.4 906 1431.2 906 1426.8 908 1425.2 908 1418.8 905.6 1416.1 902.1 1415.6 902 1408.8 900 1407.2 900.1 1402.4 903.9 1399.6 904 1396.8 900.4 1395.9 895.6 1390.1 890.8 1390 889.2 1388 868.8 1388 867.2 1386 858.8 1386 857.6 1387.9 854.4 1388.1 849.6 1393.9 846.4 1392.1 844.1 1394.4 843.9 1397.6 837.6 1403.9 832.4 1403.9 831.6 1402.1 828.4 1401.9 825.2 1398 822.1 1399.6 822 1392.8 820 1391.2 820 1370.8 824.4 1364.1 829.9 1363.6 829.9 1360.4 828 1359.2 828.1 1346.4 830.8 1344 832.4 1345.9 835.6 1345.9 836.4 1344.1 843.6 1341.9 846 1339.2 845.9 1336.4 842 1333.2 842.1 1330.4 845.9 1327.6 845.9 1324.4 842.4 1323.9 840.1 1321.6 839.9 1314.4;1622.8 1316 1624.8 1318 1629.6 1316.1 1631.9 1318.4 1631.9 1321.6 1629.2 1324 1622.4 1321.9;1121.2 1322 1118 1324.8 1118.1 1337.6 1121.6 1338.1 1125.9 1342.4 1126.4 1345.9 1129.6 1346.1 1130.4 1347.9 1133.6 1348.1 1138.4 1351.9 1143.6 1349.9 1155.9 1337.6 1155.9 1330.4 1151.6 1326.1 1144.8 1326 1143.2 1328 1130.8 1328 1125.6 1322.1;171.2 1324 167.6 1327.9 160.8 1328 159.2 1330 146.4 1328.1 144 1330.8 144.1 1343.6 151.2 1344 152.4 1342.1 157.2 1342 158.1 1345.6 161.6 1346.1 162.4 1347.9 164.8 1346 171.2 1346 173.2 1348 180.4 1340.1 185.6 1339.9 188 1337.2 187.9 1330.4 185.6 1328.1 180.4 1327.9 177.6 1324.1;1626.8 1332 1629.6 1332.1 1631.9 1334.4 1631.9 1337.6 1629.6 1339.9 1626.4 1339.9 1624.1 1337.6 1624.1 1334.4;1293.2 1358 1292 1358.8 1292 1371.2 1295.2 1372 1296 1358.8;715.2 1364 713.6 1365.9 710.1 1366.4 708.1 1373.6 710.8 1376 723.6 1375.9 725.9 1368.4 721.6 1364.1;1241.2 1372 1234 1379.2 1235.9 1380.4 1236.4 1383.9 1239.6 1384.1 1240.8 1386 1245.2 1386 1246 1380.8 1244.1 1379.6 1243.9 1374.4;1648.8 1380 1651.6 1380.1 1654 1382.8 1653.9 1385.6 1652 1387.2 1653.9 1388.4 1656 1395.2 1653.2 1398 1651.6 1396.1 1648.4 1395.9 1647.9 1392.4 1644 1389.2 1646 1387.2 1646.1 1382.4;1177.2 1380 1175.6 1381.9 1172.4 1382.1 1168.1 1386.4 1167.9 1389.6 1165.6 1391.9 1162.4 1392.1 1159.6 1395.9 1146.4 1396.1 1144.1 1398.4 1143.9 1401.6 1142.1 1402.4 1141.9 1405.6 1138.4 1406.1 1137.9 1409.6 1136.1 1410.4 1136.1 1419.6 1139.9 1417.6 1140 1412.8 1142.4 1410.1 1149.6 1409.9 1154.4 1402.1 1159.2 1402 1161.6 1400.1 1164 1402.8 1162.1 1404.4 1162.1 1407.6 1165.6 1407.9 1175.9 1397.6 1176.1 1392.4 1183.9 1385.6 1183.9 1382.4 1181.6 1380.1;1105.2 1390 1104 1393.2 1105.9 1394.4 1106 1397.2 1104.1 1398.4 1104 1401.2 1108.4 1405.9 1113.6 1405.9 1121.9 1399.6 1121.6 1396.1 1112.4 1395.9 1107.6 1390.1;1271.2 1394 1270.1 1397.6 1273.6 1398.1 1275.9 1400.4 1276.1 1405.6 1282.4 1411.9 1285.6 1411.9 1287.9 1409.6 1287.9 1406.4 1277.6 1396.1;1097.2 1396 1092 1400.8 1092.1 1405.6 1094.8 1408 1097.6 1407.9 1100 1405.2 1100 1398.8;1155.2 1412 1154 1412.8 1154 1419.2 1157.2 1422 1159.9 1419.6 1160 1414.8 1157.6 1412.1;2012.8 1414 2015.6 1414.1 2018 1416.8 2018 1475.2 2015.2 1478 2012 1477.2;855.2 1416 854 1416.8 854.4 1421.9 861.2 1424 863.9 1421.6 859.6 1416.1;1173.2 1416 1171.9 1419.6 1166 1424.8 1172 1426.8 1172 1435.2 1169.6 1437.9 1166.4 1438.1 1165.2 1440 1160.4 1439.9 1157.6 1436.1 1154.1 1435.6 1156 1433.2 1155.2 1432 1152.4 1432.1 1148.1 1436.4 1150.4 1439.9 1153.6 1440.1 1155.9 1442.4 1156.4 1445.9 1161.2 1446 1162.4 1444.1 1167.2 1444 1168.4 1442.1 1171.6 1441.9 1187.9 1425.6 1185.2 1422 1176.4 1421.9;1057.2 1424 1050.1 1428.4 1052.4 1431.9 1055.6 1431.9 1056.4 1430.1 1059.6 1429.9 1061.9 1427.6 1061.6 1426.1 1058.4 1425.9;1251.2 1428 1248.1 1430.4 1248.1 1433.6 1252.4 1437.9 1255.6 1438.1 1258.4 1441.9 1263.6 1441.9 1263.9 1436.4 1261.6 1434.1 1258.4 1433.9 1253.6 1428.1;1219.2 1430 1217.9 1433.6 1214.4 1434.1 1211.6 1437.9 1206.8 1438 1204.8 1436 1199.2 1440 1190.4 1440.1 1190.1 1443.6 1205.2 1444 1206.8 1442 1219.2 1442 1220.8 1444 1233.6 1443.9 1236 1441.2 1233.6 1438.1 1228.8 1438 1227.6 1439.9 1224.4 1439.9 1222 1437.2 1223.9 1430.4;1057.2 1436 1054.1 1438.4 1054.4 1443.9 1057.6 1443.9 1058.4 1442.1 1061.6 1441.9 1063.9 1439.6 1061.6 1436.1;1424.8 1450 1427.6 1450.1 1430.8 1454 1437.2 1454 1440.4 1450.1 1447.2 1450 1449.9 1452.4 1450 1455.2 1447.6 1457.9 1442.4 1458.1 1437.6 1463.9 1430.8 1464 1422.1 1457.6 1422.1 1452.4;1215.2 1452 1204.1 1458.4 1203.9 1461.6 1196.1 1468.4 1198.4 1471.9 1205.6 1469.9 1209.9 1465.6 1210.1 1462.4 1212.4 1460.1 1215.6 1460.1 1216.1 1465.6 1219.2 1466 1224.4 1460.1 1229.9 1459.6 1229.6 1456.1 1222.8 1456 1221.6 1454.1;1085.2 1456 1072.1 1464.4 1076.4 1469.9 1079.6 1469.9 1080.1 1466.4 1084.8 1462 1091.2 1462 1096.8 1466 1099.6 1465.9 1101.9 1463.6 1097.6 1460.1 1092.8 1460 1091.6 1458.1;1157.2 1456 1150.1 1460.4 1152 1462.8 1151.9 1465.6 1150 1466.8 1150.4 1471.9 1155.9 1471.6 1156 1464.8 1158.4 1462.1 1161.6 1461.9 1162.8 1460 1167.6 1459.9 1169.9 1457.6 1169.2 1456;1490.8 1460 1495.6 1460.1 1499.9 1464.4 1500 1469.2 1497.6 1471.9 1492.8 1472 1490.1 1469.6 1490 1464.8 1488 1462.8;1051.2 1460 1050 1460.8 1050 1465.2 1052 1466.8 1052 1475.2 1055.2 1478 1059.9 1473.6 1060 1468.8 1062 1466.8 1060.1 1465.6 1059.6 1462.1 1054.8 1462 1053.6 1460.1;1163.2 1464 1160 1466.8 1160 1473.2 1162.8 1476 1166 1473.2 1166 1464.8;1450.8 1466 1453.6 1466.1 1455.9 1468.4 1455.9 1471.6 1454 1472.8 1455.6 1475.9 1448.1 1475.6 1450 1472.8 1448.1 1471.6 1448 1468.8;1584.8 1468 1587.6 1468.1 1590 1470.8 1589.9 1475.6 1587.2 1478 1582.4 1477.9 1580 1475.2;1079.2 1480 1077.6 1481.9 1074.1 1482.4 1074.1 1487.6 1077.6 1488.1 1078.8 1490 1085.6 1489.9 1085.9 1486.4;1163.2 1482 1161.6 1485.9 1158.1 1486.4 1158 1493.2 1156 1494.8 1158.1 1501.6 1161.6 1502.1 1162.8 1504 1164.4 1502.1 1167.6 1501.9 1172 1497.2 1171.9 1494.4 1164 1489.2 1167.9 1485.6 1167.9 1482.4;1145.2 1508 1142.1 1511.6 1144.8 1514 1149.6 1513.9 1149.9 1508.4;1157.2 1508 1152.1 1513.6 1153.9 1514.4 1154.1 1517.6 1157.9 1520.4 1160.1 1527.6 1165.6 1527.9 1166 1524.8 1164.1 1523.6 1164 1520.8 1165.9 1518.4 1160.1 1513.6 1159.9 1510.4;1079.2 1510 1076 1514.8 1076 1523.2 1078.4 1525.9 1083.2 1526 1084 1514.8 1082.1 1513.6 1081.9 1510.4;1203.2 1510 1195.2 1516 1188.4 1514.1 1188.1 1521.6 1199.2 1522 1200.4 1520.1 1203.6 1519.9 1205.9 1517.6 1206 1512.8;937.2 1512 935.6 1513.9 932.1 1514.4 932.4 1519.9 937.2 1520 939.9 1517.6 939.9 1514.4;1093.2 1514 1092 1514.8 1092 1519.2 1093.9 1520.4 1094 1523.2 1092.1 1524.4 1092 1527.2 1093.9 1528.4 1094 1535.2 1097.2 1540 1100 1537.2 1100 1522.8 1096.1 1519.6 1095.9 1514.4;1031.2 1516 1029.6 1517.9 1026.4 1518.1 1025.9 1521.6 1022.4 1522.1 1019.2 1526 1016.4 1525.9 1014.1 1523.6 1013.9 1520.4 1011.6 1518.1 1002.1 1518.4 1002.1 1521.6 1004.4 1523.9 1007.6 1524.1 1011.9 1528.4 1012 1535.2 1007.6 1539.9 1002.8 1540 1000.1 1542.4 1000.1 1545.6 1003.9 1548.4 1004 1553.2 999.2 1558 996.1 1557.6 995.9 1554.4 992.1 1549.6 993.9 1547.6 993.9 1544.4 991.6 1542.1 988.1 1542.4 988 1553.2 989.9 1554.4 990.1 1559.6 994.4 1563.9 999.6 1564.1 1002.8 1568 1004.8 1566 1007.6 1566.1 1008.8 1568 1017.2 1568 1019.9 1565.6 1017.6 1562.1 1014.4 1561.9 1010.1 1557.6 1010 1544.8 1015.9 1543.6 1016 1538.8 1018.4 1536.1 1027.2 1536 1028.4 1537.9 1031.2 1538 1033.9 1535.6 1034 1528.8 1035.9 1527.6 1036 1524.8 1034.1 1523.6 1033.9 1518.4;1557.2 1516 1556 1516.8 1556.1 1521.6 1558.4 1523.9 1561.6 1523.9 1563.9 1521.6 1563.9 1518.4 1561.6 1516.1;1485.2 1518 1482 1522.8 1482 1529.2 1487.2 1534 1488.1 1528.4 1490 1527.2 1490 1520.8 1487.6 1518.1;1565.2 1530 1562.1 1532.4 1562 1535.2 1564.4 1537.9 1567.2 1538 1568 1530.8;1201.2 1534 1200 1534.8 1200 1541.2 1202 1542.8 1202 1553.2 1198.1 1556.4 1198 1563.2 1200.4 1565.9 1203.6 1566.1 1211.2 1574 1211.9 1566.4 1204 1559.2 1204.1 1554.4 1208 1551.2 1208 1544.8 1206 1543.2 1205.9 1536.4;1113.2 1536 1112 1536.8 1111.9 1547.6 1106 1553.2 1108.4 1555.9 1111.6 1556.1 1117.9 1562.4 1118 1577.2 1120.4 1579.9 1123.9 1577.6 1124.1 1574.4 1126.4 1572.1 1131.9 1571.6 1132.1 1568.4 1135.9 1565.6 1136.4 1562.1 1141.2 1562 1142.4 1563.9 1147.6 1564.1 1150.4 1567.9 1153.9 1567.6 1153.9 1564.4 1151.6 1562.1 1144.4 1559.9 1140.1 1555.6 1139.6 1546.1 1132.4 1545.9 1131.6 1544.1 1128.4 1543.9 1123.2 1540 1118.4 1539.9 1115.6 1536.1;2014.8 1538 2018 1540.8 2018 1601.2 2015.2 1604 2012 1601.2 2012 1540.8;1171.2 1540 1168.1 1542.4 1167.9 1545.6 1165.6 1547.9 1162.1 1548.4 1162.1 1553.6 1165.6 1554.1 1166.8 1558 1168.4 1554.1 1173.6 1554.1 1177.9 1558.4 1178.4 1561.9 1183.6 1561.9 1183.9 1548.4 1179.6 1544.1 1176.4 1543.9 1173.6 1540.1;1525.2 1540 1522.1 1542.4 1521.9 1545.6 1518.1 1548.4 1518.4 1551.9 1525.2 1552 1527.9 1549.6 1528 1542.8;893.2 1542 889.6 1547.9 882.8 1548 881.6 1549.9 878.1 1550.4 877.6 1561.9 874.4 1562.1 873.2 1564 866.4 1564.1 863.2 1568 856.4 1568.1 854.1 1570.4 854 1575.2 857.6 1576.1 860.4 1579.9 865.6 1579.9 866 1572.8 868.4 1570.1 871.6 1569.9 872.8 1568 879.2 1568 881.2 1566 882 1573.2 880.1 1574.4 880 1577.2 883.2 1578 893.6 1568.1 896 1570.8 896 1579.2 892 1584.8 892 1593.2 897.2 1594 898.1 1590.4 900 1589.2 900.1 1584.4 902 1583.2 902.1 1574.4 907.9 1569.6 908 1566.8 902.8 1566 900.4 1567.9 892.1 1559.6 892.1 1554.4 896 1549.2 895.9 1542.4;1093.2 1542 1090.1 1544.4 1090.1 1549.6 1093.6 1550.1 1096.4 1553.9 1101.6 1553.9 1099.6 1550.1 1096.4 1549.9 1094.1 1547.6 1094.1 1544.4 1096 1542.8;1489.2 1542 1485.9 1551.6 1482.1 1554.4 1481.9 1557.6 1480.4 1557.9 1479.2 1556 1478 1556.8 1478.1 1559.6 1482.8 1564 1489.6 1563.9 1491.9 1561.6 1492.1 1556.4 1496 1553.2 1494.1 1551.6 1493.9 1548.4 1492.1 1547.6 1491.9 1542.4;917.2 1544 913.6 1547.9 910.4 1548.1 908.1 1550.4 910.4 1553.9 912.8 1552 921.6 1551.9 925.9 1547.6 921.6 1544.1;1057.2 1544 1052 1548.8 1052.1 1553.6 1054.8 1556 1061.6 1553.9 1062.1 1550.4 1064 1549.2 1063.9 1546.4 1061.6 1544.1;1445.2 1546 1432 1558.8 1432 1565.2 1433.9 1566.4 1436.8 1574 1439.9 1571.6 1440.4 1568.1 1446 1567.2 1445.9 1564.4 1440 1559.2 1440.1 1554.4 1447.9 1549.6 1447.9 1546.4;935.2 1552 934.1 1555.6 937.6 1556.1 939.9 1558.4 940.1 1561.6 945.6 1567.9 946 1562.8 942.1 1557.6 941.9 1554.4;1051.2 1562 1050 1562.8 1050 1569.2 1052 1570.8 1051.9 1575.6 1042.8 1576 1039.6 1579.9 1034.4 1580.1 1032 1582.8 1032 1589.2 1034.4 1591.9 1036.8 1590 1038.8 1592 1043.6 1591.9 1044.8 1588 1047.6 1588.1 1050.4 1591.9 1053.6 1591.9 1054.1 1586.4 1056.8 1584 1059.9 1584.4 1060.1 1589.6 1062.8 1592 1067.6 1591.9 1071.9 1587.6 1073.9 1576.4 1068.4 1577.9 1066.1 1575.6 1065.9 1572.4 1055.6 1562.1;1031.2 1564 1030 1564.8 1030.1 1569.6 1032.4 1571.9 1035.6 1571.9 1035.9 1566.4;1163.2 1564 1162 1567.2 1163.9 1568.4 1164 1571.2 1162 1572.8 1162 1579.2 1164.4 1581.9 1167.2 1582 1168.1 1578.4 1170 1577.2 1168 1575.2 1168 1566.8 1165.6 1564.1;1271.2 1572 1268 1574.8 1270.1 1581.6 1277.6 1582.1 1282.4 1587.9 1285.6 1587.9 1290.8 1584 1297.2 1584 1302.8 1588 1305.6 1587.9 1307.9 1585.6 1307.9 1582.4 1301.6 1576.1 1294.4 1576.1 1289.6 1581.9 1286.8 1582 1285.9 1578.4 1282.4 1577.9 1277.6 1572.1;1355.2 1572 1352.1 1574.4 1352.1 1577.6 1356.4 1581.9 1359.6 1581.9 1362 1579.2 1361.9 1574.4 1359.6 1572.1;1087.2 1576 1082 1580.8 1082.1 1583.6 1084 1584.8 1083.9 1591.6 1077.6 1597.9 1074.4 1598.1 1069.6 1603.9 1066.4 1603.9 1058.8 1596 1052.1 1600.4 1054 1609.2 1051.6 1611.9 1040.8 1610 1038.1 1612.4 1040.4 1615.9 1043.6 1616.1 1048.4 1621.9 1051.6 1622.1 1055.9 1626.4 1056.1 1633.6 1060.4 1637.9 1065.9 1637.6 1066.1 1634.4 1068 1633.2 1067.9 1630.4 1066 1629.2 1066.1 1624.4 1069.9 1621.6 1070.1 1618.4 1080.4 1608.1 1091.6 1608.1 1096.4 1613.9 1099.9 1614.4 1100.8 1618 1102.8 1616 1104.8 1618 1121.2 1618 1122.1 1614.4 1123.9 1613.6 1123.2 1606 1120.4 1606.1 1117.2 1610 1106.8 1608 1103.6 1611.9 1100.1 1611.6 1099.9 1606.4 1088.1 1595.6 1088 1588.8 1089.9 1587.6 1092 1580.8 1090.1 1579.6 1089.9 1576.4;1181.2 1576 1177.6 1581.9 1174.1 1582.4 1174 1587.2 1171.6 1589.9 1164.1 1590.4 1164.1 1593.6 1166.4 1595.9 1171.6 1596.1 1172 1599.2 1169.6 1601.9 1166.1 1602.4 1164 1609.2 1171.6 1612.1 1179.9 1620.4 1180.1 1623.6 1184 1626.8 1183.9 1629.6 1182 1630.8 1182.1 1635.6 1189.6 1636.1 1191.9 1638.4 1192.4 1641.9 1195.6 1641.9 1199.6 1638.1 1200.1 1645.6 1203.6 1645.9 1206.1 1638.4 1208 1637.2 1206 1635.2 1206 1630.8 1208.8 1628 1211.6 1628.1 1216.4 1633.9 1219.9 1633.6 1218.1 1626.4 1222.4 1622.1 1228 1621.2 1227.9 1618.4 1225.6 1616.1 1224.1 1616.4 1223.2 1620 1220.4 1619.9 1218.1 1617.6 1218.1 1614.4 1220.8 1612 1231.6 1612.1 1234.4 1615.9 1237.6 1616.1 1244.8 1624 1249.6 1623.9 1252.8 1620 1257.6 1620.1 1259.9 1622.4 1260.1 1627.6 1262.8 1630 1269.9 1627.6 1264.1 1621.6 1263.9 1614.4 1259.6 1610.1 1254.4 1610.1 1253.9 1613.6 1249.6 1617.9 1244.8 1618 1242 1615.2 1242 1610.8 1244 1608.8 1241.6 1606.1 1226.8 1606 1225.6 1604.1 1222.8 1604 1217.6 1607.9 1210.8 1608 1205.2 1600 1200.4 1600.1 1196 1603.2 1197.9 1604.4 1198.4 1609.9 1203.6 1610.1 1209.9 1616.4 1209.9 1621.6 1207.2 1624 1196.8 1624 1195.2 1622 1188.4 1621.9 1188.1 1620.4 1190 1619.2 1190 1612.8 1188 1611.2 1188 1602.8 1194 1600.8 1192.1 1599.6 1191.9 1594.4 1184.1 1589.6 1184 1576.8;1239.2 1576 1234.1 1580.4 1234.1 1583.6 1240.4 1589.9 1251.6 1589.9 1251.9 1586.4 1247.6 1582.1 1244.4 1581.9;1331.2 1578 1328.1 1582.4 1328.1 1585.6 1330.8 1588 1335.6 1587.9 1338 1585.2 1337.9 1580.4 1335.6 1578.1;865.2 1582 862.1 1584.4 859.9 1591.6 852 1598.8 852 1615.2 854 1616.8 854.1 1625.6 857.2 1628 861.6 1624.1 864 1626.8 864.1 1635.6 866.8 1638 873.6 1638.1 877.2 1642 877.9 1636.4 874.1 1633.6 873.6 1630.1 870.1 1629.6 869.9 1626.4 868 1625.2 868.1 1620.4 872.8 1616 881.2 1616 882.4 1617.9 885.9 1618.4 886.1 1621.6 888 1622.8 888.1 1627.6 890 1628.8 890 1633.2 888 1634.8 888 1639.2 889.9 1640.4 890 1643.2 887.6 1645.9 882.1 1646.4 882 1655.2 890 1666.8 888 1668.8 888.1 1671.6 890 1672.8 890 1679.2 888 1681.2 890.8 1684 893.6 1683.9 894.8 1682 899.6 1682.1 904 1688.8 903.9 1709.6 896.1 1714.4 895.9 1719.6 890.1 1724.4 890.1 1727.6 895.2 1728 896.8 1726 915.2 1726 916.4 1724.1 919.6 1723.9 924.4 1718.1 929.2 1718 934.4 1721.9 937.6 1722.1 940.4 1725.9 943.6 1726.1 945.9 1728.4 946.1 1731.6 949.9 1734.4 950.4 1737.9 953.6 1738.1 956.4 1741.9 963.6 1744.1 966.4 1747.9 971.6 1748.1 972.4 1749.9 975.6 1750.1 977.9 1752.4 976 1761.2 979.9 1764.4 980 1771.2 978.1 1772.4 978 1777.2 976.1 1778.4 976 1781.2 986.4 1791.9 989.6 1792.1 992 1794.8 991.9 1803.6 984.1 1810.4 984 1815.2 982 1816.8 987.9 1822.4 988 1829.2 984.1 1832.4 981.9 1847.6 973.6 1855.9 966.8 1856 965.6 1857.9 962.4 1858.1 960.1 1865.6 962.8 1868 965.6 1867.9 966.8 1866 973.6 1866.1 974.4 1867.9 981.6 1870.1 987.2 1876 990 1873.2 986 1867.2 986 1858.8 988 1857.2 988.4 1850.1 993.2 1850 994.4 1851.9 997.2 1852 998.8 1850 1007.2 1850 1008.4 1851.9 1011.6 1852.1 1019.9 1860.4 1020 1867.2 1023.9 1870.4 1024.1 1877.6 1031.9 1884.4 1032 1889.2 1034 1890.8 1033.9 1893.6 1032 1894.8 1032.1 1897.6 1034 1898.8 1034 1903.2 1030.1 1904.4 1030.1 1907.6 1036.4 1913.9 1039.6 1914.1 1042.4 1917.9 1045.6 1918.1 1051.9 1924.4 1052 1929.2 1050 1930.8 1050.1 1937.6 1052.4 1939.9 1057.9 1940.4 1057.9 1949.6 1050.1 1956.4 1049.9 1961.6 1043.6 1967.9 1040.4 1968.1 1039.6 1969.9 1036.4 1970.1 1031.2 1974 1018.4 1972.1 1015.6 1975.9 1012.4 1976.1 1008.1 1980.4 1010.1 1985.6 1012 1986.8 1012.1 1997.6 1016.8 2002 1019.6 2001.9 1020.8 2000 1025.6 1999.9 1034.4 1990.1 1039.6 1989.9 1042.4 1986.1 1045.6 1985.9 1046.4 1984.1 1055.2 1984 1056.4 1985.9 1059.2 1986 1060.4 1984.1 1065.2 1984 1066.4 1982.1 1069.6 1981.9 1070.1 1978.4 1076.8 1972 1079.6 1972.1 1086.4 1979.9 1095.2 1980 1098.8 1984 1109.2 1984 1110.8 1986 1123.2 1986 1124.8 1988 1131.2 1988 1132.4 1989.9 1135.6 1990.1 1136.4 1991.9 1139.6 1992.1 1140.4 1993.9 1143.6 1994.1 1145.9 1996.4 1146.1 1999.6 1150 2002.8 1150 2007.2 1148 2009.2 1150.4 2011.9 1152.8 2010 1157.2 2010 1161.9 2014.4 1162 2019.2 1163.9 2020.4 1164 2025.2 1166 2026.8 1166 2031.2 1164.1 2032.4 1163.9 2035.6 1160.1 2038.4 1160 2045.2 1162.8 2048 1171.6 2047.9 1176 2041.2 1176 2018.8 1172.1 2015.6 1171.9 2010.4 1165.6 2004.1 1158.4 2001.9 1153.6 1996.1 1150.4 1995.9 1147.6 1992.1 1144.4 1991.9 1141.6 1988.1 1138.4 1987.9 1133.6 1984.1 1128.4 1983.9 1123.2 1980 1112.8 1980 1111.2 1978 1096.8 1976 1091.6 1972.1 1088.4 1971.9 1082 1965.2 1082.1 1962.4 1087.9 1957.6 1087.9 1954.4 1082.1 1949.6 1081.6 1946.1 1078.1 1945.6 1077.6 1942.1 1074.1 1941.6 1073.6 1938.1 1070.1 1937.6 1069.6 1934.1 1066.4 1933.9 1060.1 1927.6 1059.9 1914.4 1057.6 1912.1 1052.4 1911.9 1046.1 1905.6 1043.9 1898.4 1040.1 1895.6 1040 1888.8 1044 1885.2 1042 1874.8 1044.8 1872 1069.2 1872 1070.8 1870 1077.2 1870 1078.4 1871.9 1087.2 1872 1088.4 1873.9 1093.2 1874 1094.8 1876 1109.2 1876 1112.8 1872 1127.2 1872 1136.8 1878 1149.2 1878 1154.4 1874.1 1157.6 1873.9 1158.1 1870.4 1161.6 1869.9 1164.4 1866.1 1167.6 1865.9 1171.9 1858.4 1154.8 1860 1151.6 1863.9 1144.8 1864 1143.2 1866 1130.8 1866 1129.2 1864 1122.8 1864 1119.2 1868 1110.8 1868 1109.2 1870 1102.8 1870 1101.6 1871.9 1096.8 1872 1095.6 1870.1 1084.4 1867.9 1081.2 1864 1068.8 1864 1067.2 1862 1056.4 1861.9 1055.6 1860.1 1052.4 1859.9 1049.6 1856.1 1046.4 1855.9 1043.6 1852.1 1036.8 1852 1033.6 1848.1 1026.4 1847.9 1024 1845.2 1025.9 1843.6 1025.9 1840.4 1022 1837.2 1022 1832.8 1023.9 1831.6 1024.1 1828.4 1031.2 1828 1032.8 1830 1039.6 1829.9 1042.4 1826.1 1045.9 1825.6 1046 1820.8 1041.2 1816 1036.4 1816.1 1035.6 1817.9 1030.4 1819.9 1025.6 1812.1 1020.8 1812 1017.6 1808.1 1012.4 1807.9 1004.1 1799.6 1004 1784.8 1008 1779.2 1008 1762.8 1004 1758.8 1005.9 1757.6 1006 1750.8 1007.9 1749.6 1008.1 1746.4 1010.4 1744.1 1013.6 1743.9 1017.9 1738.4 1015.6 1736.1 1012.4 1735.9 1011.6 1734.1 1006.4 1734.1 1005.9 1741.6 1001.6 1745.9 996.4 1745.9 987.6 1738.1 980.4 1737.9 976.1 1733.6 975.9 1730.4 974 1729.2 974 1724.8 976 1722.8 974 1721.2 973.9 1712.4 968.4 1711.9 957.6 1700.1 952.8 1700 951.2 1698 940.4 1698.1 940 1707.2 936.8 1710 935.6 1708.1 930.4 1707.9 920.1 1697.6 920 1684.8 923.9 1681.6 924 1676.8 926 1675.2 926 1664.8 927.9 1662.4 921.6 1656.1 918.4 1655.9 913.6 1650.1 910.4 1649.9 909.9 1646.4 906.4 1645.9 905.9 1642.4 902.4 1641.9 901.9 1638.4 898.1 1635.6 897.9 1632.4 894 1627.2 894.1 1622.4 896.4 1620.1 899.6 1620.1 906.8 1628 908 1627.2 907.9 1622.4 901.6 1616.1 888.4 1615.9 882.1 1609.6 881.9 1604.4 874.1 1597.6 874.1 1588.4 877.6 1587.9 879.9 1585.6 879.9 1582.4 876.4 1582.1 873.2 1586 868.8 1586;1011.2 1582 1010 1582.8 1010 1587.2 1011.9 1588.4 1012.1 1593.6 1017.6 1593.9 1020 1591.2 1019.9 1586.4 1015.6 1582.1;1357.2 1588 1354.1 1590.4 1354 1593.2 1356.4 1595.9 1359.2 1596 1364 1590.8 1361.6 1588.1;1143.2 1594 1142 1594.8 1142.1 1599.6 1143.9 1600.4 1144.1 1603.6 1147.6 1605.9 1150 1603.2 1149.9 1598.4 1146.4 1597.9;933.2 1598 932 1598.8 932 1617.2 935.2 1618 936.1 1612.4 939.9 1609.6 944 1598.8;1031.2 1604 1028.1 1606.4 1028 1609.2 1030.4 1611.9 1033.2 1612 1035.9 1609.6 1036 1606.8 1033.6 1604.1;1297.2 1612 1294.1 1614.4 1294.1 1617.6 1295.6 1617.9 1296.8 1616 1307.6 1616.1 1307.9 1621.6 1304 1625.2 1309.6 1626.1 1310.8 1628 1313.6 1627.9 1318.4 1622.1 1325.6 1621.9 1326.8 1618 1331.6 1618.1 1332.1 1621.6 1334.8 1624 1337.6 1623.9 1340 1621.2 1339.9 1616.4 1333.2 1612 1326.8 1612 1325.2 1614 1323.2 1612;1431.2 1612 1430 1612.8 1430.1 1619.6 1434.4 1623.9 1437.6 1623.9 1437.9 1620.4 1434 1617.2 1433.9 1612.4;1365.2 1616 1362.1 1618.4 1362 1621.2 1367.9 1624.4 1368.1 1627.6 1370 1628.8 1368 1635.2 1370 1637.2 1367.2 1640 1365.2 1638 1360.4 1638.1 1360 1643.2 1367.9 1650.4 1368.1 1657.6 1370.4 1659.9 1375.2 1660 1380 1655.2 1380 1630.8 1376 1625.2 1377.9 1623.6 1378 1620.8 1373.6 1616.1;1097.2 1622 1095.2 1624 1082.4 1624.1 1076.1 1632.4 1076 1635.2 1077.9 1637.6 1075.2 1640 1068.1 1640.4 1068.4 1643.9 1073.2 1644 1075.9 1646.4 1076 1659.2 1080 1663.2 1075.2 1668 1064.4 1668.1 1064 1673.2 1065.9 1674.4 1066 1679.2 1068.4 1681.9 1073.2 1682 1075.9 1679.6 1078.1 1672.4 1081.9 1669.6 1080.4 1666.1 1083.6 1665.9 1084.8 1664 1093.2 1664 1094.8 1662 1099.6 1662.1 1100.4 1663.9 1103.6 1664.1 1105.9 1666.4 1104 1671.2 1105.9 1672.4 1106.1 1675.6 1109.6 1676.1 1112 1678.8 1111.9 1681.6 1109.6 1683.9 1106.4 1684.1 1104.1 1687.6 1106.4 1689.9 1111.2 1690 1114.4 1686.1 1119.2 1686 1121.9 1683.6 1122 1676.8 1119.6 1674.1 1116.4 1673.9 1110.1 1666.4 1112.8 1664 1121.6 1663.9 1123.9 1661.6 1124 1658.8 1121.2 1656 1112.4 1655.9 1110.1 1653.6 1109.2 1648 1106.4 1648.1 1104.1 1650.4 1106 1652.8 1106 1657.2 1103.2 1660 1100.4 1659.9 1095.2 1656 1090.4 1655.9 1088.1 1653.6 1088.1 1650.4 1090.4 1648.1 1095.2 1648 1097.2 1650 1099.9 1647.6 1100 1636.8 1102.4 1634.1 1107.6 1636.1 1108.8 1638 1112 1637.2 1111.9 1628.4 1104.4 1627.9 1102.1 1625.6 1101.6 1622.1;908 1628.8 908.1 1631.6 912.4 1635.9 917.9 1635.6 917.6 1632.1 914.4 1631.9 909.6 1628.1;1145.2 1626 1144.1 1629.6 1149.9 1634.4 1150 1637.2 1144.1 1642.4 1144 1647.2 1149.2 1648 1150.1 1642.4 1152.4 1640.1 1157.6 1639.9 1159.9 1637.6 1160 1634.8 1152.4 1633.9 1149.9 1626.4;1457.2 1626 1456 1626.8 1455.9 1631.6 1454 1632.8 1454.8 1638 1460 1637.2 1460 1626.8;1090.8 1630 1093.6 1630.1 1095.9 1632.4 1095.9 1635.6 1087.6 1643.9 1084.4 1643.9 1082.1 1641.6 1082.1 1638.4;1337.2 1630 1331.6 1635.9 1322.4 1636.1 1320.1 1641.6 1322.8 1644 1324.8 1642 1327.6 1642.1 1328.8 1644 1337.2 1644 1338.4 1642.1 1341.6 1641.9 1341.9 1634.4;1546.8 1632 1549.6 1632.1 1551.9 1634.4 1552.1 1641.6 1557.9 1646.4 1557.9 1649.6 1555.6 1651.9 1550.4 1651.9 1548.1 1649.6 1547.9 1646.4 1540.1 1641.6 1542.1 1636.4;1021.2 1634 1018.1 1636.4 1018.1 1639.6 1020.8 1642 1025.6 1641.9 1025.9 1636.4;1403.2 1640 1401.6 1641.9 1396.1 1642.4 1395.9 1645.6 1394 1646.8 1394 1651.2 1396.4 1653.9 1399.6 1654.1 1405.2 1660 1408 1657.2 1408 1650.8 1406 1649.2 1405.9 1640.4;1241.2 1642 1236.1 1646.4 1236 1649.2 1242.4 1655.9 1245.2 1656 1248 1653.2 1248 1646.8 1243.6 1642.1;1305.2 1642 1300.1 1646.4 1300.4 1647.9 1309.9 1647.6 1309.9 1642.4;1428 1646.8 1428 1651.2 1426 1652.8 1426.4 1657.9 1437.2 1658 1439.9 1655.6 1439.9 1652.4 1437.6 1650.1 1434.4 1649.9 1429.6 1646.1;1269.2 1658 1266.1 1660.4 1266 1663.2 1269.9 1666.4 1268 1671.2 1271.2 1674 1275.9 1669.6 1274 1666.8 1277.9 1663.6 1278 1660.8;2012.8 1664 2015.6 1664.1 2018 1666.8 2017.9 1731.6 2015.2 1734 1978.4 1733.9 1974 1729.2 1974.1 1726.4 1976.8 1724 1979.6 1724.1 1980.8 1726 2009.2 1726 2011.9 1723.6;1287.2 1664 1284.1 1666.4 1283.9 1669.6 1282 1670.8 1282.1 1675.6 1284.8 1678 1287.9 1673.6 1288.1 1670.4 1290 1669.2 1289.9 1666.4;969.2 1666 964.1 1670.4 964.4 1677.9 969.6 1677.9 973.9 1673.6 973.9 1668.4;1043.2 1668 1040.1 1670.4 1040 1677.2 1041.9 1678.4 1042.4 1681.9 1045.2 1682 1048 1679.2 1048 1668.8;1403.2 1668 1400.1 1670.4 1400.1 1673.6 1405.9 1678.4 1406.4 1681.9 1411.6 1683.9 1413.9 1681.6 1414.1 1678.4 1419.9 1673.6 1419.9 1668.4 1414.8 1668 1412.8 1670 1411.2 1668;1431.2 1668 1428 1671.2 1433.6 1672.1 1434 1677.2 1432.1 1678.4 1431.9 1683.6 1424.1 1688.4 1424.8 1692 1431.6 1689.9 1437.9 1683.6 1438.1 1680.4 1442 1675.2 1442 1670.8 1439.6 1668.1;1461.2 1672 1454.1 1678.4 1454.4 1681.9 1459.2 1682 1461.2 1680 1463.2 1682 1465.9 1679.6 1465.9 1676.4;1095.2 1674 1092.1 1678.4 1092 1683.2 1097.2 1686 1100 1683.2 1100 1674.8;1241.2 1676 1236.1 1680.4 1235.9 1683.6 1232 1686.8 1234.1 1693.6 1235.9 1694.4 1236.8 1700 1240.4 1696.1 1245.6 1695.9 1248 1693.2 1247.9 1686.4 1244.1 1683.6 1243.9 1678.4;1267.2 1676 1264.1 1678.4 1261.9 1685.6 1258.1 1688.4 1260.4 1691.9 1267.9 1691.6 1268 1680.8 1269.9 1679.6 1270 1676.8;1125.2 1692 1122.1 1694.4 1122 1699.2 1120.1 1700.4 1120 1703.2 1122.8 1706 1129.2 1706 1130.1 1702.4 1132 1701.2 1132 1696.8 1127.6 1692.1;1285.2 1696 1283.6 1697.9 1280.4 1698.1 1276.1 1702.4 1276.1 1705.6 1278.4 1707.9 1285.2 1708 1286.8 1706 1291.2 1706 1292.8 1708 1297.9 1707.6 1297.6 1704.1 1294.4 1703.9 1293.2 1702 1290.4 1703.9 1289.9 1700.4;1179.2 1700 1176 1703.2 1180.4 1707.9 1183.6 1708.1 1188.8 1712 1195.6 1712.1 1198.8 1716 1201.6 1715.9 1204.4 1712.1 1209.2 1712 1210.8 1710 1220 1709.2 1219.2 1704 1200.8 1704 1199.6 1705.9 1194.8 1706 1193.6 1704.1 1188.4 1703.9 1185.6 1700.1;1053.2 1702 1052 1705.2 1055.9 1710.4 1056.1 1713.6 1061.6 1717.9 1063.9 1715.6 1064 1712.8 1060.1 1707.6 1059.9 1704.4 1057.6 1702.1;1109.2 1702 1108 1702.8 1108 1715.2 1113.2 1716 1117.9 1711.6 1118 1704.8 1114.4 1703.9 1113.2 1702;1337.2 1704 1334 1707.2 1338.4 1711.9 1347.9 1711.6 1348 1706.8 1345.6 1704.1;1379.2 1704 1374 1708.8 1374.1 1711.6 1376.4 1713.9 1387.2 1718 1390.4 1712.1 1393.9 1711.6 1393.9 1708.4 1389.6 1704.1;1131.2 1708 1130 1708.8 1130 1719.2 1134.8 1724 1137.9 1721.6 1140.4 1714.1 1143.6 1713.9 1144.8 1712 1154 1711.2 1153.2 1708 1142.8 1708 1141.2 1710 1134.8 1710 1133.6 1708.1;995.2 1712 990 1716.8 990 1723.2 992.4 1725.9 1007.2 1726 1009.9 1723.6 1009.6 1712.1 1007.2 1714 1002.8 1714 1001.2 1712;1237.2 1718 1230.1 1722.4 1230.4 1725.9 1239.2 1726 1241.9 1723.6 1241.9 1718.4;1852.8 1726 1915.2 1726 1918 1729.2 1913.2 1734 1852.8 1734 1851.9 1730.4 1850 1729.2;915.2 1730 913.2 1734 896.4 1734.1 892 1738.8 891.9 1751.6 887.2 1756 880.8 1756 878.1 1753.6 880 1748.8 876.1 1743.6 875.9 1736.4 873.2 1734 864.8 1734 863.6 1735.9 860.4 1736.1 854.1 1742.4 853.9 1745.6 849.6 1749.9 846.8 1748 845.6 1749.9 840 1750.8 846.8 1758 848.8 1756 850.8 1758 857.6 1758.1 858.8 1760 871.2 1760 872.4 1758.1 877.2 1758 878.4 1759.9 883.6 1760.1 887.9 1764.4 888 1769.2 890 1770.8 890 1779.2 888 1780.8 888 1795.2 886 1796.8 886.1 1799.6 888 1800.8 888 1805.2 884 1810.8 884 1819.2 886 1820.8 886 1829.2 884 1830.8 886 1837.2 884 1838.8 884 1845.2 888 1848.8 886.1 1853.6 889.6 1854.1 890.1 1857.6 893.6 1858.1 898.8 1864 905.6 1861.9 909.9 1857.6 910.1 1854.4 916.4 1848.1 923.6 1848.1 928.4 1853.9 931.2 1854 932.4 1852.1 935.6 1851.9 938.4 1848.1 943.6 1847.9 946.1 1840.4 948 1839.2 947.9 1836.4 944.1 1833.6 943.9 1830.4 942 1829.2 942.1 1826.4 946 1823.2 945.9 1820.4 944 1819.2 943.9 1812.4 941.6 1810.1 938.4 1809.9 937.6 1808.1 932.4 1807.9 930 1805.2 930.1 1802.4 933.9 1799.6 934 1794.8 928.1 1786.4 933.2 1786 934.4 1787.9 937.6 1787.9 940 1785.2 939.9 1776.4 929.6 1762.1 924.4 1762.1 923.6 1763.9 920.4 1764.1 915.2 1768 912 1765.2 912 1740.8 913.9 1739.6 914.4 1736.1 917.6 1735.9 920 1733.2 917.6 1730.1;1069.2 1730 1064 1734.8 1068.4 1739.9 1083.6 1742.1 1084.1 1745.6 1090.4 1751.9 1097.9 1751.6 1097.9 1748.4 1094.4 1747.9 1092.1 1745.6 1091.6 1740.1 1084.4 1737.9 1083.6 1734.1 1074.8 1734 1071.6 1730.1;1223.2 1732 1222.1 1735.6 1226.4 1739.9 1231.2 1740 1234.4 1743.9 1243.2 1744 1244.8 1746 1257.2 1746 1258.8 1744 1273.2 1744 1282 1737.2 1279.2 1734 1268.8 1734 1267.2 1736 1252.8 1736 1251.2 1734 1226.8 1734 1225.6 1732.1;1139.2 1734 1136 1737.2 1141.2 1742 1143.9 1739.6 1144 1736.8 1141.6 1734.1;1161.2 1734 1160 1734.8 1160.1 1739.6 1163.6 1740.1 1166.4 1743.9 1169.6 1743.9 1169.9 1740.4 1163.6 1734.1;1489.2 1734 1486 1736.8 1486 1747.2 1487.9 1748.4 1488.1 1753.6 1495.9 1760.4 1496.1 1763.6 1497.9 1764.4 1497.9 1767.6 1496 1768.8 1496.1 1771.6 1498 1772.8 1497.9 1775.6 1496 1776.8 1496 1781.2 1498.4 1783.9 1501.2 1784 1505.9 1779.6 1506 1772.8 1504 1771.2 1503.9 1762.4 1498.1 1757.6 1498 1750.8 1499.9 1749.6 1500.1 1744.4 1501.9 1743.6 1502.1 1740.4 1504 1738.8 1499.2 1734;927.2 1744 924.1 1746.4 924 1753.2 926.4 1755.9 929.2 1756 931.9 1753.6 932 1748.8 933.9 1747.6 934 1744.8;1215.2 1760 1212 1763.2 1216.8 1768 1221.6 1767.9 1226 1763.2 1225.2 1760;961.2 1762 958.1 1764.4 958.1 1769.6 961.9 1772.4 964.1 1779.6 966.4 1781.9 969.6 1781.9 967.9 1766.4 963.6 1762.1;1043.2 1764 1041.6 1765.9 1038.1 1766.4 1038.1 1771.6 1043.2 1772 1048.4 1775.9 1051.6 1776.1 1056 1780.8 1056 1799.2 1050 1808.8 1052.4 1811.9 1055.2 1812 1064 1805.2 1063.9 1802.4 1062 1801.2 1061.9 1796.4 1060 1795.2 1060 1790.8 1062 1789.2 1062 1776.8 1054.1 1769.6 1053.6 1766.1 1050.4 1765.9 1049.2 1764;1131.2 1768 1130 1768.8 1130.4 1771.9 1137.2 1772 1142.8 1776 1145.6 1775.9 1148 1773.2 1143.2 1768;1107.2 1992 1101.2 1996 1098.4 1994.1 1096 1996.8 1098.4 1999.9 1117.9 1999.6 1117.6 1994.1 1114.4 1993.9 1113.2 1992;1051.2 1996 1049.2 1998 1044.4 1998.1 1043.2 2000 1038.4 2000.1 1034.1 2004.4 1034 2017.2 1036.4 2019.9 1041.6 2017.9 1042.1 2014.4 1045.6 2013.9 1046.1 2010.4 1049.6 2009.9 1059.9 1999.6 1059.6 1996.1;1131.2 2000 1126 2004.8 1129.9 2008.4 1130.1 2015.6 1137.6 2015.9 1141.9 2011.6 1141.9 2004.4 1137.6 2000.1";
      // ---- end of water

      public var mapSource:String = "not set up";  // which map picture loaded
      public var iconSource:String = "loading";    // whether the Pip-Boy's markers loaded (read by Papyrus)
      // Read by Papyrus as numbers (seen in game 2026-11-14: strings made here at run
      // time read back as None). mapState bits: 1 set up, 2 bitmap class found,
      // 4 embedded bitmap made, 8 class lookup failed, 16 file load started,
      // 32 file loaded, 64 file gave a bitmap, 128 file load failed.
      public var mapState:int = 0;
      public var mapRegions:int = -1;  // coloured regions drawn from the provinces
      private var mapMode:Boolean = false;
      private var mapView:Sprite;     // the view; its children draw in view space
      private var mapBase:Shape;      // the picture (HUD tint)
      private var mapProv:Shape;      // the ground's colours and borders (own colours)
      private var mapWater:Shape;     // the water again over the colours (HUD tint)
      private var mapLines:Shape;     // armies' and convoys' roads, the picked sector
      private var mapIcons:Sprite;    // markers and labels
      private var mapKey:Sprite;      // the colour key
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
      private var water:Array;                            // [{p: flat texture xy, b: box}]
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
      private var provItem:Array = [];   // sector (MapData(0) index) per cell, -1 none
      private var factions:Array = [];
      private var regions:Array = [];    // {colour, cycles: [{p, b}]}
      private var borders:Array = [];    // {p, b, kind (0 inner, 1 outline, 2 front), colour, closed}
      private var selBorders:Array = []; // the picked sector's outline

      private function MapSetup() : void
      {
         this.mapView = new Sprite();
         this.mapView.x = MAP_X;
         this.mapView.y = MAP_Y;
         var back:Shape = new Shape();
         back.graphics.beginFill(0, 0.9);
         back.graphics.drawRect(0, 0, MAP_W, MAP_H);
         back.graphics.endFill();
         this.mapView.addChild(back);
         this.mapBase = new Shape();
         this.mapProv = new Shape();
         this.mapWater = new Shape();
         this.mapLines = new Shape();
         this.mapIcons = new Sprite();
         this.mapKey = new Sprite();
         this.mapKey.mouseEnabled = false;
         this.mapKey.mouseChildren = false;
         this.mapCross = new Shape();
         this.mapCross.graphics.lineStyle(1, 0xFFFFFF, 0.8);
         this.mapCross.graphics.moveTo(MAP_W / 2 - 10, MAP_H / 2);
         this.mapCross.graphics.lineTo(MAP_W / 2 + 10, MAP_H / 2);
         this.mapCross.graphics.moveTo(MAP_W / 2, MAP_H / 2 - 10);
         this.mapCross.graphics.lineTo(MAP_W / 2, MAP_H / 2 + 10);
         this.mapCross.visible = false;
         this.mapTip = this.MakeText(0, 0, 300, 26, false, 16);
         this.mapTip.visible = false;
         this.mapView.addChild(this.mapBase);
         this.mapView.addChild(this.mapProv);
         this.mapView.addChild(this.mapWater);
         this.mapView.addChild(this.mapLines);
         this.mapView.addChild(this.mapIcons);
         this.mapView.addChild(this.mapKey);
         this.mapView.addChild(this.mapCross);
         this.mapView.addChild(this.mapTip);
         this.mapView.visible = false;
         this.addChild(this.mapView);
         var me:Workshop_CaravanMenu = this;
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

      // The picture: the bitmap put into this SWF; else the packaged DDS through a Loader.
      // Without it the land and water are drawn as flat shapes (the water outlines).
      private function LoadPicture() : void
      {
         this.mapState |= 1;
         try
         {
            var cls:Class = getDefinitionByName("DPLCWarMapImage") as Class;
            if (cls != null)
            {
               this.mapState |= 2;
               this.mapBmp = new cls(0, 0) as BitmapData;
            }
         }
         catch (err:Error)
         {
            this.mapBmp = null;
            this.mapState |= 8;
         }
         if (this.mapBmp != null && this.mapBmp.width >= 16)
         {
            this.mapState |= 4;
            this.mapSource = "embedded";
            this.mapDirty = true;
            return;
         }
         this.mapBmp = null;
         var url:String = "DPLC/WorldMap.dds";
         this.mapLoader = new Loader();
         var me:Workshop_CaravanMenu = this;
         this.mapLoader.contentLoaderInfo.addEventListener(Event.COMPLETE, function(e:Event):void {
            me.mapState |= 32;
            var pic:Bitmap = me.mapLoader.content as Bitmap;
            if (pic != null && pic.bitmapData != null && pic.bitmapData.width >= 16)
            {
               me.mapState |= 64;
               me.mapBmp = pic.bitmapData;
               me.mapSource = "file";
               me.mapDirty = true;
            }
         });
         this.mapLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, function(e:Event):void { me.mapState |= 128; });
         try
         {
            this.mapState |= 16;
            this.mapLoader.load(new URLRequest(url), new LoaderContext(false, ApplicationDomain.currentDomain));
         }
         catch (err2:Error)
         {
            this.mapState |= 128;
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
               me.DrawMarks();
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
         this.water = [];
         if (WATER == "")
         {
            return;
         }
         var polys:Array = WATER.split(";");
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
            this.water.push({"p": p, "b": Box(p)});
            i++;
         }
      }

      private function SetMapMode(param1:Boolean) : void
      {
         if (this.mapView == null)
         {
            this.MapSetup();
         }
         this.mapMode = param1;
         this.mapView.visible = param1;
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

      public function ShowMap(param1:String, param2:String, param3:Array, param4:Array, param5:Array, param6:Array, param7:Array, param8:Array, param9:Number, param10:Number, param11:String, param12:Array = null) : void
      {
         this.shownOnce = true;
         var first:Boolean = !this.mapMode;
         this.SetMapMode(true);
         GlobalFunc.SetText(this.Header_tf, param1 == null ? "" : param1.toUpperCase(), false);
         this.FillInfo(param2 == null ? "" : param2);
         var raw:Array = [param3, param4, param5, param6, param7];
         var l:int = 0;
         while (l < 5)
         {
            var rows:Array = [];
            var k:int = 0;
            while (raw[l] != null && k < raw[l].length)
            {
               rows.push(Str(raw[l][k]).split("|"));
               k++;
            }
            this.layers[l] = rows;
            l++;
         }
         this.playerX = param9;
         this.playerY = param10;
         var sel:String = param11 == null ? "" : param11;
         var newGround:Boolean = this.ParseProvinces(param12);
         if (newGround || sel != this.selected)
         {
            this.selected = sel;
            this.BuildSelection();
         }
         if (first)
         {
            this.MapCentre();
         }
         this.DrawMarks();
         this.DrawKey();
         this.Redraw();
         this.DrawFrames();
         this.SetButtons(param8);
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

      // ---- provinces: the grid from Papyrus, outlined and rounded once per change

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
         this.provSide = 0;
         this.provLab = [];
         this.provItem = [];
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
               var dot:int = t.indexOf(".");
               if (dot < 0)
               {
                  this.provLab.push(-1);
                  this.provItem.push(-1);
               }
               else
               {
                  this.provLab.push(int(t.substr(0, dot)));
                  this.provItem.push(int(t.substr(dot + 1)));
               }
               x++;
            }
            y++;
         }
         var chains:Array = this.Chains(this.provLab);
         // borders: the front between us and an enemy, a thin line between enemies,
         // the outline of held ground against nobody's
         var c:int = 0;
         while (c < chains.length)
         {
            var ch:Object = chains[c];
            var kind:int = (ch.a == 0 && ch.b > 0) || (ch.b == 0 && ch.a > 0) ? 2 : ch.a >= 0 && ch.b >= 0 ? 0 : 1;
            var owner:int = ch.a >= 0 ? ch.a : ch.b;
            this.borders.push({"p": ch.p, "b": Box(ch.p), "kind": kind, "colour": this.FactionColour(owner), "closed": ch.closed});
            c++;
         }
         var f:int = 0;
         while (f < this.factions.length)
         {
            var cycles:Array = this.Cycles(chains, f);
            if (cycles.length > 0)
            {
               this.regions.push({"colour": this.FactionColour(f), "cycles": cycles, "faction": f});
            }
            f++;
         }
         this.mapRegions = this.regions.length;
         return true;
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
         var name:String = param1 >= 0 && param1 < this.factions.length ? String(this.factions[param1]) : "";
         if (COLOURS.hasOwnProperty(name))
         {
            return uint(COLOURS[name]);
         }
         return uint(SPARE_COLOURS[(param1 < 0 ? 0 : param1) % SPARE_COLOURS.length]);
      }

      private function FactionName(param1:int) : String
      {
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
               var a0:Point = corner(start);
               var a1:Point = corner(int(verts[verts.length - 1]));
               pts = [a0.x, a0.y].concat(mids, [a1.x, a1.y]);
            }
            out.push({"p": Smooth(pts, closed), "a": edgeA[first], "b": edgeB[first], "v0": start, "v1": closed ? start : int(verts[verts.length - 1]), "closed": closed});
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
            var p:Array = start.p.concat();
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
            this.Redraw();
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

      private function Redraw() : void
      {
         this.mapDirty = false;
         if (this.mapView == null)
         {
            return;
         }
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
         var g:Graphics = this.mapBase.graphics;
         g.clear();
         var x0:Number = Math.max(0, this.offX);
         var y0:Number = Math.max(0, this.offY);
         var x1:Number = Math.min(MAP_W, this.offX + TEX * s);
         var y1:Number = Math.min(MAP_H, this.offY + TEX * s);
         if (x1 > x0 && y1 > y0)
         {
            FillPaths(g, [[x0, y0, x1, y0, x1, y1, x0, y1]], Mix(LAND, this.hud, 0.08), 1, this.mapBmp, m);
         }
         // the coloured ground, then its borders
         g = this.mapProv.graphics;
         g.clear();
         g.lineStyle();
         var r:int = 0;
         while (r < this.regions.length)
         {
            var reg:Object = this.regions[r];
            var polys:Array = [];
            var c:int = 0;
            while (c < reg.cycles.length)
            {
               var vp:Array = this.ViewPoly(reg.cycles[c].p, reg.cycles[c].b);
               if (vp != null)
               {
                  polys.push(vp);
               }
               c++;
            }
            FillPaths(g, polys, uint(reg.colour), FILL_ALPHA, null, null);
            r++;
         }
         var pass:int = 0;
         while (pass < 3)  // inner lines, then outlines, then the front on top
         {
            var b:int = 0;
            while (b < this.borders.length)
            {
               var bd:Object = this.borders[b];
               if (bd.kind == pass)
               {
                  if (pass == 0)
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
            pass++;
         }
         // the water again, so the colours stop at the shore
         g = this.mapWater.graphics;
         g.clear();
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
         FillPaths(g, wet, Mix(SEA, this.hud, 0.12), 1, this.mapBmp, m);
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
         this.DrawLines();
         this.PlaceMarks();
      }

      // Armies and convoys: a dashed line to where they go, a small ring there; the
      // picked sector's outline.
      private function DrawLines() : void
      {
         var g:Graphics = this.mapLines.graphics;
         g.clear();
         var road:Array = this.layers[3];
         var i:int = 0;
         while (i < road.length)
         {
            var row:Array = road[i];
            var army:Boolean = int(row[6]) == 1;
            var from:Point = this.ToView(this.W2T(Number(row[1]), Number(row[2])));
            var to:Point = this.ToView(this.W2T(Number(row[3]), Number(row[4])));
            g.lineStyle(army ? 2 : 1.5, 0xFFFFFF, army ? 0.95 : 0.6, false, "none");
            this.DashedLine(g, from.x, from.y, to.x, to.y, army ? 9 : 14);
            this.Ring(g, to.x, to.y, 4);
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
            g.lineStyle(2.5, 0xFFFFFF, 1, false, "none");
            k = 0;
            while (k < this.selBorders.length)
            {
               this.StrokeLine(g, this.selBorders[k].p, this.selBorders[k].b, this.selBorders[k].closed);
               k++;
            }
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
         var p:Array = new Array(param1.length);
         var k:int = 0;
         while (k < param1.length)
         {
            p[k] = this.offX + param1[k] * s;
            p[k + 1] = this.offY + param1[k + 1] * s;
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
         var dx:Number = param4 - param2;
         var dy:Number = param5 - param3;
         var len:Number = Math.sqrt(dx * dx + dy * dy);
         if (len < 0.5)
         {
            return;
         }
         var t:Number = 0;
         while (t < len)
         {
            var t2:Number = Math.min(len, t + param6 * 0.6);
            var seg:Array = ClipSeg(param2 + dx * t / len, param3 + dy * t / len, param2 + dx * t2 / len, param3 + dy * t2 / len);
            if (seg != null)
            {
               param1.moveTo(seg[0], seg[1]);
               param1.lineTo(seg[2], seg[3]);
            }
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

      // The colour key, bottom left: each side on the map and the front.
      private function DrawKey() : void
      {
         if (this.mapKey == null)
         {
            return;
         }
         while (this.mapKey.numChildren > 0)
         {
            this.mapKey.removeChildAt(0);
         }
         var rows:Array = [];
         var r:int = 0;
         while (r < this.regions.length)
         {
            rows.push(this.regions[r].faction);
            r++;
         }
         if (rows.length == 0)
         {
            this.mapKey.graphics.clear();
            return;
         }
         rows.sort(Array.NUMERIC);
         var hasFront:Boolean = false;
         var b:int = 0;
         while (b < this.borders.length && !hasFront)
         {
            hasFront = this.borders[b].kind == 2;
            b++;
         }
         var lineH:Number = 20;
         var count:int = rows.length + (hasFront ? 1 : 0);
         var h:Number = count * lineH + 10;
         var w:Number = 170;
         var g:Graphics = this.mapKey.graphics;
         g.clear();
         FillPaths(g, [[0, 0, w, 0, w, h, 0, h]], 0, 0.75, null, null);
         var y:Number = 5;
         var i:int = 0;
         while (i < count)
         {
            var label:String;
            if (i < rows.length)
            {
               var f:int = int(rows[i]);
               g.lineStyle(1.5, this.FactionColour(f), 1, false, "none");
               FillPaths(g, [[8, y + 3, 22, y + 3, 22, y + 17, 8, y + 17]], this.FactionColour(f), FILL_ALPHA + 0.2, null, null);
               label = this.FactionName(f);
            }
            else
            {
               g.lineStyle(2.5, this.hud, 1, false, "none");
               g.moveTo(8, y + 10);
               g.lineTo(22, y + 10);
               label = "The front";
            }
            var t:TextField = this.MakeText(30, y - 1, w - 34, 22, false, 14);
            t.textColor = this.hud;
            GlobalFunc.SetText(t, label, false);
            this.mapKey.addChild(t);
            y += lineH;
            i++;
         }
         this.mapKey.x = 8;
         this.mapKey.y = MAP_H - h - 8;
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
         this.pulse = [];
         var zones:Array = this.layers[0];
         var i:int = 0;
         while (i < zones.length)
         {
            var z:Array = zones[i];
            var flags:int = int(z[6]);
            var name:String = String(z[1]).toUpperCase();
            if ((flags & 1) && Number(z[7]) >= 1)
            {
               name += "  (" + Math.round(Number(z[7])) + ")";
            }
            this.AddLabel(0, i, Number(z[2]), Number(z[3]), name, this.selected == "0:" + i, 0, (flags & 9) != 0 ? 2 : 4, 0.5);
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
            this.AddMark(1, i, Number(s[i][2]), Number(s[i][3]), (f & 2) ? "RaiderSettlementMarker" : (f & 1) ? "SettlementMarker" : "PotentialVassalSettlementMarker", String(s[i][1]), 0.75, (f & 4) != 0);
            this.AddLabel(1, i, Number(s[i][2]), Number(s[i][3]), String(s[i][1]), this.selected == "1:" + i, 20, (f & 1) ? 1 : 3, (f & 1) ? 0.45 : 0.6);
            i++;
         }
         var p:Array = this.layers[4];
         i = 0;
         while (i < p.length)
         {
            var ours:Boolean = String(p[i][4]) == "";
            this.AddMark(4, i, Number(p[i][2]), Number(p[i][3]), ours ? "MilitaryBaseMarker" : "EncampmentMarker", String(p[i][1]) + (ours ? "" : " (" + String(p[i][4]) + ")"), 0.6, false);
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
         this.AddMark(-1, 0, this.playerX, this.playerY, "PlayerLocMarker", "You", 0.9, false);
         this.PlaceMarks();
      }

      // A name on the map: param7 = pixels below the point, param8 = rank when names
      // would overlap (lower wins), param9 = the zoom it shows from.
      private function AddLabel(param1:int, param2:int, param3:Number, param4:Number, param5:String, param6:Boolean, param7:Number, param8:int, param9:Number) : void
      {
         var t:TextField = this.MakeText(0, 0, 220, 22, false, param1 == 0 ? 13 : 12);
         GlobalFunc.SetText(t, param1 == 0 ? param5 : param5.toUpperCase(), false);
         t.alpha = param6 ? 1 : param1 == 0 ? 0.85 : 0.7;
         var holder:Sprite = new Sprite();
         t.x = -110;
         t.y = -9 + param7;
         var fmt:TextFormat = t.defaultTextFormat;
         fmt.align = "center";
         t.defaultTextFormat = fmt;
         t.setTextFormat(fmt);
         holder.addChild(t);
         holder.mouseChildren = false;
         holder.mouseEnabled = false;
         this.mapIcons.addChild(holder);
         var at:Point = this.W2T(param3, param4);
         this.marks.push({"layer": param1, "index": param2, "tx": at.x, "ty": at.y, "clip": holder, "label": true,
                          "w": Math.min(220, t.textWidth + 8), "dy": param7, "rank": param6 ? 0 : param8, "zoom": param6 ? 0 : param9});
      }

      private function AddMark(param1:int, param2:int, param3:Number, param4:Number, param5:String, param6:String, param7:Number, param8:Boolean) : void
      {
         var clip:Sprite = new Sprite();
         var icon:DisplayObject = null;
         if (param5 != "" && this.iconDomain != null && this.iconDomain.hasDefinition(param5))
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
         clip.buttonMode = param1 >= 0;
         var me:Workshop_CaravanMenu = this;
         var layer:int = param1;
         var index:int = param2;
         var tip:String = param6;
         clip.addEventListener(MouseEvent.ROLL_OVER, function(e:MouseEvent):void { me.ShowTip(tip, clip); });
         clip.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.mapTip.visible = false; });
         clip.addEventListener(MouseEvent.CLICK, function(e:MouseEvent):void {
            if (!me.dragged && layer >= 0)
            {
               e.stopPropagation();
               me.Send(10 + layer, index);
            }
         });
         this.mapIcons.addChild(clip);
         var at:Point = this.W2T(param3, param4);
         this.marks.push({"layer": param1, "index": param2, "tx": at.x, "ty": at.y, "clip": clip, "label": false});
      }

      private function ShowTip(param1:String, param2:Sprite) : void
      {
         GlobalFunc.SetText(this.mapTip, param1, false);
         this.mapTip.x = Math.min(MAP_W - 300, param2.x + 14);
         this.mapTip.y = Math.max(0, param2.y - 26);
         this.mapTip.visible = true;
      }

      // Markers follow the map and hide outside it. Names show from their zoom (a
      // picked one always); where two would overlap, the better ranked one stays
      // (picked, our settlements, held or front sectors, other settlements, sectors).
      private function PlaceMarks() : void
      {
         var names:Array = [];
         var k:int = 0;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            var clip:Sprite = m.clip as Sprite;
            clip.x = this.offX + m.tx * this.mapScale;
            clip.y = this.offY + m.ty * this.mapScale;
            var inside:Boolean = clip.x >= 6 && clip.y >= 6 && clip.x <= MAP_W - 6 && clip.y <= MAP_H - 6;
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
         names.sortOn("rank", Array.NUMERIC);
         var taken:Array = [];
         k = 0;
         while (k < names.length)
         {
            var n:Object = names[k];
            var c:Sprite = n.clip as Sprite;
            var x0:Number = c.x - n.w / 2;
            var y0:Number = c.y - 9 + n.dy;
            var free:Boolean = true;
            var j:int = 0;
            while (j < taken.length && free)
            {
               var r:Array = taken[j];
               free = x0 + n.w < r[0] || x0 > r[2] || y0 + 18 < r[1] || y0 > r[3];
               j++;
            }
            if (free)
            {
               taken.push([x0, y0, x0 + n.w, y0 + 18]);
               c.visible = true;
            }
            k++;
         }
      }

      // ---- moving round

      private function MinScale() : Number
      {
         return MAP_H / TEX;
      }

      private function ApplyView() : void
      {
         var w:Number = TEX * this.mapScale;
         this.offX = w <= MAP_W ? (MAP_W - w) / 2 : Math.min(0, Math.max(MAP_W - w, this.offX));
         this.offY = w <= MAP_H ? (MAP_H - w) / 2 : Math.min(0, Math.max(MAP_H - w, this.offY));
         this.mapDirty = true;
      }

      private function ZoomAt(param1:Number, param2:Number, param3:Number) : void
      {
         var before:Number = this.mapScale;
         this.mapScale = Math.min(MAX_SCALE, Math.max(this.MinScale(), this.mapScale * param1));
         var f:Number = this.mapScale / before;
         this.offX = param2 - (param2 - this.offX) * f;
         this.offY = param3 - (param3 - this.offY) * f;
         this.ApplyView();
      }

      public function MapZoom(param1:Number) : void
      {
         this.ZoomAt(param1 > 0 ? 1.4 : 1 / 1.4, MAP_W / 2, MAP_H / 2);
      }

      public function MapCentre() : void
      {
         var at:Point = this.W2T(this.playerX, this.playerY);
         this.offX = MAP_W / 2 - at.x * this.mapScale;
         this.offY = MAP_H / 2 - at.y * this.mapScale;
         this.ApplyView();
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
            this.dragged = true;
         }
         if (this.dragged)
         {
            this.dragFrom = new Point(param1.stageX, param1.stageY);
            this.MapPan(dx, dy);
         }
      }

      // A click on the map (not on a marker): what is there.
      private function OnMapUp(param1:MouseEvent) : void
      {
         var was:Boolean = this.dragged;
         this.dragFrom = null;
         if (was)
         {
            return;
         }
         this.PickAt(this.mapView.mouseX, this.mapView.mouseY);
      }

      // A marker close to the point first, then the sector holding the ground there,
      // then a sector whose reach covers it.
      private function PickAt(param1:Number, param2:Number) : void
      {
         var k:int = 0;
         var pick:Object = null;
         var near:Number = 18;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            if (!m.label && m.layer >= 0)
            {
               var mx:Number = this.offX + m.tx * this.mapScale - param1;
               var my:Number = this.offY + m.ty * this.mapScale - param2;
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
            this.Send(10 + int(pick.layer), int(pick.index));
            return;
         }
         var w:Point = this.T2W((param1 - this.offX) / this.mapScale, (param2 - this.offY) / this.mapScale);
         if (this.provSide > 0)
         {
            var cx:int = Math.floor((w.x - this.provMin.x) / (this.provMax.x - this.provMin.x) * this.provSide);
            var cy:int = Math.floor((w.y - this.provMin.y) / (this.provMax.y - this.provMin.y) * this.provSide);
            var item:int = this.Cell(this.provItem, cx, cy);
            if (item >= 0)
            {
               this.Send(10, item);
               return;
            }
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
            this.Send(10, best);
         }
      }

      // Controller and keys on the map: d-pad or arrows pan, A picks what is under the
      // cross in the middle, LT/RT or Q/E zoom (as their button hints say).
      private function MapPad(param1:String) : Boolean
      {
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
         if (this.mapCross != null)
         {
            this.mapCross.visible = param1 && this.mapMode;  // the cross A picks under
         }
         if (param1 != this.onPad)
         {
            this.onPad = param1;
            this.SetPlatform(param1 ? PlatformChangeEvent.PLATFORM_PC_GAMEPAD : PlatformChangeEvent.PLATFORM_PC_KB_MOUSE, false);
         }
      }
   }
}