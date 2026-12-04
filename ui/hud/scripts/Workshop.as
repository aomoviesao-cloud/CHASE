package
{
   import flash.display.DisplayObject;
   import flash.display.DisplayObjectContainer;
   import flash.display.MovieClip;
   import flash.display.Shape;
   import flash.display.Stage;
   import flash.events.Event;
   import flash.geom.ColorTransform;
   import flash.geom.Point;
   import flash.geom.Rectangle;
   import flash.text.TextField;
   import scaleform.gfx.Extensions;

   // HUD status widget for a held place that is being restored, shown at the top of
   // the screen. It is the game's own Workshop.swf: this class takes the place of the
   // workshop menu's class on its root sprite (WorkshopBase_mc), whose timeline now
   // holds only the resource bar's pieces (ui/hud/layout.xml): the bar plates, the
   // resource icon, the beds icon, the bar's label / value text fields and the bar
   // brackets. None of the workshop menu's code runs and the widget never takes input.
   //
   // Called from Papyrus with UI.Invoke on <destVar>.WorkshopBase_mc.<function>
   // (or <destVar>.<function>: the same functions are put on the loaded root).
   public class Workshop extends MovieClip
   {

      public var TitleBg_mc:MovieClip;
      public var Row0Bg_mc:MovieClip;
      public var Row1Bg_mc:MovieClip;
      public var Row2Bg_mc:MovieClip;
      public var Row3Bg_mc:MovieClip;
      public var Row4Bg_mc:MovieClip;
      public var Row5Bg_mc:MovieClip;
      public var MatBg_mc:MovieClip;
      public var Title_tf:TextField;
      public var Row0Icon_mc:MovieClip;
      public var Row0Bed_mc:MovieClip;
      public var Row0Label_tf:TextField;
      public var Row0Value_tf:TextField;
      public var Row1Icon_mc:MovieClip;
      public var Row1Bed_mc:MovieClip;
      public var Row1Label_tf:TextField;
      public var Row1Value_tf:TextField;
      public var Row2Icon_mc:MovieClip;
      public var Row2Bed_mc:MovieClip;
      public var Row2Label_tf:TextField;
      public var Row2Value_tf:TextField;
      public var Row3Icon_mc:MovieClip;
      public var Row3Bed_mc:MovieClip;
      public var Row3Label_tf:TextField;
      public var Row3Value_tf:TextField;
      public var Row4Icon_mc:MovieClip;
      public var Row4Bed_mc:MovieClip;
      public var Row4Label_tf:TextField;
      public var Row4Value_tf:TextField;
      public var Row5Icon_mc:MovieClip;
      public var Row5Bed_mc:MovieClip;
      public var Row5Label_tf:TextField;
      public var Row5Value_tf:TextField;
      public var Materials_tf:TextField;
      public var BracketL_mc:MovieClip;
      public var BracketR_mc:MovieClip;

      // Read from Papyrus with UI.Get: the widget is there (the HUD keeps it until the
      // HUD menu itself is rebuilt), what it shows, how wide the bar is.
      public var alive:Boolean = true;
      public var version:int = 1;
      public var shown:Boolean = false;
      public var rowsShown:int = 0;
      public var barWidth:Number = 0;
      public var hudFound:Boolean = false;

      private static const ROWS:int = 6;
      // Sizes taken from Workshop.swf (pixels of its 1280 x 720 stage).
      private static const BG_W:Number = 162.6;       // shape 39: one bar plate
      private static const BAR_H:Number = 28.5;       // shape 79: bracket height
      private static const BRACKET_TOP:Number = 0.25; // shape 79 starts 0.25 px above its origin
      private static const BRACKET_L:Number = 0.3;    // its left piece: -0.3 .. 5.7
      private static const BRACKET_R:Number = 1221.65; // its right piece: 1215.75 .. 1221.65
      private static const BG_Y:Number = 2.15;        // plates under the brackets' top, as in the menu
      private static const TEXT_Y:Number = 4.2;       // label / value fields
      private static const MID_Y:Number = 14.4;       // icons centred on the plate
      private static const INSET:Number = 2;          // first / last plate inside the brackets
      private static const GAP:Number = 4.8;          // between plates, as in the menu
      private static const PAD:Number = 10;           // inside a plate, as in the menu
      private static const ICON_GAP:Number = 6;
      private static const VALUE_GAP:Number = 8;
      private static const ICON_SCALE:Number = 0.63;  // the bar's icons are the card's at 0.63
      private static const BED_SCALE:Number = 0.647;
      private static const MAT_SCALE:Number = 0.85;
      private static const GUTTER:Number = 2;         // a text field's own inner margin
      private static const ICONS:Array = ["Water", "Power", "People", "Food", "Safety", "Happy", "PowerCentered", "Beds"];

      private var rowBg:Array;
      private var rowIcon:Array;
      private var rowBed:Array;
      private var rowLabel:Array;
      private var rowValue:Array;
      private var maskL:Shape;
      private var maskR:Shape;
      private var wanted:Boolean = false;
      private var listening:Boolean = false;
      private var followHud:Boolean = true;
      private var topOffset:Number = 0;
      private var backing:Number = 0.45;
      private var matText:String = "";
      private var frames:int = 0;
      private var compass:DisplayObject = null;
      private var compassLooked:Boolean = false;

      public function Workshop()
      {
         super();
         this.mouseEnabled = false;
         this.mouseChildren = false;
         this.tabEnabled = false;
         this.tabChildren = false;
         this.rowBg = [this.Row0Bg_mc, this.Row1Bg_mc, this.Row2Bg_mc, this.Row3Bg_mc, this.Row4Bg_mc, this.Row5Bg_mc];
         this.rowIcon = [this.Row0Icon_mc, this.Row1Icon_mc, this.Row2Icon_mc, this.Row3Icon_mc, this.Row4Icon_mc, this.Row5Icon_mc];
         this.rowBed = [this.Row0Bed_mc, this.Row1Bed_mc, this.Row2Bed_mc, this.Row3Bed_mc, this.Row4Bed_mc, this.Row5Bed_mc];
         this.rowLabel = [this.Row0Label_tf, this.Row1Label_tf, this.Row2Label_tf, this.Row3Label_tf, this.Row4Label_tf, this.Row5Label_tf];
         this.rowValue = [this.Row0Value_tf, this.Row1Value_tf, this.Row2Value_tf, this.Row3Value_tf, this.Row4Value_tf, this.Row5Value_tf];
         var i:int = 0;
         while (i < ROWS)
         {
            var icon:MovieClip = this.rowIcon[i] as MovieClip;
            icon.gotoAndStop(1);  // the icon's timeline would play through its frames
            this.HideCount(icon);
            this.Prepare(this.rowLabel[i] as TextField);
            this.Prepare(this.rowValue[i] as TextField);
            i++;
         }
         this.Prepare(this.Title_tf);
         this.Prepare(this.Materials_tf);
         // The bracket shape spans the whole workshop bar: each end is cut out of it.
         this.maskL = new Shape();
         this.maskR = new Shape();
         this.addChild(this.maskL);
         this.addChild(this.maskR);
         this.BracketL_mc.mask = this.maskL;
         this.BracketR_mc.mask = this.maskR;
         this.ApplyBacking();
         this.HideBar();
         this.HideMaterials();
         this.visible = false;
         this.addEventListener(Event.ADDED_TO_STAGE, this.OnAdded);
      }

      // title: shown in the leftmost plate ("" for none).
      // rows: up to 6, "Icon|Label|Value" joined by ";", e.g.
      //   "Power|Lamps|2/4;Safety|Boards|0/6;Happy|Paintings|0/2;People|Crew|3"
      // Icon is a frame of the game's resource icon: Water, Power, People, Food, Safety,
      // Happy, PowerCentered, or Beds (the bar's own beds icon); "" or anything else: no
      // icon. "Label|Value" and "Label" alone work too. Text starting with "$" is looked
      // up in the game's translations (e.g. "$FOOD").
      public function SetStatus(title:String, rows:String) : void
      {
         var t:String = title == null ? "" : this.Trim(title);
         var parts:Array = rows == null || rows == "" ? [] : rows.split(";");
         var x:Number = INSET;
         var plates:int = 0;
         if (t.length > 0)
         {
            this.SetText(this.Title_tf, this.Upper(t));
            var tw:Number = this.Title_tf.textWidth;
            this.Plate(this.TitleBg_mc, x, tw + 2 * PAD);
            this.Title_tf.x = x + PAD - GUTTER;
            this.Title_tf.y = TEXT_Y;
            this.Title_tf.visible = true;
            x += tw + 2 * PAD + GAP;
            plates++;
         }
         else
         {
            this.TitleBg_mc.visible = false;
            this.Title_tf.visible = false;
         }
         var r:int = 0;
         var i:int = 0;
         while (i < parts.length && r < ROWS)
         {
            var s:String = this.Trim(String(parts[i]));
            i++;
            if (s.length == 0)
            {
               continue;
            }
            var f:Array = s.split("|");
            var iconName:String = "";
            var label:String = "";
            var value:String = "";
            if (f.length >= 3)
            {
               iconName = this.Trim(String(f[0]));
               label = this.Trim(String(f[1]));
               value = this.Trim(String(f[2]));
            }
            else if (f.length == 2)
            {
               if (this.IconFrame(this.Trim(String(f[0]))) != null)
               {
                  iconName = this.Trim(String(f[0]));
                  label = this.Trim(String(f[1]));
               }
               else
               {
                  label = this.Trim(String(f[0]));
                  value = this.Trim(String(f[1]));
               }
            }
            else
            {
               label = s;
            }
            x = this.PlaceRow(r, x, iconName, label, value) + GAP;
            r++;
            plates++;
         }
         this.rowsShown = r;
         while (r < ROWS)
         {
            this.HideRow(r);
            r++;
         }
         if (plates > 0)
         {
            this.barWidth = x - GAP + INSET;
            this.PlaceBrackets(this.barWidth);
         }
         else
         {
            this.barWidth = 0;
            this.BracketL_mc.visible = false;
            this.BracketR_mc.visible = false;
         }
         this.LayoutMaterials();
         this.Refresh();
      }

      // A small line under the bar, e.g. "Wood 12  Steel 3  Glass 0" ("" hides it).
      public function SetMaterials(text:String) : void
      {
         this.matText = text == null ? "" : this.Trim(text);
         this.LayoutMaterials();
         this.Refresh();
      }

      // The HUD colour (the engine tints only its own HUD pieces): SetColor(r, g, b) with
      // 0..255 each, or SetColor(0xRRGGBB) as DPLC:Plugin.HudColor() gives it.
      public function SetColor(r:Number, g:Number = -1, b:Number = -1) : void
      {
         var rr:Number = r;
         var gg:Number = g;
         var bb:Number = b;
         if (g < 0 || b < 0)
         {
            var c:uint = uint(r);
            rr = (c >> 16) & 255;
            gg = (c >> 8) & 255;
            bb = c & 255;
         }
         this.transform.colorTransform = new ColorTransform(this.Clamp(rr, 0, 255) / 255, this.Clamp(gg, 0, 255) / 255, this.Clamp(bb, 0, 255) / 255, 1, 0, 0, 0, 0);
      }

      // Hides the widget and forgets what it showed.
      public function Clear() : void
      {
         this.HideBar();
         this.HideMaterials();
         this.matText = "";
         this.barWidth = 0;
         this.rowsShown = 0;
         this.wanted = false;
         this.Refresh();
      }

      // Pixels below the top of the HUD's safe area (default 0, the HUD's own top line).
      public function SetTop(y:Number) : void
      {
         this.topOffset = isNaN(y) ? 0 : y;
         this.Place();
      }

      // Size of the whole widget (default 1, the workshop menu's size); e.g. 0.8 to keep
      // a full bar clear of the HUD's top-left notifications.
      public function SetScale(s:Number) : void
      {
         var k:Number = isNaN(s) || s <= 0 ? 1 : this.Clamp(s, 0.3, 2);
         this.scaleX = this.scaleY = k;
         this.Place();
      }

      // Darkness of the plates behind each bar piece, 0..1 (default 0.45). In the workshop
      // menu the engine draws that shade itself; in the HUD it does not.
      public function SetBacking(alpha:Number) : void
      {
         this.backing = isNaN(alpha) ? 0.45 : this.Clamp(alpha, 0, 1);
         this.ApplyBacking();
      }

      // true (default): hidden while the HUD hides its compass (menus, dialogue, Pip-Boy).
      public function SetFollowHud(on:Boolean) : void
      {
         this.followHud = on;
         this.Refresh();
      }

      private function OnAdded(e:Event) : void
      {
         this.removeEventListener(Event.ADDED_TO_STAGE, this.OnAdded);
         // The same functions on the loaded root, so <destVar>.SetStatus works too.
         try
         {
            var p:Object = this.parent;
            if (p != null)
            {
               p.SetStatus = this.SetStatus;
               p.SetMaterials = this.SetMaterials;
               p.SetColor = this.SetColor;
               p.Clear = this.Clear;
               p.SetTop = this.SetTop;
               p.SetBacking = this.SetBacking;
               p.SetScale = this.SetScale;
               p.SetFollowHud = this.SetFollowHud;
               p.alive = true;
            }
         }
         catch (err:Error)
         {
         }
         this.Place();
      }

      private function Refresh() : void
      {
         this.wanted = this.barWidth > 0 || this.matText.length > 0;
         this.shown = this.wanted;
         this.visible = this.wanted;
         if (this.wanted)
         {
            this.Place();
            this.FollowHud();
            if (!this.listening)
            {
               this.listening = true;
               this.addEventListener(Event.ENTER_FRAME, this.OnFrame);
            }
         }
         else if (this.listening)
         {
            this.listening = false;
            this.removeEventListener(Event.ENTER_FRAME, this.OnFrame);
         }
      }

      private function OnFrame(e:Event) : void
      {
         this.FollowHud();
         this.frames++;
         if (this.frames >= 60)
         {
            this.frames = 0;
            this.Place();  // the safe area or the screen ratio may have changed
         }
      }

      // Hidden by alpha, not visible: an invisible clip may not advance its frames.
      private function FollowHud() : void
      {
         this.alpha = this.followHud && this.HudHidden() ? 0 : 1;
      }

      private function HudHidden() : Boolean
      {
         if (!this.compassLooked)
         {
            this.compassLooked = true;
            try
            {
               var top:DisplayObjectContainer = this.HudRoot() as DisplayObjectContainer;
               var group:DisplayObjectContainer = top == null ? null : top.getChildByName("BottomCenterGroup_mc") as DisplayObjectContainer;
               this.compass = group == null ? null : group.getChildByName("CompassWidget_mc");
            }
            catch (err:Error)
            {
               this.compass = null;
            }
            this.hudFound = this.compass != null;
         }
         if (this.compass == null)
         {
            return false;  // not the vanilla HUD layout (a HUD mod): always shown
         }
         var d:DisplayObject = this.compass;
         while (d != null && !(d is Stage))
         {
            if (!d.visible || d.alpha < 0.05)
            {
               return true;
            }
            d = d.parent;
         }
         return false;
      }

      // The menu's root (HUDMenu), above the Loader F4SE put us in.
      private function HudRoot() : DisplayObject
      {
         var d:DisplayObject = this;
         while (d.parent != null && !(d.parent is Stage))
         {
            d = d.parent;
         }
         return d;
      }

      // Top centre of the screen, inside the HUD's safe area (as the HUD's own top pieces).
      private function Place() : void
      {
         if (this.parent == null)
         {
            return;
         }
         var cx:Number = 640;
         var top:Number = 0;
         var safeY:Number = 0;
         try
         {
            var hud:Object = this.HudRoot();
            if (hud != null && hud != this && hud.SafeY is Number)
            {
               safeY = Number(hud.SafeY);
            }
         }
         catch (err:Error)
         {
            safeY = 0;
         }
         if (!(safeY > 0))
         {
            safeY = 28.5;  // where the workshop menu has its bar
         }
         try
         {
            var r:Rectangle = Extensions.visibleRect;
            if (r != null && r.width > 0 && r.height > 0)
            {
               var a:Point = this.parent.globalToLocal(new Point(r.x, r.y + safeY));
               var b:Point = this.parent.globalToLocal(new Point(r.x + r.width, r.y + safeY));
               cx = (a.x + b.x) / 2;
               top = a.y;
            }
            else
            {
               top = this.parent.globalToLocal(new Point(0, safeY)).y;
               cx = this.parent.globalToLocal(new Point(640, 0)).x;
            }
         }
         catch (err2:Error)
         {
            top = safeY;
         }
         this.x = Math.round(cx - this.barWidth * this.scaleX / 2);
         this.y = Math.round(top + this.topOffset);
      }

      private function PlaceRow(r:int, x:Number, iconName:String, label:String, value:String) : Number
      {
         var cx:Number = x + PAD;
         var icon:MovieClip = this.rowIcon[r] as MovieClip;
         var bed:MovieClip = this.rowBed[r] as MovieClip;
         var lab:TextField = this.rowLabel[r] as TextField;
         var val:TextField = this.rowValue[r] as TextField;
         icon.visible = false;
         bed.visible = false;
         var frame:String = this.IconFrame(iconName);
         if (frame == "Beds")
         {
            bed.scaleX = bed.scaleY = BED_SCALE;
            cx = this.Fit(bed, bed, cx) + ICON_GAP;
         }
         else if (frame != null)
         {
            icon.gotoAndStop(frame);
            this.HideCount(icon);
            icon.scaleX = icon.scaleY = ICON_SCALE;
            cx = this.Fit(icon, this.Art(icon), cx) + ICON_GAP;
         }
         if (label.length > 0)
         {
            this.SetText(lab, this.Upper(label));
            lab.x = cx - GUTTER;
            lab.y = TEXT_Y;
            lab.visible = true;
            cx += lab.textWidth;
         }
         else
         {
            lab.visible = false;
         }
         if (value.length > 0)
         {
            if (label.length > 0)
            {
               cx += VALUE_GAP;
            }
            this.SetText(val, value);
            val.x = cx - GUTTER;
            val.y = TEXT_Y;
            val.visible = true;
            cx += val.textWidth;
         }
         else
         {
            val.visible = false;
         }
         var end:Number = cx + PAD;
         this.Plate(this.rowBg[r] as MovieClip, x, end - x);
         return end;
      }

      // Puts an icon's left edge at cx, centred on the plate; returns its right edge.
      private function Fit(clip:MovieClip, art:DisplayObject, cx:Number) : Number
      {
         clip.x = 0;
         clip.y = 0;
         var b:Rectangle = art.getBounds(this);
         clip.x = cx - b.x;
         clip.y = MID_Y - (b.y + b.height / 2);
         clip.visible = true;
         return cx + b.width;
      }

      // The resource icon's picture (its count field sits beside it).
      private function Art(icon:MovieClip) : DisplayObject
      {
         var i:int = 0;
         while (i < icon.numChildren)
         {
            var c:DisplayObject = icon.getChildAt(i);
            if (!(c is TextField))
            {
               return c;
            }
            i++;
         }
         return icon;
      }

      private function HideCount(icon:MovieClip) : void
      {
         var count:TextField = icon.getChildByName("ResourceCount_tf") as TextField;
         if (count != null)
         {
            count.text = " ";
            count.visible = false;
         }
      }

      private function IconFrame(name:String) : String
      {
         if (name == null || name.length == 0)
         {
            return null;
         }
         var n:String = name.toLowerCase();
         var i:int = 0;
         while (i < ICONS.length)
         {
            if (String(ICONS[i]).toLowerCase() == n)
            {
               return String(ICONS[i]);
            }
            i++;
         }
         return null;
      }

      private function Plate(bg:MovieClip, x:Number, w:Number) : void
      {
         bg.x = x;
         bg.y = BG_Y;
         bg.scaleX = w / BG_W;
         bg.scaleY = 1;
         bg.visible = true;
      }

      private function PlaceBrackets(w:Number) : void
      {
         this.BracketL_mc.x = BRACKET_L;
         this.BracketL_mc.y = BRACKET_TOP;
         this.BracketR_mc.x = w - BRACKET_R;
         this.BracketR_mc.y = BRACKET_TOP;
         this.maskL.graphics.clear();
         this.maskL.graphics.beginFill(0xFFFFFF, 1);
         this.maskL.graphics.drawRect(-1, -1, 8, BAR_H + 2);
         this.maskL.graphics.endFill();
         this.maskR.graphics.clear();
         this.maskR.graphics.beginFill(0xFFFFFF, 1);
         this.maskR.graphics.drawRect(w - 7, -1, 8, BAR_H + 2);
         this.maskR.graphics.endFill();
         this.BracketL_mc.visible = true;
         this.BracketR_mc.visible = true;
      }

      private function LayoutMaterials() : void
      {
         if (this.matText.length == 0)
         {
            this.HideMaterials();
            return;
         }
         this.SetText(this.Materials_tf, this.matText);
         this.Materials_tf.scaleX = this.Materials_tf.scaleY = MAT_SCALE;
         var w:Number = (this.Materials_tf.textWidth + 2 * PAD) * MAT_SCALE;
         var mx:Number = this.barWidth / 2 - w / 2;
         var my:Number = this.barWidth > 0 ? BAR_H + 3 : 0;
         this.MatBg_mc.x = mx;
         this.MatBg_mc.y = my;
         this.MatBg_mc.scaleX = w / BG_W;
         this.MatBg_mc.scaleY = MAT_SCALE;
         this.MatBg_mc.visible = true;
         this.Materials_tf.x = mx + (PAD - GUTTER) * MAT_SCALE;
         this.Materials_tf.y = my + (TEXT_Y - BG_Y) * MAT_SCALE;
         this.Materials_tf.visible = true;
      }

      private function HideBar() : void
      {
         this.TitleBg_mc.visible = false;
         this.Title_tf.visible = false;
         var i:int = 0;
         while (i < ROWS)
         {
            this.HideRow(i);
            i++;
         }
         this.BracketL_mc.visible = false;
         this.BracketR_mc.visible = false;
      }

      private function HideRow(r:int) : void
      {
         (this.rowBg[r] as MovieClip).visible = false;
         (this.rowIcon[r] as MovieClip).visible = false;
         (this.rowBed[r] as MovieClip).visible = false;
         (this.rowLabel[r] as TextField).visible = false;
         (this.rowValue[r] as TextField).visible = false;
      }

      private function HideMaterials() : void
      {
         this.MatBg_mc.visible = false;
         this.Materials_tf.visible = false;
      }

      // The plates are the bar's own background shape (white at alpha 0, shaded by the
      // engine in the workshop menu): darkened here so the bar reads over the world.
      private function ApplyBacking() : void
      {
         var shade:ColorTransform = new ColorTransform(0, 0, 0, 1, 0, 0, 0, Math.round(this.backing * 255));
         this.TitleBg_mc.transform.colorTransform = shade;
         this.MatBg_mc.transform.colorTransform = shade;
         var i:int = 0;
         while (i < ROWS)
         {
            (this.rowBg[i] as MovieClip).transform.colorTransform = shade;
            i++;
         }
      }

      // The game's own text fields (embedded fonts): one line, sized to the text.
      private function Prepare(tf:TextField) : void
      {
         tf.wordWrap = false;
         tf.multiline = false;
         tf.autoSize = "left";
         tf.selectable = false;
         tf.mouseEnabled = false;
      }

      private function SetText(tf:TextField, s:String) : void
      {
         tf.text = s == null || s.length == 0 ? " " : s;
      }

      private function Upper(s:String) : String
      {
         return s.charAt(0) == "$" ? s : s.toUpperCase();
      }

      private function Trim(s:String) : String
      {
         var a:int = 0;
         var b:int = s.length;
         while (a < b && (s.charAt(a) == " " || s.charAt(a) == "\t" || s.charAt(a) == "\n" || s.charAt(a) == "\r"))
         {
            a++;
         }
         while (b > a && (s.charAt(b - 1) == " " || s.charAt(b - 1) == "\t" || s.charAt(b - 1) == "\n" || s.charAt(b - 1) == "\r"))
         {
            b--;
         }
         return s.substring(a, b);
      }

      private function Clamp(v:Number, lo:Number, hi:Number) : Number
      {
         return isNaN(v) ? lo : Math.min(hi, Math.max(lo, v));
      }
   }
}
