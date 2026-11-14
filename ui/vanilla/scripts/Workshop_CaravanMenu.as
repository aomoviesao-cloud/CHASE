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
      //                 buttons, playerX, playerY, selected)
      //     the arrays are DPLC:Plugin.MapData's lines; selected = "layer:index" or ""
      //   root1.MapZoom(steps), root1.MapCentre()
      //   clicks: f4se.SendExternalEvent("DPLC_Menu", 10 + layer, index)
      //     layers: 0 sectors, 1 settlements, 2 battles, 3 on the road, 4 posts
      // The map is the Pip-Boy's own (Textures/Interface/Pip-Boy/WorldMap_d.dds, 2048
      // square). The Commonwealth's map covers cells -33..28 west to east and 25..-36
      // north to south (WRLD 0x3C MNAM), 62 cells of 4096 units each way, inside the
      // same gutters the Pip-Boy uses (WorldMapHolder). Its markers come from the
      // Pip-Boy's map page, loaded as the Pip-Boy loads it.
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

      public var mapSource:String = "";   // which map image loaded (read by Papyrus)
      public var iconSource:String = "";  // whether the Pip-Boy's markers loaded
      private var mapMode:Boolean = false;
      private var mapView:Sprite;     // the masked viewport
      private var mapWorld:Sprite;    // texture space, scaled and moved
      private var mapImage:Sprite;
      private var mapShapes:Sprite;   // sectors, roads to targets, the front
      private var mapIcons:Sprite;    // markers and labels, never scaled
      private var mapTip:TextField;
      private var mapCross:Shape;
      private var mapScale:Number = 0.55;  // opens round the player; MAP_W / TEX shows it all
      private var mapReady:Boolean = false;
      private var mapTries:Array = ["img://WorldMap", "DPLC/WorldMap.dds", "img://Textures/Interface/Pip-Boy/WorldMap_d.dds"];
      private var mapLoader:Loader;
      private var iconDomain:ApplicationDomain;
      private var iconLoader:Loader;
      private var layers:Array = [[], [], [], [], []];  // parsed MapData lines
      private var marks:Array = [];                       // {layer, index, tx, ty, clip}
      private var selected:String = "";
      private var playerX:Number = 0;
      private var playerY:Number = 0;
      private var dragFrom:Point;
      private var dragged:Boolean = false;
      private var pulse:Array = [];

      private function MapSetup() : void
      {
         this.mapView = new Sprite();
         this.mapView.x = MAP_X;
         this.mapView.y = MAP_Y;
         var back:Shape = new Shape();
         back.graphics.beginFill(0, 0.85);
         back.graphics.drawRect(0, 0, MAP_W, MAP_H);
         back.graphics.endFill();
         this.mapView.addChild(back);
         this.mapWorld = new Sprite();
         this.mapImage = new Sprite();
         this.mapShapes = new Sprite();
         this.mapWorld.addChild(this.mapImage);
         this.mapWorld.addChild(this.mapShapes);
         this.mapView.addChild(this.mapWorld);
         this.mapIcons = new Sprite();
         this.mapView.addChild(this.mapIcons);
         this.mapCross = new Shape();
         this.mapCross.graphics.lineStyle(1, 0xFFFFFF, 0.8);
         this.mapCross.graphics.moveTo(MAP_W / 2 - 10, MAP_H / 2);
         this.mapCross.graphics.lineTo(MAP_W / 2 + 10, MAP_H / 2);
         this.mapCross.graphics.moveTo(MAP_W / 2, MAP_H / 2 - 10);
         this.mapCross.graphics.lineTo(MAP_W / 2, MAP_H / 2 + 10);
         this.mapCross.visible = false;
         this.mapView.addChild(this.mapCross);
         this.mapTip = this.MakeText(0, 0, 300, 26, false, 16);
         this.mapTip.visible = false;
         this.mapView.addChild(this.mapTip);
         var mask:Shape = new Shape();
         mask.graphics.beginFill(0xFFFFFF);
         mask.graphics.drawRect(0, 0, MAP_W, MAP_H);
         mask.graphics.endFill();
         mask.x = MAP_X;
         mask.y = MAP_Y;
         this.addChild(mask);
         this.mapView.mask = mask;
         this.mapView.visible = false;
         this.addChild(this.mapView);
         var me:Workshop_CaravanMenu = this;
         this.mapView.addEventListener(MouseEvent.MOUSE_DOWN, function(e:MouseEvent):void { me.dragFrom = new Point(e.stageX, e.stageY); me.dragged = false; });
         this.mapView.addEventListener(MouseEvent.MOUSE_MOVE, function(e:MouseEvent):void { me.OnMapDrag(e); });
         this.mapView.addEventListener(MouseEvent.MOUSE_UP, function(e:MouseEvent):void { me.OnMapUp(e); });
         this.mapView.addEventListener(MouseEvent.ROLL_OUT, function(e:MouseEvent):void { me.dragFrom = null; me.mapTip.visible = false; });
         this.mapView.addEventListener(MouseEvent.MOUSE_WHEEL, function(e:MouseEvent):void { me.ZoomAt(e.delta > 0 ? 1.25 : 0.8, e.localX, e.localY); });
         this.addEventListener(Event.ENTER_FRAME, this.OnPulse);
         this.LoadNextMap();
         this.LoadIcons();
      }

      private function LoadNextMap() : void
      {
         if (this.mapTries.length == 0)
         {
            this.mapSource = "none";
            return;
         }
         var url:String = String(this.mapTries.shift());
         this.mapLoader = new Loader();
         var me:Workshop_CaravanMenu = this;
         this.mapLoader.contentLoaderInfo.addEventListener(Event.COMPLETE, function(e:Event):void {
            var content:DisplayObject = me.mapLoader.content;
            if (content == null || content.width < 16)
            {
               me.LoadNextMap();
               return;
            }
            content.width = TEX;
            content.height = TEX;
            me.mapImage.addChild(content);
            me.mapSource = url;
            me.mapReady = true;
         });
         this.mapLoader.contentLoaderInfo.addEventListener(IOErrorEvent.IO_ERROR, function(e:Event):void { me.LoadNextMap(); });
         try
         {
            this.mapLoader.load(new URLRequest(url), new LoaderContext(false, ApplicationDomain.currentDomain));
         }
         catch (err:Error)
         {
            this.LoadNextMap();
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

      public function ShowMap(param1:String, param2:String, param3:Array, param4:Array, param5:Array, param6:Array, param7:Array, param8:Array, param9:Number, param10:Number, param11:String) : void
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
         this.selected = param11 == null ? "" : param11;
         if (first)
         {
            this.MapCentre();
         }
         this.DrawShapes();
         this.DrawMarks();
         this.DrawFrames();
         this.SetButtons(param8);
      }

      private function W2T(param1:Number, param2:Number) : Point
      {
         var nx:Number = (param1 - NW_X) / WORLD_W;
         var ny:Number = (NW_Y - param2) / WORLD_W;
         return new Point(TEX * (GUT_L + nx * (1 - GUT_L - GUT_R)), TEX * (GUT_T + ny * (1 - GUT_T - GUT_B)));
      }

      private function Units() : Number  // texture pixels per world unit
      {
         return TEX * (1 - GUT_L - GUT_R) / WORLD_W;
      }

      // Sectors as rings (ours filled, the enemy's outlined, no man's land dashed, the
      // front thicker, under attack or fighting with an outer ring that pulses), lines
      // from armies and convoys to where they go, the front between our sectors and
      // the enemy's next to them.
      private function DrawShapes() : void
      {
         while (this.mapShapes.numChildren > 0)
         {
            this.mapShapes.removeChildAt(0);
         }
         this.pulse = [];
         var g:* = this.mapShapes.graphics;
         g.clear();
         var u:Number = this.Units();
         var zones:Array = this.layers[0];
         var i:int = 0;
         while (i < zones.length)
         {
            var z:Array = zones[i];
            var c:Point = this.W2T(Number(z[2]), Number(z[3]));
            var r:Number = Number(z[4]) * u;
            var flags:int = int(z[6]);
            var sel:Boolean = this.selected == "0:" + i;
            if (flags & 1)
            {
               g.lineStyle((flags & 8) ? 3 : 2, 0xFFFFFF, 1, false, "none");
               g.beginFill(0xFFFFFF, 0.22);
               g.drawCircle(c.x, c.y, r);
               g.endFill();
            }
            else if (flags & 2)
            {
               g.lineStyle(1.5, 0xFFFFFF, 0.8, false, "none");
               this.Dashed(g, c.x, c.y, r, 24);
            }
            else
            {
               g.lineStyle((flags & 8) ? 2.5 : 1.5, 0xFFFFFF, 0.85, false, "none");
               g.beginFill(0xFFFFFF, 0.06);
               g.drawCircle(c.x, c.y, r);
               g.endFill();
            }
            if (sel)
            {
               g.lineStyle(3, 0xFFFFFF, 1, false, "none");
               g.drawCircle(c.x, c.y, r + 6 / this.mapScale);
            }
            if (flags & (4 | 64))
            {
               var ring:Shape = new Shape();
               ring.graphics.lineStyle(3, 0xFFFFFF, 1, false, "none");
               ring.graphics.drawCircle(0, 0, r * 1.15);
               ring.x = c.x;
               ring.y = c.y;
               this.mapShapes.addChild(ring);
               this.pulse.push(ring);
            }
            i++;
         }
         // the front: each frontline sector of ours to the enemy sectors close to it
         g.lineStyle(3, 0xFFFFFF, 0.9, false, "none");
         i = 0;
         while (i < zones.length)
         {
            var a:Array = zones[i];
            if ((int(a[6]) & 9) == 9)
            {
               var j:int = 0;
               while (j < zones.length)
               {
                  var b:Array = zones[j];
                  if (!(int(b[6]) & 3))
                  {
                     var dx:Number = Number(b[2]) - Number(a[2]);
                     var dy:Number = Number(b[3]) - Number(a[3]);
                     var d:Number = Math.sqrt(dx * dx + dy * dy);
                     var gap:Number = d - Number(a[4]) - Number(b[4]);
                     if (gap < 9000 && d > 1)
                     {
                        // a short dashed bar across the gap, at right angles to it
                        var mx:Number = Number(a[2]) + dx * (Number(a[4]) + Math.max(0, gap) / 2) / d;
                        var my:Number = Number(a[3]) + dy * (Number(a[4]) + Math.max(0, gap) / 2) / d;
                        var p1:Point = this.W2T(mx - dy / d * 2600, my + dx / d * 2600);
                        var p2:Point = this.W2T(mx + dy / d * 2600, my - dx / d * 2600);
                        this.DashedLine(g, p1.x, p1.y, p2.x, p2.y, 6);
                     }
                  }
                  j++;
               }
            }
            i++;
         }
         // armies and convoys: a dashed line to where they go, a small ring there
         var road:Array = this.layers[3];
         i = 0;
         while (i < road.length)
         {
            var m:Array = road[i];
            var from:Point = this.W2T(Number(m[1]), Number(m[2]));
            var to:Point = this.W2T(Number(m[3]), Number(m[4]));
            g.lineStyle(int(m[6]) == 1 ? 2 : 1, 0xFFFFFF, int(m[6]) == 1 ? 0.9 : 0.5, false, "none");
            this.DashedLine(g, from.x, from.y, to.x, to.y, int(m[6]) == 1 ? 8 : 14);
            g.drawCircle(to.x, to.y, 3 / this.mapScale);
            i++;
         }
      }

      private function Dashed(param1:*, param2:Number, param3:Number, param4:Number, param5:int) : void
      {
         var k:int = 0;
         while (k < param5)
         {
            var a0:Number = k / param5 * Math.PI * 2;
            var a1:Number = (k + 0.5) / param5 * Math.PI * 2;
            param1.moveTo(param2 + Math.cos(a0) * param4, param3 + Math.sin(a0) * param4);
            var s:int = 1;
            while (s <= 4)
            {
               var a:Number = a0 + (a1 - a0) * s / 4;
               param1.lineTo(param2 + Math.cos(a) * param4, param3 + Math.sin(a) * param4);
               s++;
            }
            k++;
         }
      }

      private function DashedLine(param1:*, param2:Number, param3:Number, param4:Number, param5:Number, param6:Number) : void
      {
         var dx:Number = param4 - param2;
         var dy:Number = param5 - param3;
         var len:Number = Math.sqrt(dx * dx + dy * dy);
         if (len < 0.5)
         {
            return;
         }
         var step:Number = param6 / this.mapScale;
         var t:Number = 0;
         while (t < len)
         {
            var t2:Number = Math.min(len, t + step * 0.6);
            param1.moveTo(param2 + dx * t / len, param3 + dy * t / len);
            param1.lineTo(param2 + dx * t2 / len, param3 + dy * t2 / len);
            t += step;
         }
      }

      // The game's markers (or plain shapes if the Pip-Boy's page did not load), names
      // over the sectors when close enough, and you.
      private function DrawMarks() : void
      {
         while (this.mapIcons.numChildren > 0)
         {
            this.mapIcons.removeChildAt(0);
         }
         this.marks = [];
         var zones:Array = this.layers[0];
         var i:int = 0;
         while (i < zones.length)
         {
            var z:Array = zones[i];
            var name:String = String(z[1]).toUpperCase();
            if ((int(z[6]) & 1) && Number(z[7]) >= 1)
            {
               name += "  (" + Math.round(Number(z[7])) + ")";
            }
            this.AddLabel(0, i, Number(z[2]), Number(z[3]), name, this.selected == "0:" + i);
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
         t.alpha = param6 ? 1 : 0.8;
         var holder:Sprite = new Sprite();
         t.x = -110;
         t.y = -9;
         var fmt:TextFormat = t.defaultTextFormat;
         fmt.align = "center";
         t.defaultTextFormat = fmt;
         t.setTextFormat(fmt);
         holder.addChild(t);
         holder.mouseChildren = false;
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
         if (icon == null)  // a plain shape: a cross for a battle, else a diamond
         {
            var sh:Shape = new Shape();
            sh.graphics.lineStyle(param1 == 2 ? 3 : 2, 0xFFFFFF, 1);
            if (param1 == 2)
            {
               sh.graphics.moveTo(-8, -8);
               sh.graphics.lineTo(8, 8);
               sh.graphics.moveTo(8, -8);
               sh.graphics.lineTo(-8, 8);
            }
            else
            {
               sh.graphics.beginFill(0xFFFFFF, param1 == -1 ? 1 : 0.4);
               sh.graphics.moveTo(0, -7);
               sh.graphics.lineTo(7, 0);
               sh.graphics.lineTo(0, 7);
               sh.graphics.lineTo(-7, 0);
               sh.graphics.lineTo(0, -7);
               sh.graphics.endFill();
            }
            icon = sh;
         }
         clip.addChild(icon);
         if (param8)  // under attack, a battle: a ring that pulses
         {
            var ring:Shape = new Shape();
            ring.graphics.lineStyle(2, 0xFFFFFF, 1);
            ring.graphics.drawCircle(0, 0, 16);
            clip.addChild(ring);
            this.pulse.push(ring);
         }
         if (this.selected == param1 + ":" + param2)
         {
            var box:Shape = new Shape();
            box.graphics.lineStyle(2, 0xFFFFFF, 1);
            box.graphics.drawRect(-15, -15, 30, 30);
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
         this.mapTip.x = param2.x + 14;
         this.mapTip.y = param2.y - 26;
         this.mapTip.visible = true;
      }

      // Markers follow the map; sector names show once zoomed in enough (or picked).
      private function PlaceMarks() : void
      {
         var k:int = 0;
         var showNames:Boolean = this.mapScale >= 0.75;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            var clip:Sprite = m.clip as Sprite;
            clip.x = this.mapWorld.x + m.tx * this.mapScale;
            clip.y = this.mapWorld.y + m.ty * this.mapScale;
            if (m.label)
            {
               clip.visible = showNames || this.selected == m.layer + ":" + m.index;
            }
            k++;
         }
      }

      private function ApplyView() : void
      {
         this.mapWorld.scaleX = this.mapWorld.scaleY = this.mapScale;
         var w:Number = TEX * this.mapScale;  // the map always fills the view
         this.mapWorld.x = Math.min(0, Math.max(MAP_W - w, this.mapWorld.x));
         this.mapWorld.y = Math.min(0, Math.max(MAP_H - w, this.mapWorld.y));
         this.PlaceMarks();
      }

      private function ZoomAt(param1:Number, param2:Number, param3:Number) : void
      {
         var before:Number = this.mapScale;
         this.mapScale = Math.min(2.5, Math.max(MAP_W / TEX, this.mapScale * param1));
         var f:Number = this.mapScale / before;
         this.mapWorld.x = param2 - (param2 - this.mapWorld.x) * f;
         this.mapWorld.y = param3 - (param3 - this.mapWorld.y) * f;
         var redraw:Boolean = Math.abs(f - 1) > 0.001;
         this.ApplyView();
         if (redraw)
         {
            this.DrawShapes();  // dashes and rings keep their size on screen
         }
      }

      public function MapZoom(param1:Number) : void
      {
         this.ZoomAt(param1 > 0 ? 1.4 : 1 / 1.4, MAP_W / 2, MAP_H / 2);
      }

      public function MapCentre() : void
      {
         var at:Point = this.W2T(this.playerX, this.playerY);
         this.mapWorld.x = MAP_W / 2 - at.x * this.mapScale;
         this.mapWorld.y = MAP_H / 2 - at.y * this.mapScale;
         this.ApplyView();
      }

      private function MapPan(param1:Number, param2:Number) : void
      {
         this.mapWorld.x += param1;
         this.mapWorld.y += param2;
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

      // A click on the map (not on a marker): the sector under it.
      private function OnMapUp(param1:MouseEvent) : void
      {
         var was:Boolean = this.dragged;
         this.dragFrom = null;
         if (was)
         {
            return;
         }
         var p:Point = this.mapView.globalToLocal(new Point(param1.stageX, param1.stageY));
         this.PickAt(p.x, p.y);
      }

      private function PickAt(param1:Number, param2:Number) : void
      {
         var tx:Number = (param1 - this.mapWorld.x) / this.mapScale;
         var ty:Number = (param2 - this.mapWorld.y) / this.mapScale;
         var best:int = -1;
         var bestD:Number = 1e9;
         var zones:Array = this.layers[0];
         var u:Number = this.Units();
         var i:int = 0;
         while (i < zones.length)
         {
            var c:Point = this.W2T(Number(zones[i][2]), Number(zones[i][3]));
            var d:Number = Math.sqrt((c.x - tx) * (c.x - tx) + (c.y - ty) * (c.y - ty));
            if (d <= Number(zones[i][4]) * u && d < bestD)
            {
               best = i;
               bestD = d;
            }
            i++;
         }
         // a marker close to the point wins over the ring around it
         var k:int = 0;
         var pick:Object = null;
         var near:Number = 18;
         while (k < this.marks.length)
         {
            var m:Object = this.marks[k];
            if (!m.label && m.layer >= 0)
            {
               var mx:Number = this.mapWorld.x + m.tx * this.mapScale - param1;
               var my:Number = this.mapWorld.y + m.ty * this.mapScale - param2;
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
         }
         else if (best >= 0)
         {
            this.Send(10, best);
         }
      }

      private function OnPulse(param1:Event) : void
      {
         if (!this.mapMode || this.pulse.length == 0)
         {
            return;
         }
         var a:Number = 0.35 + 0.65 * Math.abs(Math.sin(getTimer() / 350));
         var k:int = 0;
         while (k < this.pulse.length)
         {
            (this.pulse[k] as Shape).alpha = a;
            k++;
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