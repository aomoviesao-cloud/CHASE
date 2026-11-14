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
            this.mapBase.transform.colorTransform = this.Tint(MAP_BRIGHT, MAP_HUE);
            this.mapWater.transform.colorTransform = this.Tint(MAP_BRIGHT, MAP_HUE);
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
      // who holds the ground, in colours that read on the dark map
      private static const COLOURS:Object = {"minutemen": 0x2F78FF, "gunners": 0x3E9B3A, "raiders": 0xC0392B,
         "supermutants": 0xD4A72C, "ghouls": 0x9A6FD0, "mirelurks": 0x1FB5AD, "deathclaws": 0xB86A2C,
         "forged": 0xFF6A1A, "cultists": 0x7FF0FF, "synths": 0xF0F0F5};
      private static const SPARE_COLOURS:Array = [0xE05AA8, 0x8FD14F, 0x5A7FBF, 0xD08A5A, 0xA0A0A0];
      private static const NAMES:Object = {"minutemen": "Minutemen (us)", "supermutants": "Super mutants",
         "cultists": "Children of Atom", "forged": "The Forged", "mirelurks": "Mirelurks", "deathclaws": "Deathclaws"};

      // ---- water: generated by tools/map/worldmap.py, do not edit
      private static const WATER:String = "1756 0 1746 8 1746 14 1744 14 1742 22 1738 24 1738 30 1790 30 1792 32 1790 36 1734 36 1724 48 1718 48 1716 52 1704 52 1704 54 1690 52 1686 56 1686 62 1680 62 1676 66 1676 74 1678 74 1678 80 1682 82 1682 86 1678 88 1680 96 1674 100 1674 104 1676 104 1676 110 1686 118 1686 128 1680 136 1682 142 1676 146 1676 152 1682 160 1688 158 1688 150 1690 150 1690 144 1684 144 1684 140 1688 138 1688 128 1692 126 1692 122 1698 116 1702 116 1704 112 1708 112 1716 106 1714 88 1716 88 1720 76 1732 76 1744 64 1744 66 1750 66 1756 74 1768 76 1772 80 1772 86 1780 88 1778 96 1770 98 1768 104 1762 108 1762 118 1758 120 1756 128 1750 134 1740 136 1736 140 1736 146 1730 148 1730 152 1728 152 1728 170 1722 172 1722 176 1720 176 1732 188 1746 190 1744 192 1744 210 1742 210 1742 214 1734 216 1728 222 1728 236 1724 240 1726 246 1728 246 1728 252 1730 254 1748 254 1752 250 1762 252 1768 244 1768 236 1774 232 1774 224 1778 222 1778 218 1788 212 1790 204 1796 202 1794 200 1794 190 1796 190 1796 184 1802 178 1802 174 1806 174 1806 170 1810 170 1810 168 1820 168 1820 166 1834 168 1838 158 1844 158 1848 162 1844 174 1854 180 1856 190 1860 190 1860 192 1882 192 1886 202 1884 204 1866 204 1864 206 1866 210 1876 212 1876 218 1872 218 1868 222 1868 230 1874 234 1874 238 1866 240 1864 246 1862 246 1862 254 1866 254 1868 262 1860 264 1858 260 1854 262 1852 258 1848 258 1844 262 1844 266 1834 272 1834 276 1832 276 1832 282 1834 282 1832 300 1838 300 1838 306 1820 328 1814 328 1814 336 1806 338 1806 352 1802 354 1800 362 1802 362 1804 374 1808 376 1808 386 1806 386 1804 394 1810 400 1816 402 1814 410 1808 410 1808 406 1804 402 1800 402 1798 404 1800 410 1792 414 1790 424 1778 424 1776 430 1768 430 1762 438 1744 440 1738 446 1732 446 1732 442 1726 440 1718 446 1716 454 1706 444 1694 456 1694 460 1688 466 1682 468 1686 478 1682 478 1682 482 1674 488 1674 498 1672 498 1674 530 1672 530 1672 534 1674 534 1682 554 1686 554 1686 556 1690 556 1690 554 1708 556 1710 560 1718 560 1722 564 1722 568 1720 568 1720 572 1714 580 1716 588 1730 588 1736 580 1746 578 1746 574 1750 570 1760 570 1760 568 1768 566 1768 562 1780 562 1780 560 1788 558 1790 548 1810 548 1818 554 1818 562 1822 562 1824 566 1830 566 1830 568 1840 564 1848 570 1856 568 1856 570 1872 570 1874 574 1882 572 1886 576 1886 580 1896 586 1896 602 1888 604 1888 608 1898 610 1898 614 1900 614 1898 620 1900 618 1910 620 1908 628 1902 628 1898 622 1894 622 1894 628 1902 630 1900 638 1914 636 1920 642 1918 650 1926 656 1932 656 1934 662 1932 664 1918 662 1918 666 1914 666 1914 670 1910 670 1908 674 1894 676 1892 678 1892 688 1888 692 1882 692 1878 688 1870 688 1866 684 1866 674 1868 674 1870 664 1860 664 1858 660 1862 656 1872 656 1874 660 1880 660 1884 656 1884 652 1878 648 1878 650 1874 650 1874 654 1870 654 1870 650 1866 650 1864 638 1860 634 1856 634 1852 638 1852 642 1848 642 1848 648 1844 652 1840 652 1838 642 1840 642 1840 636 1844 634 1844 626 1834 622 1834 620 1824 622 1822 618 1806 618 1806 620 1794 620 1792 624 1786 624 1782 632 1776 630 1768 638 1760 638 1760 642 1764 646 1764 654 1770 660 1766 666 1750 664 1746 674 1736 676 1734 674 1736 666 1730 664 1728 666 1728 684 1734 686 1736 692 1732 696 1728 696 1722 688 1718 688 1718 682 1724 678 1724 666 1720 662 1708 664 1708 666 1698 662 1700 652 1702 652 1702 648 1698 648 1698 644 1708 638 1706 632 1704 632 1704 620 1708 616 1708 604 1710 604 1712 598 1702 596 1696 588 1686 588 1680 574 1664 564 1664 556 1662 556 1664 542 1660 540 1660 522 1656 520 1656 494 1648 492 1646 496 1640 496 1640 498 1634 498 1630 494 1620 494 1620 496 1616 496 1608 502 1608 522 1618 522 1624 528 1622 538 1614 544 1614 550 1604 558 1604 562 1596 562 1586 572 1586 576 1576 584 1574 596 1566 598 1566 602 1558 610 1556 622 1566 626 1566 628 1572 626 1576 630 1576 636 1574 638 1564 638 1562 642 1558 642 1558 646 1554 646 1552 658 1556 662 1560 662 1560 660 1566 660 1566 662 1588 660 1590 662 1588 676 1570 692 1570 706 1578 706 1578 702 1584 698 1584 694 1590 692 1592 688 1606 686 1606 688 1612 690 1610 706 1616 712 1616 726 1614 726 1612 734 1616 736 1616 742 1620 744 1620 754 1624 756 1626 764 1638 764 1638 766 1646 766 1646 768 1668 768 1672 764 1680 766 1678 774 1670 774 1664 782 1656 782 1656 786 1652 786 1652 784 1646 786 1646 794 1642 794 1642 798 1636 804 1636 824 1638 824 1638 828 1644 836 1646 848 1660 860 1660 866 1668 870 1668 894 1654 908 1654 918 1652 918 1656 934 1658 936 1664 934 1670 926 1688 928 1696 936 1698 948 1702 952 1712 954 1710 962 1704 960 1706 962 1704 970 1708 974 1708 1000 1704 1004 1684 1004 1680 1000 1680 990 1676 988 1674 980 1670 976 1666 978 1664 972 1658 972 1658 964 1654 962 1656 952 1650 950 1644 942 1634 942 1636 940 1636 926 1640 922 1644 922 1642 914 1648 906 1646 894 1644 894 1644 878 1642 876 1612 876 1608 870 1598 866 1598 862 1594 862 1584 852 1584 848 1574 840 1576 826 1572 824 1572 820 1568 816 1570 808 1574 806 1574 800 1568 800 1566 796 1560 798 1552 808 1538 810 1538 808 1532 808 1528 804 1520 804 1510 792 1502 790 1504 798 1498 802 1500 810 1494 814 1494 822 1492 822 1494 834 1488 836 1484 832 1482 838 1484 840 1494 840 1494 838 1506 836 1510 832 1522 832 1528 826 1534 826 1538 830 1538 836 1536 836 1534 842 1528 844 1528 848 1532 850 1532 864 1528 866 1528 876 1524 878 1520 888 1524 892 1532 890 1534 866 1536 866 1538 860 1546 860 1548 868 1550 868 1550 878 1552 878 1554 884 1558 884 1562 888 1572 886 1572 888 1592 892 1604 902 1604 906 1608 906 1608 902 1612 902 1614 908 1612 908 1610 914 1614 918 1614 924 1608 926 1606 922 1602 922 1602 918 1598 918 1596 914 1590 912 1592 904 1586 904 1584 906 1584 910 1588 912 1586 922 1592 926 1594 934 1590 934 1586 938 1586 942 1578 950 1572 952 1570 958 1566 958 1566 954 1562 954 1562 952 1558 956 1550 954 1548 948 1542 946 1542 944 1522 942 1522 950 1516 954 1516 958 1508 960 1508 958 1502 958 1496 952 1496 948 1498 948 1496 942 1476 940 1472 936 1472 924 1464 926 1464 920 1458 914 1458 908 1436 886 1436 882 1430 878 1430 872 1426 870 1428 860 1432 856 1436 856 1436 852 1428 852 1420 842 1410 838 1406 824 1392 810 1392 800 1400 794 1400 786 1406 784 1408 790 1412 790 1412 778 1408 776 1408 770 1406 770 1410 760 1404 756 1404 748 1400 744 1396 724 1400 720 1408 718 1408 710 1414 704 1414 696 1404 686 1368 684 1368 686 1356 690 1354 694 1346 694 1342 688 1336 688 1336 692 1334 692 1334 696 1328 704 1332 714 1328 718 1326 732 1316 732 1316 734 1318 734 1318 738 1324 738 1324 736 1338 738 1340 752 1330 762 1324 764 1324 768 1318 776 1294 778 1296 786 1292 790 1276 788 1272 784 1266 792 1258 792 1252 798 1252 806 1258 814 1266 812 1266 814 1274 816 1274 814 1284 814 1288 810 1288 804 1296 806 1300 800 1312 800 1314 804 1322 804 1322 802 1338 804 1342 800 1344 802 1350 800 1352 802 1352 814 1356 816 1356 826 1368 830 1368 840 1362 842 1360 846 1370 852 1368 854 1370 864 1366 864 1366 870 1362 872 1362 876 1380 892 1378 900 1384 902 1386 912 1412 912 1414 908 1418 908 1418 910 1424 912 1424 916 1422 916 1424 926 1416 932 1404 932 1400 936 1390 936 1384 942 1374 944 1374 954 1368 956 1366 960 1374 968 1386 972 1388 976 1386 976 1384 982 1370 980 1374 986 1380 988 1380 992 1376 996 1372 996 1368 992 1360 992 1358 998 1356 998 1356 1010 1368 1010 1370 1016 1366 1020 1356 1020 1356 1018 1344 1020 1346 1024 1350 1024 1350 1030 1356 1032 1356 1042 1348 1044 1348 1040 1342 1040 1336 1032 1330 1034 1330 1038 1326 1038 1326 1042 1322 1042 1322 1046 1318 1046 1314 1042 1312 1044 1314 1052 1312 1052 1308 1064 1304 1066 1304 1072 1300 1074 1300 1080 1294 1084 1292 1096 1288 1096 1286 1090 1280 1094 1280 1102 1272 1106 1270 1116 1268 1116 1270 1128 1262 1126 1260 1134 1262 1136 1264 1134 1286 1136 1288 1128 1298 1126 1298 1122 1302 1122 1302 1118 1308 1114 1308 1108 1312 1106 1312 1096 1318 1092 1316 1086 1320 1082 1330 1082 1330 1080 1336 1080 1336 1078 1340 1078 1348 1072 1352 1072 1352 1074 1358 1072 1364 1088 1370 1086 1372 1082 1376 1082 1388 1094 1388 1102 1382 1104 1382 1108 1386 1108 1390 1102 1394 1102 1398 1108 1402 1108 1406 1114 1412 1116 1414 1124 1422 1120 1424 1128 1430 1130 1432 1138 1430 1140 1416 1140 1418 1144 1428 1144 1428 1152 1430 1152 1428 1156 1386 1156 1386 1154 1378 1154 1370 1164 1366 1164 1362 1170 1354 1172 1352 1178 1344 1182 1346 1186 1352 1186 1362 1176 1410 1176 1414 1172 1424 1174 1424 1170 1432 1172 1432 1170 1446 1168 1448 1170 1446 1178 1450 1178 1454 1184 1474 1180 1476 1186 1482 1192 1498 1196 1502 1200 1502 1206 1500 1206 1500 1212 1496 1214 1500 1228 1494 1234 1482 1232 1478 1238 1474 1238 1474 1242 1468 1246 1468 1250 1460 1258 1460 1268 1458 1268 1460 1278 1452 1286 1450 1286 1450 1280 1446 1276 1436 1276 1432 1272 1424 1272 1420 1268 1414 1268 1414 1262 1408 1264 1406 1260 1398 1258 1394 1252 1382 1252 1378 1258 1374 1258 1374 1262 1368 1268 1358 1268 1358 1270 1350 1270 1348 1266 1332 1264 1328 1260 1328 1256 1332 1252 1332 1246 1322 1246 1322 1250 1324 1250 1322 1256 1312 1256 1304 1262 1298 1262 1298 1270 1294 1272 1294 1280 1308 1280 1308 1278 1312 1280 1312 1304 1308 1308 1284 1310 1284 1336 1290 1336 1290 1334 1298 1336 1308 1322 1314 1324 1314 1328 1308 1336 1306 1366 1300 1372 1300 1386 1304 1390 1304 1396 1300 1400 1300 1408 1294 1408 1288 1416 1292 1420 1290 1436 1288 1438 1282 1436 1282 1438 1276 1440 1276 1446 1266 1452 1266 1462 1268 1462 1270 1468 1274 1468 1276 1462 1290 1462 1292 1466 1304 1464 1306 1468 1312 1466 1312 1460 1308 1456 1308 1446 1304 1444 1300 1434 1306 1432 1310 1428 1312 1420 1314 1420 1312 1406 1314 1406 1318 1394 1326 1392 1328 1388 1334 1388 1336 1394 1340 1394 1338 1374 1342 1372 1342 1368 1338 1366 1338 1362 1342 1358 1346 1358 1356 1348 1360 1348 1360 1350 1372 1348 1374 1350 1374 1362 1358 1366 1362 1372 1370 1372 1374 1368 1388 1370 1394 1364 1404 1362 1410 1356 1416 1356 1418 1358 1416 1368 1422 1374 1422 1378 1426 1380 1426 1386 1434 1396 1432 1408 1434 1408 1436 1414 1430 1416 1428 1420 1416 1418 1416 1420 1392 1422 1392 1424 1386 1424 1386 1426 1370 1426 1370 1424 1366 1426 1368 1430 1374 1430 1378 1434 1378 1438 1372 1444 1370 1454 1366 1458 1362 1458 1362 1466 1366 1466 1370 1472 1382 1472 1386 1476 1390 1476 1398 1470 1404 1470 1402 1474 1408 1476 1408 1480 1404 1480 1398 1486 1392 1486 1390 1480 1384 1482 1384 1486 1386 1486 1384 1496 1388 1498 1390 1504 1402 1500 1404 1492 1414 1484 1416 1486 1442 1486 1446 1482 1460 1482 1460 1478 1472 1476 1472 1474 1486 1476 1486 1478 1496 1478 1496 1476 1506 1476 1508 1472 1512 1472 1516 1468 1518 1456 1510 1454 1506 1450 1506 1444 1514 1444 1514 1448 1518 1448 1518 1450 1524 1448 1524 1444 1514 1442 1518 1432 1512 1430 1512 1424 1518 1420 1518 1414 1512 1410 1512 1402 1514 1400 1526 1400 1526 1398 1532 1398 1532 1396 1544 1396 1554 1406 1556 1422 1560 1424 1560 1430 1556 1430 1556 1432 1568 1434 1570 1428 1576 1428 1576 1430 1582 1432 1580 1438 1582 1438 1584 1446 1574 1448 1572 1458 1576 1458 1578 1454 1586 1456 1588 1452 1594 1454 1594 1458 1590 1462 1578 1464 1570 1470 1562 1468 1560 1474 1570 1474 1572 1476 1570 1486 1568 1486 1568 1494 1584 1510 1588 1510 1588 1508 1592 1510 1590 1514 1592 1514 1596 1526 1586 1528 1586 1532 1592 1538 1590 1538 1590 1542 1586 1544 1584 1550 1578 1550 1574 1554 1560 1556 1556 1552 1556 1542 1546 1540 1540 1546 1540 1550 1534 1552 1534 1556 1532 1556 1534 1558 1534 1572 1532 1570 1528 1572 1528 1580 1526 1580 1528 1586 1518 1586 1516 1584 1516 1578 1518 1578 1518 1574 1522 1574 1524 1566 1520 1566 1514 1572 1514 1576 1508 1584 1506 1600 1514 1606 1512 1614 1514 1614 1516 1626 1518 1626 1516 1634 1512 1634 1512 1630 1506 1630 1506 1634 1500 1636 1498 1632 1492 1630 1492 1618 1496 1614 1502 1614 1502 1606 1496 1604 1496 1596 1494 1596 1494 1592 1500 1586 1502 1578 1500 1576 1492 1578 1486 1584 1486 1590 1490 1594 1486 1604 1490 1608 1486 1610 1486 1614 1480 1620 1474 1620 1474 1616 1468 1616 1470 1624 1484 1622 1488 1626 1486 1632 1468 1630 1468 1636 1472 1640 1484 1642 1486 1648 1482 1652 1474 1652 1472 1656 1468 1656 1466 1646 1458 1646 1456 1652 1464 1654 1464 1658 1470 1664 1470 1672 1476 1670 1474 1666 1478 1662 1488 1664 1490 1666 1488 1670 1494 1672 1496 1668 1488 1660 1488 1652 1490 1652 1494 1640 1500 1642 1502 1656 1506 1656 1506 1652 1510 1648 1526 1644 1538 1654 1538 1658 1542 1662 1542 1668 1538 1668 1538 1670 1528 1668 1526 1670 1528 1676 1522 1678 1524 1680 1522 1686 1516 1686 1516 1682 1502 1684 1500 1694 1506 1698 1506 1704 1498 1704 1496 1712 1480 1722 1482 1726 1498 1726 1508 1716 1516 1716 1524 1726 1540 1726 1542 1730 1538 1734 1524 1734 1522 1736 1524 1744 1530 1744 1530 1752 1546 1764 1548 1774 1554 1774 1554 1772 1560 1774 1564 1790 1570 1794 1572 1800 1578 1800 1578 1796 1572 1792 1572 1784 1576 1780 1576 1760 1580 1758 1580 1752 1584 1748 1586 1728 1592 1726 1592 1724 1608 1724 1608 1726 1664 1726 1664 1724 1668 1724 1664 1734 1618 1734 1618 1738 1632 1748 1634 1758 1640 1758 1644 1754 1646 1746 1650 1746 1650 1744 1654 1748 1662 1748 1662 1746 1674 1748 1674 1746 1678 1746 1678 1742 1682 1742 1682 1738 1686 1738 1686 1734 1688 1734 1686 1728 1692 1724 1692 1720 1696 1716 1706 1716 1706 1714 1720 1716 1720 1714 1724 1714 1738 1728 1740 1726 1790 1726 1792 1730 1788 1734 1744 1734 1742 1738 1746 1738 1750 1744 1754 1744 1756 1750 1766 1760 1772 1760 1774 1764 1780 1764 1782 1768 1790 1768 1790 1770 1798 1772 1802 1768 1828 1766 1828 1768 1840 1772 1846 1780 1850 1780 1846 1800 1852 1798 1852 1792 1854 1792 1856 1784 1864 1782 1864 1784 1872 1786 1868 1798 1864 1800 1866 1808 1870 1808 1876 1802 1876 1798 1880 1798 1880 1796 1894 1796 1894 1798 1898 1798 1898 1802 1902 1804 1906 1814 1914 1816 1916 1826 1924 1826 1928 1832 1948 1832 1960 1844 1974 1844 1976 1840 1986 1840 1986 1838 2046 1840 2048 1838 2048 2 2046 0;1854 30 1914 30 1916 36 1852 36;1978 30 2018 30 2020 32 2020 100 2016 100 2016 102 2012 100 2012 38 2010 36 1978 36 1976 34;1502 50 1492 54 1492 60 1498 60 1498 62 1504 62 1506 58 1522 60 1522 58 1512 58 1512 54;1214 66 1210 70 1204 70 1204 76 1208 72 1218 72 1218 66;1144 92 1134 96 1132 100 1120 102 1116 108 1112 108 1112 114 1106 118 1104 126 1110 132 1116 132 1120 138 1128 140 1128 146 1122 148 1122 154 1130 156 1136 162 1134 166 1140 170 1140 174 1152 184 1152 182 1160 182 1160 178 1166 174 1166 166 1162 162 1164 160 1162 140 1166 140 1166 138 1164 138 1164 130 1154 126 1154 122 1144 116 1144 110 1148 108 1148 100 1146 100;622 96 616 104 610 104 602 112 588 112 586 108 562 108 560 110 562 116 568 116 570 120 576 120 580 124 582 142 580 142 580 148 576 150 576 156 574 156 576 162 568 166 568 180 560 180 552 188 544 190 540 194 542 200 548 200 548 198 562 200 568 190 576 190 584 182 594 182 600 176 600 170 606 168 610 160 634 160 634 158 638 158 638 154 640 154 638 148 660 130 660 122 656 118 654 108 644 108 640 104 632 106 632 102;524 102 520 104 520 108 534 108 532 102;544 104 542 104 542 108 548 108 552 112 556 110 554 104;494 112 488 114 486 118 490 120 492 116 496 116 496 112;1322 130 1318 132 1318 142 1314 146 1322 146 1322 138 1324 138 1324 130;470 138 464 142 464 146 468 146 472 142 472 138;2016 160 2020 162 2020 226 2018 228 2012 226 2012 162 2016 162;1318 160 1314 162 1314 166 1308 172 1312 182 1314 182 1314 188 1316 188 1312 202 1318 204 1318 206 1326 206 1330 212 1334 212 1336 214 1336 218 1332 220 1334 224 1346 224 1350 220 1350 216 1354 216 1356 212 1362 212 1364 208 1384 212 1386 216 1398 216 1402 220 1402 224 1412 226 1412 234 1416 236 1418 252 1422 256 1432 256 1436 260 1436 268 1446 276 1454 276 1458 284 1464 284 1466 276 1470 272 1476 272 1480 278 1490 280 1490 282 1496 282 1496 278 1504 278 1504 276 1510 276 1514 280 1520 280 1524 276 1526 278 1548 280 1550 282 1548 316 1552 316 1552 308 1556 306 1554 292 1556 292 1556 286 1558 286 1560 280 1554 278 1546 266 1542 266 1540 252 1532 252 1532 250 1518 252 1516 242 1506 246 1500 238 1490 240 1486 248 1476 246 1472 240 1460 240 1458 236 1454 236 1450 242 1444 242 1442 238 1434 236 1434 228 1432 228 1434 222 1428 216 1430 204 1422 202 1418 208 1414 208 1412 202 1410 202 1408 190 1400 182 1384 184 1380 180 1378 172 1372 168 1370 174 1364 180 1356 180 1352 184 1340 182 1340 184 1334 184 1330 188 1330 186 1326 186 1326 182 1320 180 1320 176 1324 172 1336 174 1336 170 1328 168 1326 164 1322 164;434 198 432 198 432 210 436 210 436 198;528 198 524 200 522 206 516 208 518 214 522 214 522 216 526 216 530 212 530 200;1940 208 1956 208 1960 212 1962 222 1958 224 1958 228 1962 232 1968 232 1974 238 1968 246 1966 256 1962 256 1958 248 1948 246 1948 242 1944 238 1946 236 1944 226 1940 224 1940 218 1938 218;750 208 744 212 744 226 748 228 748 234 756 242 760 242 762 236 764 236 762 222 766 222 768 212 758 210 758 208;508 212 502 214 502 218 498 218 498 224 502 224 502 230 500 230 498 238 490 238 484 224 476 224 472 228 466 226 466 224 458 224 454 230 446 230 444 226 440 226 438 230 446 234 446 240 460 238 462 244 482 240 482 246 474 248 472 252 456 252 452 248 448 252 448 256 478 256 478 254 488 254 490 250 496 250 516 230 516 220;426 230 424 230 426 238 436 238 436 234;440 252 432 260 420 258 418 268 422 268 424 264 434 264 436 260 442 260 444 254 440 254;1882 260 1890 262 1888 282 1892 284 1892 292 1888 296 1884 296 1876 290 1876 282 1884 278 1882 272 1880 272 1880 262;1170 264 1166 268 1162 268 1162 276 1166 278 1166 282 1170 282 1170 294 1172 294 1168 314 1162 314 1162 340 1170 342 1172 346 1180 346 1184 342 1184 336 1188 334 1188 330 1186 330 1186 320 1188 320 1188 306 1186 306 1188 270 1182 264 1176 264 1176 266;1866 284 1872 286 1872 296 1868 300 1864 298 1864 286;2014 286 2020 288 2020 350 2018 352 2012 352 2012 288;1912 292 1916 292 1916 298 1908 300 1906 296 1912 294;342 306 338 310 334 310 334 314 340 314 344 310;1796 312 1792 314 1790 322 1786 322 1786 328 1790 328 1794 332 1802 332 1802 326 1808 326 1810 318 1806 318 1802 312;1268 328 1264 330 1264 334 1266 334 1266 338 1272 338 1272 330;1548 334 1546 334 1544 346 1550 346 1550 342 1552 342 1552 334;1854 342 1860 346 1860 350 1850 360 1840 350 1850 348;1832 352 1838 354 1838 362 1836 362 1836 370 1834 370 1836 380 1828 378 1828 368 1826 368;2014 412 2020 414 2020 476 2016 476 2016 478 2012 476 2012 414;982 422 980 424 970 424 966 428 964 444 960 446 962 458 978 474 978 478 974 478 972 486 964 486 964 492 978 492 980 494 980 506 982 506 982 512 984 512 986 532 992 536 990 550 994 550 1004 560 1002 568 1006 568 1010 564 1018 564 1024 558 1022 548 1020 548 1020 536 1024 534 1024 510 1028 506 1028 500 1022 494 1020 484 1014 482 1010 476 1004 476 1006 464 1008 464 1006 458 1004 458 1004 448 994 440 992 430;448 424 442 426 434 434 436 440 410 438 408 444 402 448 402 454 396 456 390 464 384 464 382 460 360 460 360 466 368 466 366 468 368 472 382 472 382 470 392 472 392 476 382 480 382 488 388 494 412 492 414 496 422 496 422 500 428 502 428 504 446 504 446 502 450 502 450 504 472 506 472 502 468 500 470 476 474 472 482 472 482 470 488 470 488 472 496 474 500 470 500 462 498 462 498 458 494 458 490 446 480 440 480 432 474 430 470 434 462 434 462 432 454 430 454 424;1560 428 1556 430 1558 444 1552 448 1554 456 1558 454 1556 450 1564 450 1570 444 1568 432 1564 428;1836 444 1840 444 1842 448 1852 452 1852 458 1848 456 1842 462 1834 454;1550 464 1548 464 1548 472 1550 472 1548 474 1548 486 1560 498 1562 512 1550 524 1548 532 1540 538 1540 542 1536 542 1536 538 1532 538 1532 556 1538 554 1538 552 1542 554 1544 550 1550 550 1550 552 1560 550 1562 556 1568 558 1574 552 1576 544 1580 542 1582 534 1586 532 1586 524 1592 524 1592 522 1598 520 1598 496 1594 492 1588 492 1588 490 1576 490 1572 478 1562 478 1558 474 1558 470 1556 470 1556 474 1552 474 1554 464;1158 484 1154 486 1154 490 1158 492 1158 508 1150 510 1146 514 1146 518 1144 518 1146 528 1138 538 1134 536 1136 544 1132 546 1130 558 1124 560 1120 564 1120 570 1118 570 1120 582 1124 584 1124 592 1120 596 1120 616 1118 616 1118 620 1120 620 1122 630 1130 636 1130 646 1134 644 1138 648 1138 666 1136 666 1136 670 1140 674 1148 672 1152 668 1152 664 1162 660 1160 650 1166 644 1168 634 1174 632 1172 626 1166 626 1160 634 1154 634 1144 624 1144 618 1138 612 1136 602 1132 598 1132 594 1138 588 1142 588 1152 574 1158 572 1156 566 1164 564 1166 558 1168 558 1166 548 1168 548 1168 536 1172 534 1174 500 1168 496 1166 488 1162 488;560 504 556 506 556 514 562 520 568 520 570 510 578 512 582 516 582 520 588 518 588 512 584 508 572 508 568 504;582 524 578 528 572 528 572 532 582 532 584 530 584 524;1506 534 1496 538 1496 540 1484 542 1482 548 1492 546 1492 544 1512 542 1512 534;2016 536 2020 538 2020 600 2010 604 2008 598 2012 594 2012 538 2016 538;1076 568 1074 568 1074 574 1084 578 1084 574;1096 584 1092 586 1094 592 1100 590 1100 586;1016 588 1014 588 1014 592 1018 594 1018 598 1026 600 1026 596 1020 594 1018 588;1070 592 1066 594 1066 598 1068 598 1066 604 1054 604 1048 612 1044 612 1044 608 1040 610 1040 622 1042 624 1048 624 1048 620 1060 618 1064 612 1072 612 1072 614 1084 616 1084 618 1088 616 1084 612 1084 608 1076 602 1076 596 1070 594;1106 596 1102 598 1102 602 1104 602 1104 610 1110 612 1110 598 1106 598;798 608 794 610 796 622 800 622 806 616 806 612 802 608;1492 612 1486 616 1486 622 1484 622 1484 628 1480 630 1480 636 1470 644 1470 650 1466 652 1466 658 1464 658 1466 666 1462 666 1460 684 1452 692 1446 692 1446 694 1442 694 1442 692 1422 694 1420 702 1428 710 1432 710 1432 708 1454 708 1456 704 1466 702 1468 686 1470 686 1470 680 1476 672 1474 662 1482 660 1492 650 1488 638 1498 628 1498 622 1502 620 1500 614;812 634 808 638 804 638 804 642 814 644 816 636;1286 636 1276 644 1274 652 1270 654 1270 664 1268 666 1258 664 1252 670 1244 670 1244 666 1238 664 1238 662 1232 662 1228 666 1228 670 1212 668 1210 664 1186 664 1186 666 1180 666 1180 668 1166 666 1166 668 1160 670 1158 678 1152 680 1152 686 1158 692 1164 692 1164 690 1192 692 1194 690 1200 698 1214 696 1220 702 1230 700 1230 694 1232 694 1232 696 1242 698 1242 702 1256 700 1258 704 1264 704 1268 708 1286 704 1288 700 1292 700 1298 708 1314 708 1320 702 1320 696 1324 694 1324 688 1328 686 1328 676 1308 674 1302 680 1292 682 1292 684 1286 684 1284 680 1274 680 1272 678 1274 670 1278 668 1278 662 1286 656 1286 650 1288 650 1288 638;2014 662 2020 664 2020 724 2016 728 2012 726 2012 664;1936 678 1942 680 1940 688 1936 688 1936 684 1934 684;1692 692 1700 694 1700 698 1696 702 1692 702 1692 698 1690 698;386 702 384 704 374 704 370 708 370 714 380 714 382 718 388 718 388 716 404 718 402 708 392 708;1682 704 1686 704 1690 708 1690 712 1684 718 1684 722 1680 724 1680 722 1674 720 1674 716 1676 716 1676 712;1720 704 1732 704 1734 706 1730 730 1736 732 1738 738 1736 738 1736 748 1728 750 1728 752 1714 746 1714 734 1718 730 1716 708;1694 718 1696 720 1706 720 1708 728 1702 730 1702 728 1692 726 1690 722;1286 728 1280 732 1284 738 1292 736 1294 740 1300 740 1304 736 1298 728 1294 728 1292 732 1288 732;1694 732 1702 732 1704 742 1690 746;1676 734 1682 736 1684 748 1674 748 1674 736;1582 738 1576 742 1574 748 1564 750 1564 758 1572 766 1572 786 1578 792 1590 796 1596 790 1598 764 1596 764 1594 756 1586 750 1586 740;458 752 450 756 450 764 456 770 458 770 456 760 460 758;1686 760 1694 760 1696 766 1690 768 1686 764;562 766 558 768 556 778 560 778 560 774 564 772;752 768 742 774 744 792 748 796 772 796 776 800 786 800 786 798 800 800 804 796 806 786 800 784 798 780 786 780 780 772 762 772 758 768;720 772 716 774 714 780 708 778 698 790 690 792 690 800 684 800 684 804 680 806 680 816 678 816 678 820 672 828 674 838 668 844 668 852 666 852 666 856 668 856 668 882 666 882 668 896 662 904 652 902 652 922 654 922 652 936 666 930 668 940 672 944 678 942 678 940 688 938 688 930 686 930 688 918 684 916 684 912 688 912 692 908 692 900 696 896 696 884 698 884 698 872 696 870 704 872 706 870 706 860 710 860 714 856 712 852 706 858 700 856 704 820 712 814 712 808 716 806 716 800 720 796 736 794 736 790 734 790 736 776 732 772 728 772 728 774;2008 786 2014 786 2014 788 2020 790 2020 850 2018 852 2012 852 2012 794 2010 794;1084 788 1082 788 1082 792 1088 792 1088 796 1094 798 1094 792;820 796 814 798 814 802 810 804 810 812 812 812 812 818 818 822 820 834 824 836 824 846 826 846 828 854 832 856 832 862 828 866 830 892 846 908 850 906 856 914 868 914 870 920 880 920 886 930 892 928 898 936 912 936 914 944 922 952 928 952 928 956 936 956 938 960 950 956 952 948 948 944 944 918 938 914 940 904 938 904 934 894 926 896 924 902 918 906 924 912 924 916 910 918 908 916 910 906 906 906 906 904 890 906 890 908 876 906 874 902 872 904 868 902 868 896 862 896 858 890 848 888 848 880 842 876 842 872 838 868 838 856 840 856 838 816 836 816 834 808 830 806 830 802 826 802;1208 800 1202 804 1202 810 1198 814 1192 814 1192 818 1204 830 1210 826 1212 820 1236 820 1238 818 1234 814 1234 810 1230 810 1222 800;1140 802 1138 802 1138 810 1144 812 1146 816 1154 816 1156 806;1514 818 1520 818 1522 824 1514 826 1512 824;1168 824 1164 826 1166 828 1164 844 1162 846 1158 846 1158 844 1152 846 1152 852 1148 854 1144 866 1152 866 1152 868 1168 870 1168 872 1176 870 1176 874 1180 874 1192 858 1192 848 1196 844 1196 834 1186 824 1182 824 1180 828 1172 828;618 842 616 842 618 852 622 852 622 854 632 852 632 848 628 844 620 846 620 842;640 844 636 848 646 856 648 846 640 846;628 860 624 862 626 870 632 868 632 862;640 864 636 866 636 870 646 874 646 878 640 882 644 886 652 878 652 866 650 864;1140 874 1134 880 1074 882 1074 886 1070 886 1066 890 1042 896 1040 898 1040 910 1044 912 1044 916 1040 920 1044 924 1044 934 1046 934 1048 944 1050 946 1080 944 1084 940 1098 938 1098 934 1106 936 1110 932 1110 926 1116 920 1120 920 1124 912 1138 912 1142 906 1148 906 1148 908 1166 906 1168 908 1168 906 1172 906 1174 900 1180 902 1182 892 1180 892 1178 882 1162 882 1160 878;956 884 952 888 948 888 948 902 950 902 950 910 956 912 956 916 954 916 956 928 954 930 958 932 962 952 968 952 972 948 978 948 982 952 1002 950 1002 948 1004 950 1024 948 1026 952 1036 950 1038 940 1036 940 1036 934 1030 932 1030 926 1032 926 1030 916 1024 916 1028 906 1022 900 996 900 988 894 982 894 978 890 978 884 974 884 974 886;2014 912 2018 914 2018 976 2016 978 2012 976 2012 914;658 944 654 946 654 958 656 960 660 958 660 946;1586 946 1590 946 1592 952 1590 952 1590 960 1582 962 1576 956;1536 948 1540 950 1540 958 1534 964 1530 964 1526 960 1526 952 1534 952;680 950 668 954 670 976 664 978 662 970 650 968 650 976 644 978 644 982 648 986 646 996 650 998 650 1008 644 1014 652 1020 658 1020 662 1016 668 1018 668 1020 674 1020 674 1018 686 1016 690 1012 688 998 686 998 686 988 684 988 684 978 682 978 684 952;1568 960 1574 962 1572 968 1566 966;632 962 630 962 630 968 632 968 632 984 634 984 634 974 638 974 638 968;888 1016 882 1022 866 1020 866 1022 860 1024 854 1046 860 1054 864 1054 864 1058 874 1056 874 1058 884 1060 884 1062 896 1062 896 1058 904 1052 904 1034 890 1026 892 1018;694 1024 688 1030 680 1032 682 1058 684 1058 686 1066 690 1066 690 1070 700 1072 706 1078 706 1082 710 1082 720 1092 724 1102 730 1102 736 1088 738 1088 738 1080 734 1080 732 1072 724 1072 722 1068 718 1068 716 1062 712 1060 712 1054 702 1050 696 1044 696 1026;2012 1038 2018 1040 2018 1100 2016 1102 2012 1100;456 1104 450 1106 450 1112 454 1114 456 1122 450 1130 444 1132 452 1140 452 1146 456 1150 456 1162 462 1162 460 1168 456 1170 456 1190 458 1190 458 1194 456 1194 456 1200 454 1200 454 1208 464 1208 464 1222 474 1226 472 1232 470 1232 470 1238 468 1238 468 1248 470 1248 474 1260 480 1266 484 1266 488 1260 494 1262 488 1284 482 1286 482 1290 480 1290 482 1308 484 1308 484 1312 492 1314 492 1320 496 1322 496 1328 502 1330 502 1334 508 1342 518 1344 518 1342 522 1342 524 1336 528 1336 532 1342 538 1342 556 1326 558 1318 566 1316 566 1310 556 1300 566 1288 570 1288 576 1282 578 1272 572 1270 568 1282 554 1288 542 1300 534 1298 532 1290 536 1286 536 1280 528 1278 528 1270 532 1266 532 1258 534 1258 536 1250 530 1244 530 1240 536 1234 536 1226 544 1218 546 1204 536 1198 536 1190 534 1190 534 1186 530 1186 530 1182 526 1182 526 1178 508 1180 500 1172 500 1168 498 1168 500 1164 498 1164 498 1156 492 1148 492 1138 490 1138 488 1124 480 1116 466 1116 462 1112 462 1108;726 1116 720 1118 720 1122 712 1128 712 1132 708 1136 704 1136 704 1138 700 1138 700 1140 696 1140 688 1146 688 1158 692 1162 690 1168 704 1180 704 1194 700 1198 702 1208 706 1210 706 1214 714 1216 718 1224 734 1224 738 1236 742 1236 742 1234 752 1236 764 1248 774 1248 780 1254 794 1254 794 1258 804 1256 810 1262 810 1266 814 1268 812 1276 814 1276 816 1290 814 1290 812 1298 816 1302 834 1298 838 1280 836 1280 832 1262 822 1254 822 1246 808 1244 802 1238 802 1234 798 1234 798 1230 794 1230 794 1226 786 1226 786 1222 778 1224 774 1228 758 1228 752 1220 744 1220 736 1212 734 1204 724 1208 714 1200 712 1186 716 1182 722 1184 722 1178 712 1168 712 1160 716 1158 718 1152 720 1154 730 1152 736 1144 738 1134 740 1134 740 1130 738 1130 738 1126 734 1126 732 1118;1412 1140 1400 1140 1400 1144 1410 1144;1244 1140 1240 1144 1242 1150 1246 1150 1246 1146 1248 1146 1246 1140;2012 1164 2018 1166 2018 1226 2016 1228 2012 1226;732 1172 730 1172 728 1184 732 1184 732 1182 738 1184 738 1188 730 1192 732 1196 736 1196 740 1190 744 1190 752 1182 752 1174 750 1172;1426 1212 1416 1214 1416 1218 1410 1220 1412 1228 1408 1230 1408 1250 1410 1252 1418 1250 1418 1254 1422 1250 1432 1250 1436 1254 1436 1260 1444 1260 1446 1256 1452 1254 1452 1242 1454 1242 1454 1236 1450 1234 1450 1228 1448 1228 1448 1218 1438 1214 1438 1212;1628 1266 1638 1266 1638 1268 1646 1266 1650 1270 1650 1274 1654 1274 1654 1276 1666 1272 1666 1266 1672 1266 1672 1268 1680 1266 1684 1272 1696 1272 1702 1280 1712 1280 1720 1288 1720 1300 1716 1304 1722 1306 1724 1312 1720 1314 1722 1326 1716 1330 1716 1348 1718 1348 1716 1358 1720 1360 1720 1366 1716 1368 1716 1372 1720 1376 1732 1376 1734 1382 1728 1384 1728 1386 1722 1386 1722 1388 1714 1388 1710 1392 1700 1392 1698 1388 1694 1388 1692 1390 1692 1402 1696 1402 1696 1400 1706 1400 1708 1402 1706 1410 1702 1410 1702 1414 1698 1414 1698 1418 1694 1422 1686 1424 1686 1422 1680 1420 1680 1414 1690 1410 1690 1406 1684 1400 1674 1400 1672 1396 1668 1396 1668 1400 1662 1402 1660 1400 1662 1390 1656 1382 1656 1376 1650 1374 1648 1378 1642 1378 1642 1374 1636 1368 1638 1362 1642 1362 1644 1368 1648 1368 1650 1360 1656 1354 1652 1352 1652 1348 1648 1348 1646 1356 1642 1356 1638 1352 1634 1342 1646 1338 1638 1328 1638 1314 1628 1312 1618 1302 1616 1278 1624 1278 1630 1272;1360 1272 1364 1272 1366 1276 1386 1272 1390 1276 1390 1288 1384 1286 1384 1284 1374 1286 1366 1278 1360 1280 1358 1278;948 1274 944 1278 950 1284 952 1278;2014 1288 2018 1290 2018 1352 2016 1354 2012 1352 2012 1290;836 1308 830 1310 828 1314 820 1312 812 1318 812 1328 808 1330 806 1342 802 1344 802 1348 794 1356 794 1362 788 1370 786 1386 790 1386 790 1390 792 1390 794 1404 802 1412 806 1412 806 1416 800 1418 798 1424 802 1428 812 1430 820 1438 830 1436 832 1432 838 1432 840 1428 844 1428 848 1424 848 1420 852 1418 850 1412 856 1410 856 1408 874 1406 874 1408 882 1410 880 1416 886 1420 884 1432 876 1434 870 1440 872 1440 872 1444 880 1444 880 1442 888 1444 890 1462 894 1464 896 1474 900 1476 900 1480 896 1482 896 1494 900 1496 900 1504 902 1504 900 1516 902 1518 900 1520 890 1520 888 1526 894 1532 902 1532 904 1522 910 1518 912 1502 918 1500 920 1510 924 1510 924 1504 932 1496 938 1494 940 1486 932 1484 926 1496 920 1494 918 1488 916 1488 916 1484 918 1484 916 1474 920 1472 920 1466 912 1460 912 1448 918 1442 922 1442 922 1436 918 1434 916 1442 910 1442 912 1438 906 1432 908 1418 902 1416 902 1408 900 1408 900 1402 904 1400 904 1396 900 1396 896 1390 858 1386 850 1394 846 1392 844 1398 838 1404 832 1404 826 1398 822 1400 820 1370 822 1370 824 1364 830 1364 828 1346 830 1344 836 1346 836 1344 846 1340 846 1336 842 1334 846 1324 840 1322 840 1314 838 1314;1622 1316 1624 1318 1630 1316 1632 1322 1630 1324 1622 1322;1122 1322 1118 1324 1118 1338 1122 1338 1126 1342 1126 1346 1130 1346 1138 1352 1144 1350 1156 1338 1156 1330 1152 1326 1130 1328 1126 1322;172 1324 168 1328 160 1328 160 1330 146 1328 144 1330 144 1344 158 1342 158 1346 162 1346 162 1348 164 1346 174 1348 180 1340 186 1340 188 1330 180 1328 178 1324;1626 1332 1632 1334 1630 1340 1624 1338;1294 1358 1292 1358 1292 1372 1296 1372 1296 1358;716 1364 710 1366 708 1374 710 1376 724 1376 726 1368 722 1364;1242 1372 1234 1380 1236 1380 1236 1384 1246 1386 1246 1380 1244 1380;1648 1380 1654 1382 1654 1386 1652 1386 1654 1392 1656 1392 1654 1398 1648 1396 1648 1392 1644 1390;1178 1380 1172 1382 1168 1386 1168 1390 1162 1392 1160 1396 1146 1396 1142 1406 1138 1406 1138 1410 1136 1410 1136 1420 1140 1418 1140 1412 1150 1410 1154 1402 1162 1400 1164 1402 1162 1408 1166 1408 1176 1398 1176 1392 1184 1386 1184 1382;1106 1390 1104 1390 1104 1394 1106 1394 1104 1402 1108 1406 1114 1406 1122 1400 1122 1396 1112 1396;1272 1394 1270 1394 1270 1398 1276 1400 1276 1406 1282 1412 1286 1412 1288 1406 1278 1396;1098 1396 1092 1400 1094 1408 1100 1406;1156 1412 1154 1412 1154 1420 1158 1422 1160 1414;2012 1414 2018 1416 2018 1476 2016 1478 2012 1478;856 1416 854 1416 854 1422 862 1424 864 1420 860 1416;1174 1416 1166 1424 1166 1426 1172 1426 1172 1436 1170 1438 1160 1440 1158 1436 1154 1436 1156 1432 1152 1432 1148 1436 1150 1440 1156 1442 1156 1446 1172 1442 1188 1426 1186 1422 1176 1422;1058 1424 1052 1426 1050 1430 1052 1432 1060 1430 1062 1426 1058 1426;1252 1428 1248 1430 1248 1434 1252 1438 1256 1438 1258 1442 1264 1442 1264 1436 1258 1434;1220 1430 1212 1438 1204 1436 1200 1440 1190 1440 1190 1444 1206 1444 1206 1442 1234 1444 1236 1440 1234 1438 1224 1440 1222 1438 1224 1430;1058 1436 1054 1438 1054 1444 1064 1440 1062 1436;1424 1450 1428 1450 1430 1454 1438 1454 1440 1450 1448 1450 1450 1456 1442 1458 1438 1464 1430 1464 1422 1458;1216 1452 1206 1456 1204 1462 1196 1470 1198 1472 1206 1470 1212 1460 1216 1460 1216 1466 1220 1466 1224 1460 1230 1460 1230 1456 1222 1456 1222 1454;1086 1456 1072 1464 1076 1470 1080 1470 1080 1466 1084 1462 1092 1462 1096 1466 1102 1464 1102 1462 1092 1460 1092 1458;1158 1456 1150 1460 1152 1462 1150 1472 1156 1472 1158 1462 1170 1458 1170 1456;1490 1460 1496 1460 1500 1464 1498 1472 1490 1470 1490 1464 1488 1464;1052 1460 1050 1460 1052 1476 1056 1478 1060 1474 1062 1466 1060 1466 1060 1462;1164 1464 1160 1466 1162 1476 1166 1474 1166 1464;1450 1466 1456 1468 1456 1472 1454 1472 1456 1476 1448 1476;1584 1468 1590 1470 1588 1478 1580 1476;1080 1480 1074 1482 1074 1488 1086 1490 1086 1486;1164 1482 1162 1482 1162 1486 1158 1486 1158 1494 1156 1494 1158 1502 1162 1502 1162 1504 1172 1498 1172 1494 1164 1490 1168 1486 1168 1482;1146 1508 1142 1512 1150 1514 1150 1508;1158 1508 1152 1514 1158 1520 1160 1528 1166 1528 1166 1524 1164 1524 1166 1518 1160 1514;1080 1510 1076 1514 1076 1524 1084 1526 1084 1514;1204 1510 1196 1516 1188 1514 1188 1522 1204 1520 1206 1518;938 1512 932 1514 932 1520 940 1518;1094 1514 1092 1514 1092 1520 1094 1520 1092 1528 1094 1528 1094 1536 1098 1540 1100 1538 1100 1522 1096 1520 1096 1514;1032 1516 1026 1518 1026 1522 1022 1522 1020 1526 1016 1526 1012 1518 1002 1518 1002 1522 1012 1528 1012 1536 1008 1540 1000 1542 1000 1546 1004 1548 1004 1554 1000 1558 996 1558 996 1554 992 1550 994 1544 988 1542 988 1554 990 1554 990 1560 994 1564 1000 1564 1002 1568 1004 1566 1008 1566 1008 1568 1018 1568 1020 1566 1018 1562 1014 1562 1010 1558 1010 1544 1016 1544 1018 1536 1028 1536 1028 1538 1034 1536 1036 1524 1034 1524;1558 1516 1556 1516 1556 1522 1562 1524 1564 1518;1486 1518 1482 1522 1482 1530 1488 1534 1490 1520;1566 1530 1562 1532 1564 1538 1568 1538 1568 1530;1202 1534 1200 1534 1202 1554 1198 1556 1198 1564 1204 1566 1212 1574 1212 1566 1204 1560 1204 1554 1208 1552 1208 1544 1206 1544 1206 1536;1114 1536 1112 1536 1112 1548 1106 1554 1112 1556 1118 1562 1118 1578 1120 1580 1124 1578 1126 1572 1132 1572 1136 1562 1142 1562 1142 1564 1148 1564 1150 1568 1154 1568 1152 1562 1148 1562 1140 1556 1140 1546 1132 1546 1132 1544 1128 1544 1124 1540 1118 1540;2014 1538 2018 1540 2018 1602 2016 1604 2012 1602 2012 1540;1172 1540 1168 1542 1166 1548 1162 1548 1162 1554 1166 1554 1166 1558 1168 1558 1168 1554 1174 1554 1178 1558 1178 1562 1184 1562 1184 1548;1526 1540 1522 1542 1518 1552 1528 1550;894 1542 892 1542 890 1548 878 1550 878 1562 866 1564 864 1568 856 1568 854 1576 858 1576 860 1580 866 1580 868 1570 882 1566 880 1578 884 1578 894 1568 896 1570 896 1580 892 1584 892 1594 898 1594 900 1584 902 1584 902 1574 908 1570 908 1566 900 1568 892 1560 892 1554 896 1550 896 1542;1094 1542 1090 1544 1090 1550 1094 1550 1096 1554 1102 1554 1100 1550 1094 1548 1094 1544 1096 1544;1490 1542 1488 1542 1488 1548 1482 1554 1482 1558 1478 1556 1478 1560 1482 1564 1490 1564 1492 1556 1496 1554 1494 1548 1492 1548 1492 1542;918 1544 914 1548 910 1548 908 1552 910 1554 912 1552 922 1552 926 1546;1058 1544 1052 1548 1054 1556 1062 1554 1062 1550 1064 1550 1064 1546;1446 1546 1432 1558 1432 1566 1434 1566 1436 1574 1440 1572 1440 1568 1446 1568 1446 1564 1440 1560 1440 1554 1448 1550 1448 1546;936 1552 934 1552 934 1556 938 1556 940 1562 946 1568 946 1562 944 1562 942 1554;1052 1562 1050 1562 1052 1576 1042 1576 1040 1580 1034 1580 1032 1582 1034 1592 1036 1590 1044 1592 1044 1588 1054 1592 1056 1584 1060 1584 1062 1592 1068 1592 1072 1588 1074 1576 1068 1578 1066 1572 1056 1562;1032 1564 1030 1564 1030 1570 1036 1572 1036 1566;1164 1564 1162 1564 1162 1568 1164 1568 1162 1580 1168 1582 1168 1578 1170 1578 1168 1576 1168 1566;1272 1572 1268 1574 1270 1582 1278 1582 1282 1588 1286 1588 1290 1584 1298 1584 1302 1588 1308 1586 1308 1582 1302 1576 1294 1576 1290 1582 1286 1582 1286 1578 1282 1578 1278 1572;1356 1572 1352 1574 1352 1578 1356 1582 1360 1582 1362 1574;1088 1576 1082 1580 1084 1592 1078 1598 1074 1598 1070 1604 1066 1604 1058 1596 1058 1598 1052 1600 1052 1604 1054 1604 1052 1612 1046 1612 1046 1610 1038 1612 1040 1616 1044 1616 1048 1622 1052 1622 1056 1626 1056 1634 1060 1638 1066 1638 1066 1634 1068 1634 1066 1624 1070 1622 1070 1618 1080 1608 1092 1608 1096 1614 1100 1614 1100 1618 1102 1616 1104 1618 1122 1618 1122 1614 1124 1614 1124 1606 1120 1606 1118 1610 1106 1608 1104 1612 1100 1612 1100 1606 1088 1596 1088 1588 1092 1584 1092 1580;1182 1576 1180 1576 1178 1582 1174 1582 1172 1590 1164 1590 1166 1596 1172 1596 1172 1600 1166 1602 1164 1610 1172 1612 1180 1620 1180 1624 1184 1626 1182 1636 1190 1636 1192 1642 1196 1642 1200 1638 1200 1646 1204 1646 1204 1642 1208 1638 1206 1636 1208 1628 1212 1628 1216 1634 1220 1634 1218 1626 1222 1622 1228 1622 1226 1616 1224 1616 1224 1620 1218 1618 1220 1612 1232 1612 1244 1624 1250 1624 1252 1620 1258 1620 1262 1630 1270 1628 1264 1622 1264 1614 1260 1610 1254 1610 1254 1614 1250 1618 1244 1618 1242 1616 1242 1610 1244 1610 1242 1606 1222 1604 1218 1608 1210 1608 1206 1600 1200 1600 1196 1604 1198 1604 1198 1610 1204 1610 1210 1616 1210 1622 1208 1624 1188 1622 1190 1620 1188 1602 1194 1602 1194 1600 1192 1600 1192 1594 1184 1590 1184 1576;1240 1576 1234 1580 1234 1584 1240 1590 1252 1590 1252 1586 1248 1582 1244 1582;1332 1578 1330 1578 1328 1586 1336 1588 1338 1580;866 1582 862 1584 860 1592 852 1598 854 1626 858 1628 862 1624 864 1626 864 1636 874 1638 878 1642 878 1636 874 1634 874 1630 870 1630 868 1620 872 1616 886 1618 888 1628 890 1628 890 1634 888 1634 890 1644 882 1646 882 1656 890 1666 888 1668 888 1672 890 1672 888 1682 890 1684 900 1682 902 1688 904 1688 904 1710 896 1714 896 1720 890 1724 890 1728 916 1726 924 1718 930 1718 930 1720 938 1722 940 1726 946 1728 950 1738 954 1738 956 1742 964 1744 966 1748 972 1748 972 1750 978 1752 976 1762 980 1764 980 1772 978 1772 976 1782 986 1792 992 1794 992 1804 984 1810 984 1816 982 1816 988 1822 988 1830 984 1832 982 1848 974 1856 962 1858 960 1866 962 1868 974 1866 974 1868 982 1870 988 1876 990 1874 988 1868 986 1868 988 1850 994 1850 994 1852 1008 1850 1008 1852 1012 1852 1020 1860 1020 1868 1024 1870 1024 1878 1032 1884 1032 1890 1034 1890 1034 1894 1032 1894 1034 1904 1030 1904 1030 1908 1052 1924 1050 1938 1058 1940 1058 1950 1050 1956 1050 1962 1044 1968 1040 1968 1032 1974 1018 1972 1016 1976 1012 1976 1008 1980 1010 1986 1012 1986 1012 1998 1016 2002 1020 2002 1020 2000 1026 2000 1034 1990 1040 1990 1046 1984 1056 1984 1056 1986 1066 1984 1066 1982 1070 1982 1070 1978 1076 1972 1080 1972 1086 1980 1096 1980 1098 1984 1132 1988 1132 1990 1146 1996 1146 2000 1150 2002 1150 2008 1148 2008 1150 2012 1158 2010 1162 2014 1166 2032 1160 2038 1160 2046 1162 2048 1172 2048 1174 2042 1176 2042 1176 2018 1172 2016 1172 2010 1166 2004 1158 2002 1148 1992 1144 1992 1142 1988 1134 1986 1134 1984 1128 1984 1124 1980 1112 1980 1112 1978 1096 1976 1096 1974 1088 1972 1082 1966 1082 1962 1088 1958 1088 1954 1082 1950 1082 1946 1078 1946 1078 1942 1074 1942 1074 1938 1070 1938 1070 1934 1066 1934 1060 1928 1060 1914 1052 1912 1046 1906 1044 1898 1040 1896 1040 1888 1044 1886 1044 1880 1042 1880 1044 1872 1078 1870 1078 1872 1088 1872 1088 1874 1094 1874 1094 1876 1110 1876 1112 1872 1128 1872 1136 1878 1150 1878 1150 1876 1158 1874 1158 1870 1168 1866 1172 1858 1154 1860 1152 1864 1144 1864 1144 1866 1122 1864 1120 1868 1110 1868 1110 1870 1096 1872 1096 1870 1084 1868 1082 1864 1056 1862 1050 1856 1046 1856 1044 1852 1036 1852 1034 1848 1026 1848 1024 1846 1026 1840 1022 1838 1024 1828 1040 1830 1042 1826 1046 1826 1046 1820 1042 1816 1036 1816 1036 1818 1030 1820 1026 1812 1020 1812 1018 1808 1012 1808 1004 1800 1004 1784 1008 1780 1008 1762 1004 1758 1006 1758 1008 1746 1014 1744 1018 1738 1012 1736 1012 1734 1006 1734 1006 1742 1002 1746 996 1746 988 1738 980 1738 976 1734 976 1730 974 1730 974 1724 976 1724 974 1722 974 1712 968 1712 958 1700 940 1698 940 1708 936 1710 936 1708 930 1708 920 1698 920 1684 924 1682 928 1662 922 1656 918 1656 914 1650 910 1650 910 1646 906 1646 906 1642 902 1642 902 1638 898 1636 898 1632 894 1628 894 1622 900 1620 906 1628 908 1628 908 1622 902 1616 888 1616 882 1610 882 1604 874 1598 874 1588 878 1588 880 1582 876 1582 874 1586 868 1586;1012 1582 1010 1582 1012 1594 1018 1594 1020 1586 1016 1582;1358 1588 1354 1590 1356 1596 1360 1596 1364 1592 1362 1588;1144 1594 1142 1594 1142 1600 1148 1606 1150 1598 1146 1598;934 1598 932 1598 932 1618 936 1618 936 1612 940 1610 940 1606 944 1602 944 1598;1032 1604 1028 1606 1030 1612 1036 1610 1036 1606;1298 1612 1294 1614 1294 1618 1296 1616 1308 1616 1308 1622 1304 1626 1310 1626 1310 1628 1314 1628 1318 1622 1326 1622 1326 1618 1332 1618 1334 1624 1340 1622 1340 1616 1334 1614 1334 1612 1326 1612 1326 1614 1324 1612;1432 1612 1430 1612 1430 1620 1434 1624 1438 1624 1438 1620 1434 1618 1434 1612;1366 1616 1362 1618 1362 1622 1368 1624 1368 1628 1370 1628 1368 1636 1370 1638 1368 1640 1360 1638 1360 1644 1368 1650 1368 1658 1376 1660 1380 1656 1380 1630 1376 1626 1378 1620 1374 1616;1098 1622 1096 1624 1082 1624 1076 1632 1078 1638 1068 1640 1068 1644 1076 1646 1076 1660 1080 1664 1076 1668 1064 1668 1064 1674 1066 1674 1068 1682 1074 1682 1078 1672 1082 1670 1080 1666 1100 1662 1100 1664 1106 1666 1104 1668 1106 1676 1112 1678 1112 1682 1106 1684 1104 1688 1112 1690 1114 1686 1122 1684 1122 1676 1116 1674 1110 1666 1112 1664 1122 1664 1124 1658 1122 1656 1112 1656 1110 1648 1104 1650 1106 1652 1104 1660 1088 1654 1090 1648 1096 1648 1096 1650 1100 1648 1100 1636 1102 1634 1112 1638 1112 1628 1104 1628 1102 1622;908 1628 908 1632 912 1636 918 1636 918 1632;1146 1626 1144 1626 1144 1630 1150 1634 1150 1638 1144 1642 1144 1648 1150 1648 1150 1642 1158 1640 1160 1634 1152 1634 1150 1626;1458 1626 1456 1626 1454 1638 1460 1638 1460 1626;1090 1630 1094 1630 1096 1636 1088 1644 1084 1644 1082 1638;1338 1630 1332 1636 1322 1636 1320 1642 1322 1644 1324 1642 1328 1642 1328 1644 1342 1642 1342 1634;1546 1632 1552 1634 1552 1642 1558 1646 1556 1652 1550 1652 1548 1646 1540 1642;1022 1634 1018 1636 1018 1640 1026 1642 1026 1636;1404 1640 1396 1642 1394 1652 1400 1654 1406 1660 1408 1650 1406 1650 1406 1640;1242 1642 1236 1646 1236 1650 1242 1656 1246 1656 1248 1646;1306 1642 1300 1648 1310 1648 1310 1642;1428 1646 1426 1658 1438 1658 1440 1652;1270 1658 1266 1660 1266 1664 1270 1666 1268 1672 1272 1674 1276 1670 1274 1666 1278 1664 1278 1660;2012 1664 2018 1666 2018 1732 2016 1734 1978 1734 1974 1730 1976 1724 1980 1724 1980 1726 2010 1726 2012 1724;1288 1664 1282 1670 1284 1678 1290 1670;970 1666 964 1670 964 1678 970 1678 974 1674 974 1668;1044 1668 1040 1670 1042 1682 1048 1680 1048 1668;1404 1668 1400 1670 1400 1674 1406 1678 1406 1682 1412 1684 1414 1678 1420 1674 1420 1668 1414 1668 1414 1670;1432 1668 1428 1672 1434 1672 1434 1678 1432 1678 1432 1684 1424 1688 1424 1692 1432 1690 1438 1684 1440 1676 1442 1676 1440 1668;1462 1672 1454 1678 1454 1682 1460 1682 1460 1680 1464 1682 1466 1680 1466 1676;1096 1674 1092 1678 1092 1684 1098 1686 1100 1684 1100 1674;1242 1676 1232 1686 1232 1690 1236 1694 1236 1700 1240 1696 1248 1694 1248 1686 1244 1684;1268 1676 1264 1678 1262 1686 1258 1688 1260 1692 1268 1692 1268 1680 1270 1680 1270 1676;1126 1692 1122 1694 1122 1700 1120 1700 1122 1706 1130 1706 1130 1702 1132 1702 1132 1696;1286 1696 1280 1698 1276 1702 1276 1706 1278 1708 1286 1708 1286 1706 1298 1708 1298 1704 1294 1704 1294 1702 1290 1704 1290 1700;1180 1700 1176 1702 1180 1708 1184 1708 1188 1712 1196 1712 1198 1716 1202 1716 1204 1712 1210 1712 1210 1710 1220 1710 1220 1704 1194 1706 1194 1704 1188 1704 1186 1700;1054 1702 1052 1702 1052 1706 1054 1706 1056 1714 1062 1718 1064 1712 1062 1712 1060 1704;1110 1702 1108 1702 1108 1716 1114 1716 1118 1712 1118 1704;1338 1704 1334 1706 1338 1712 1348 1712 1346 1704;1380 1704 1374 1708 1374 1712 1388 1718 1388 1714 1394 1712 1394 1708 1390 1704;1132 1708 1130 1708 1130 1720 1134 1724 1138 1722 1140 1714 1154 1712 1154 1708 1142 1708 1142 1710;996 1712 990 1716 990 1724 992 1726 1008 1726 1010 1724 1010 1712 1008 1714;1238 1718 1232 1720 1230 1726 1240 1726 1242 1718;1852 1726 1916 1726 1918 1730 1914 1734 1852 1734 1852 1730 1850 1730;916 1730 914 1730 914 1734 896 1734 892 1738 892 1752 888 1756 878 1754 880 1748 876 1744 874 1734 864 1734 854 1742 854 1746 850 1750 848 1748 840 1750 846 1758 848 1756 858 1758 858 1760 878 1758 878 1760 884 1760 888 1764 890 1780 888 1780 888 1796 886 1796 888 1806 884 1810 884 1820 886 1820 884 1846 888 1848 886 1854 890 1854 890 1858 894 1858 898 1864 906 1862 916 1848 924 1848 928 1854 932 1854 938 1848 944 1848 944 1844 948 1840 948 1836 942 1830 942 1826 946 1824 944 1812 930 1806 930 1802 934 1800 934 1794 928 1786 938 1788 940 1786 940 1776 938 1776 938 1772 934 1770 934 1766 930 1762 924 1762 916 1768 912 1766 912 1740 914 1740 914 1736 920 1734;1070 1730 1064 1734 1068 1740 1084 1742 1084 1746 1090 1752 1098 1752 1098 1748 1092 1746 1092 1740 1084 1738 1084 1734 1074 1734;1224 1732 1222 1732 1222 1736 1226 1740 1232 1740 1234 1744 1244 1744 1244 1746 1274 1744 1282 1738 1280 1734 1252 1736 1252 1734 1226 1734;1140 1734 1136 1738 1142 1742 1144 1736;1162 1734 1160 1734 1160 1740 1170 1744 1170 1740;1490 1734 1486 1736 1486 1748 1488 1748 1488 1754 1498 1764 1496 1782 1502 1784 1506 1780 1506 1772 1504 1772 1504 1762 1498 1758 1498 1750 1500 1750 1500 1744 1502 1744 1504 1738 1500 1734;928 1744 924 1746 926 1756 930 1756 932 1748 934 1748 934 1744;1216 1760 1212 1762 1216 1768 1222 1768 1226 1764 1226 1760;962 1762 958 1764 958 1770 962 1772 964 1780 970 1782 968 1766;1044 1764 1038 1766 1038 1772 1044 1772 1044 1774 1048 1774 1056 1780 1056 1800 1050 1808 1052 1812 1056 1812 1064 1806 1062 1796 1060 1796 1062 1776 1054 1770 1054 1766;1132 1768 1130 1768 1130 1772 1138 1772 1142 1776 1148 1774 1144 1768;1108 1992 1102 1994 1102 1996 1098 1994 1096 1998 1098 2000 1118 2000 1118 1994;1052 1996 1044 1998 1044 2000 1038 2000 1034 2004 1034 2018 1036 2020 1042 2018 1042 2014 1046 2014 1046 2010 1050 2010 1060 2000 1060 1996;1132 2000 1126 2006 1130 2008 1130 2016 1138 2016 1142 2012 1142 2004 1138 2000";
      // ---- end of water

      public var mapSource:String = "not set up";  // which map picture loaded (read by Papyrus)
      public var iconSource:String = "loading";    // whether the Pip-Boy's markers loaded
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
      private function LoadPicture() : void
      {
         var why:String = "";
         try
         {
            var cls:Class = getDefinitionByName("DPLCWarMapImage") as Class;
            this.mapBmp = new cls(0, 0) as BitmapData;
            why = this.mapBmp == null ? "not a bitmap" : "width " + this.mapBmp.width;
         }
         catch (err:Error)
         {
            this.mapBmp = null;
            why = err.message;
         }
         if (this.mapBmp != null && this.mapBmp.width >= 16)
         {
            this.mapSource = "embedded " + this.mapBmp.width + "x" + this.mapBmp.height;
            this.mapDirty = true;
            return;
         }
         this.mapBmp = null;
         var url:String = "DPLC/WorldMap.dds";
         this.mapSource = "embedded failed (" + why + "), loading " + url;
         this.mapLoader = new Loader();
         var me:Workshop_CaravanMenu = this;
         this.mapLoader.contentLoaderInfo.addEventListener(Event.COMPLETE, function(e:Event):void {
            var pic:Bitmap = me.mapLoader.content as Bitmap;
            if (pic != null && pic.bitmapData != null && pic.bitmapData.width >= 16)
            {
               me.mapBmp = pic.bitmapData;
               me.mapSource = url;
               me.mapDirty = true;
            }
            else
            {
               me.mapSource = url + " (no bitmap)";
            }
         });
         this.mapLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, function(e:Event):void { me.mapSource = "none"; });
         try
         {
            this.mapLoader.load(new URLRequest(url), new LoaderContext(false, ApplicationDomain.currentDomain));
         }
         catch (err2:Error)
         {
            this.mapSource = "none";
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
         // the picture
         var g:Graphics = this.mapBase.graphics;
         g.clear();
         if (m != null)
         {
            var x0:Number = Math.max(0, this.offX);
            var y0:Number = Math.max(0, this.offY);
            var x1:Number = Math.min(MAP_W, this.offX + TEX * s);
            var y1:Number = Math.min(MAP_H, this.offY + TEX * s);
            if (x1 > x0 && y1 > y0)
            {
               FillPaths(g, [[x0, y0, x1, y0, x1, y1, x0, y1]], 0, 1, this.mapBmp, m);
            }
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
         FillPaths(g, wet, 0x101010, 1, this.mapBmp, m);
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
            this.AddLabel(0, i, Number(z[2]), Number(z[3]), name, this.selected == "0:" + i);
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

      private function AddLabel(param1:int, param2:int, param3:Number, param4:Number, param5:String, param6:Boolean) : void
      {
         var t:TextField = this.MakeText(0, 0, 220, 22, false, 13);
         GlobalFunc.SetText(t, param5, false);
         t.alpha = param6 ? 1 : 0.85;
         var holder:Sprite = new Sprite();
         t.x = -110;
         t.y = -9;
         var fmt:TextFormat = t.defaultTextFormat;
         fmt.align = "center";
         t.defaultTextFormat = fmt;
         t.setTextFormat(fmt);
         holder.addChild(t);
         holder.mouseChildren = false;
         holder.mouseEnabled = false;
         this.mapIcons.addChild(holder);
         var at:Point = this.W2T(param3, param4);
         this.marks.push({"layer": param1, "index": param2, "tx": at.x, "ty": at.y, "clip": holder, "label": true});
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

      // Markers follow the map and hide outside it; sector names show once zoomed in
      // enough (or picked).
      private function PlaceMarks() : void
      {
         var k:int = 0;
         var showNames:Boolean = this.mapScale >= 0.75;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            var clip:Sprite = m.clip as Sprite;
            clip.x = this.offX + m.tx * this.mapScale;
            clip.y = this.offY + m.ty * this.mapScale;
            var inside:Boolean = clip.x >= 6 && clip.y >= 6 && clip.x <= MAP_W - 6 && clip.y <= MAP_H - 6;
            if (m.label)
            {
               inside = inside && (showNames || this.selected == m.layer + ":" + m.index);
            }
            clip.visible = inside;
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