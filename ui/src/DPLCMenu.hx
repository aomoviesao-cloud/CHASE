package;

import flash.display.Shape;
import flash.display.Sprite;
import flash.events.Event;
import flash.events.KeyboardEvent;
import flash.events.MouseEvent;
import flash.text.TextField;
import flash.text.TextFieldAutoSize;
import flash.text.TextFormat;

// The C.H.A.S.E. command window (Interface/DPLCMenu.swf), drawn like the Pip-Boy:
// one colour (the player's HUD colour), dark screen with faint scan lines, a header
// bar, lists where the picked row is a solid bar with dark text, thin rules.
// It only draws what Papyrus sends (DPLC:Controller.WindowRender) and reports clicks:
//   root1.SetColor(0xRRGGBB)
//   root1.Show(title, info, t1, a1, s1, t2, a2, s2, t3, a3, s3, buttons)
//     t = list title ("" hides the list), a = rows, s = selected row (-1 none)
//   f4se.SendExternalEvent("DPLC_Menu", list, index)
//     list 1..3 = a row, 0 = a button, -1 = the window is ready, -2 = close (Esc/Tab)
class DPLCMenu extends Sprite {
    static inline var W = 1280.0;
    static inline var H = 720.0;
    static inline var LEFT = 64.0;
    static inline var RIGHT = 1216.0;
    static inline var ROW_H = 27.0;
    static inline var TOP = 138.0;   // first row
    static inline var ROWS = 17;     // rows shown per list before it scrolls
    static inline var BAR_Y = 640.0; // the command bar
    static inline var FONT = "$MAIN_Font";
    static inline var FONT_BOLD = "$MAIN_Font_Bold";
    static inline var INK = 0x000000;  // text on a solid bar

    static var inst:DPLCMenu;

    var hud = 0x1AFF80;  // vanilla Pip-Boy green until SetColor
    var dim = 0x0E8C46;
    var backdrop:Shape;
    var title:TextField;
    var info:TextField;
    var lists:Array<Sprite> = [];
    var listRows:Array<Array<String>> = [[], [], []];
    var listPick:Array<Int> = [-1, -1, -1];
    var listTop:Array<Int> = [0, 0, 0];
    var listTitles:Array<String> = ["", "", ""];
    var lastButtons:Array<Dynamic> = [];
    var buttons:Sprite;
    var colX:Array<Float> = [LEFT, 268.0, 604.0];
    var colW:Array<Float> = [180.0, 312.0, 220.0];
    static inline var INFO_X = 862.0;

    static function main() {
        start();
    }

    static function start() {
        inst = new DPLCMenu();
        var root:Dynamic = flash.Lib.current;
        root.addChild(inst);
        // Papyrus calls root1.Show / root1.SetColor (UI.Invoke): flash.Boot forwards
        // them here. Setting a property on the sealed root throws, so they are real
        // methods there. "ready" goes on the first frame, which always comes.
        inst.addEventListener(Event.ENTER_FRAME, inst.ready);
    }

    function new() {
        super();
        backdrop = new Shape();
        addChild(backdrop);
        title = text(LEFT, 44, RIGHT - LEFT, 40, 30, false, true);
        addChild(title);
        for (i in 0...3) {
            var s = new Sprite();
            s.x = colX[i];
            s.y = TOP;
            var li = i;
            s.addEventListener(MouseEvent.MOUSE_WHEEL, function(e:MouseEvent) scroll(li, e.delta > 0 ? -3 : 3));
            lists.push(s);
            addChild(s);
        }
        info = text(INFO_X + 24, TOP - 4, RIGHT - INFO_X - 24, BAR_Y - TOP - 16, 19, true, false);
        addChild(info);
        buttons = new Sprite();
        buttons.y = BAR_Y + 18;
        addChild(buttons);
        paintBackdrop();
    }

    function ready(e:Event) {
        removeEventListener(Event.ENTER_FRAME, ready);
        var root:Dynamic = flash.Lib.current;
        if (root.stage != null) root.stage.addEventListener(KeyboardEvent.KEY_DOWN, key);
        else root.addEventListener(KeyboardEvent.KEY_DOWN, key);
        send(-1, 0);
        #if demo  // a browser preview (Ruffle) with made-up rows: -D demo
        show("C.H.A.S.E. Orders",
            "ASSAULT: BACK STREET APPAREL\n\nPlan: Flank\nSplit up, hit their side. Learned fast.\n\nTroops: 10 Minutemen\nReserve: 21\nCommander: none\n\nWin chance: about 84 percent",
            "Order", ["Assault", "Raid", "Liberate", "Enemy post", "Feint"], 0,
            "Target", [for (i in 0...30) "Sector number " + i], 3,
            "Plan", ["Frontal assault", "Flank", "Encircle", "Night raid", "Siege", "Barrage", "Feigned retreat"], 1,
            ["Troops -5", "Troops +5", "All troops", "Commander", "SEND ORDER", "Clear marker", "Battles", "Close"]);
        #end
    }

    function key(e:KeyboardEvent) {
        if (e.keyCode == 27 || e.keyCode == 9) send(-2, 0);  // Esc, Tab
    }

    function send(list:Int, index:Int) {
        // F4SE puts "f4se" on the root; reading a missing property of the sealed root throws
        var root:Dynamic = flash.Lib.current;
        if (root.hasOwnProperty("f4se")) root.f4se.SendExternalEvent("DPLC_Menu", list, index);
    }

    // ---- colour

    public static function setColorNow(c:Float) {
        if (inst != null) inst.setColor(Std.int(c));
    }

    function setColor(c:Int) {
        hud = c & 0xFFFFFF;
        var r = (hud >> 16) & 0xFF, g = (hud >> 8) & 0xFF, b = hud & 0xFF;
        dim = (Std.int(r * 0.55) << 16) | (Std.int(g * 0.55) << 8) | Std.int(b * 0.55);
        title.textColor = hud;
        info.textColor = hud;
        paintBackdrop();
        for (i in 0...3) drawList(i);
        drawButtons(lastButtons);
    }

    // Dark screen, faint scan lines, the header rule with its end ticks, the rule over
    // the command bar and the line between the lists and the info panel.
    function paintBackdrop() {
        var g = backdrop.graphics;
        g.clear();
        g.beginFill(0x000000, 0.86);
        g.drawRect(0, 0, W, H);
        g.endFill();
        var y = 0.0;
        while (y < H) {
            g.lineStyle(1, hud, 0.045);
            g.moveTo(0, y);
            g.lineTo(W, y);
            y += 3;
        }
        g.lineStyle(2, hud, 1.0);
        g.moveTo(LEFT, 92);
        g.lineTo(RIGHT, 92);
        g.moveTo(LEFT, 92);
        g.lineTo(LEFT, 100);
        g.moveTo(RIGHT, 92);
        g.lineTo(RIGHT, 100);
        g.moveTo(LEFT, BAR_Y);
        g.lineTo(RIGHT, BAR_Y);
        g.lineStyle(1, dim, 1.0);
        g.moveTo(INFO_X, TOP - 34);
        g.lineTo(INFO_X, BAR_Y - 14);
    }

    // ---- content

    public static function showNow(t:String, inf:String, t1:String, a1:Array<Dynamic>, s1:Float, t2:String, a2:Array<Dynamic>, s2:Float,
            t3:String, a3:Array<Dynamic>, s3:Float, btns:Array<Dynamic>) {
        if (inst != null) inst.show(t, inf, t1, a1, s1, t2, a2, s2, t3, a3, s3, btns);
    }

    public function show(t:String, inf:String, t1:String, a1:Array<Dynamic>, s1:Float, t2:String, a2:Array<Dynamic>, s2:Float,
            t3:String, a3:Array<Dynamic>, s3:Float, btns:Array<Dynamic>) {
        title.text = t == null ? "" : t.toUpperCase();
        info.text = inf == null ? "" : inf;
        var ts = [t1, t2, t3];
        var rowSets = [a1, a2, a3];
        var ss = [s1, s2, s3];
        for (i in 0...3) {
            var rows:Array<String> = [];
            if (rowSets[i] != null) for (r in rowSets[i]) rows.push(Std.string(r));
            var changed = listTitles[i] != ts[i] || rows.length != listRows[i].length;
            listTitles[i] = ts[i] == null ? "" : ts[i];
            listRows[i] = rows;
            listPick[i] = Std.int(ss[i]);
            if (changed) listTop[i] = 0;
            if (listPick[i] >= 0 && (listPick[i] < listTop[i] || listPick[i] >= listTop[i] + ROWS))
                listTop[i] = Std.int(Math.max(0, Math.min(listPick[i] - 2, rows.length - ROWS)));
            drawList(i);
        }
        lastButtons = btns == null ? [] : btns;
        drawButtons(lastButtons);
    }

    function text(x:Float, y:Float, w:Float, h:Float, size:Int, multi:Bool, bold:Bool):TextField {
        var t = new TextField();
        #if demo
        t.defaultTextFormat = new TextFormat("_sans", size, hud, bold);
        #else
        t.embedFonts = true;  // the game's font library ("$MAIN_Font", fontconfig.txt)
        t.defaultTextFormat = new TextFormat(bold ? FONT_BOLD : FONT, size, hud);
        #end
        t.selectable = false;
        t.mouseEnabled = false;
        t.multiline = multi;
        t.wordWrap = multi;
        t.x = x;
        t.y = y;
        t.width = w;
        t.height = h;
        return t;
    }

    function drawList(i:Int) {
        var s = lists[i];
        clear(s);
        if (listTitles[i] == "") return;
        var w = colW[i];
        var head = text(0, -34, w, 26, 18, false, true);
        head.text = listTitles[i].toUpperCase();
        head.textColor = dim;
        s.addChild(head);
        var rule = new Shape();
        rule.graphics.lineStyle(1, dim, 1.0);
        rule.graphics.moveTo(0, -8);
        rule.graphics.lineTo(w, -8);
        s.addChild(rule);
        var rows = listRows[i];
        var top = listTop[i];
        var shown = Std.int(Math.min(ROWS, rows.length - top));
        for (k in 0...shown) {
            var idx = top + k;
            s.addChild(row(rows[idx], w, k * ROW_H, idx == listPick[i], function() send(i + 1, idx)));
        }
        var y = shown * ROW_H + 4;
        if (top > 0) {
            s.addChild(row("▲  more", w, y, false, function() scroll(i, -ROWS + 2), true));
            y += ROW_H;
        }
        if (top + ROWS < rows.length)
            s.addChild(row("▼  more", w, y, false, function() scroll(i, ROWS - 2), true));
    }

    static function clear(s:Sprite) {
        while (s.numChildren > 0) s.removeChildAt(0);
    }

    function scroll(i:Int, by:Int) {
        var max = Std.int(Math.max(0, listRows[i].length - ROWS));
        listTop[i] = Std.int(Math.max(0, Math.min(max, listTop[i] + by)));
        drawList(i);
    }

    // A row: plain text; picked = a solid bar in the HUD colour with dark text;
    // under the mouse = a faint bar.
    function row(label:String, w:Float, y:Float, picked:Bool, click:Void->Void, faint:Bool = false):Sprite {
        var r = new Sprite();
        r.y = y;
        var t = text(10, 2, w - 14, ROW_H - 2, 19, false, false);
        t.text = label;
        var rest = function() {
            bar(r, w, ROW_H - 3, hud, picked ? 1.0 : 0.0);
            t.textColor = picked ? INK : (faint ? dim : hud);
        };
        rest();
        r.addChild(t);
        r.buttonMode = true;
        r.addEventListener(MouseEvent.ROLL_OVER, function(e) if (!picked) bar(r, w, ROW_H - 3, hud, 0.22));
        r.addEventListener(MouseEvent.ROLL_OUT, function(e) rest());
        r.addEventListener(MouseEvent.CLICK, function(e) click());
        return r;
    }

    function bar(s:Sprite, w:Float, h:Float, color:Int, alpha:Float) {
        s.graphics.clear();
        s.graphics.beginFill(color, alpha < 0.01 ? 0.001 : alpha);  // a fill always, so the mouse finds it
        s.graphics.drawRect(0, 0, w, h);
        s.graphics.endFill();
    }

    // The command bar: words in a row like the game's own button hints; the main
    // command (upper case, e.g. SEND ORDER) framed; under the mouse a solid bar.
    function drawButtons(btns:Array<Dynamic>) {
        clear(buttons);
        if (btns == null) return;
        var x = LEFT;
        for (k in 0...btns.length) {
            var label = Std.string(btns[k]);
            var main = label == label.toUpperCase() && label.length > 1;
            var t = text(12, 5, 400, 28, 20, false, main);
            t.autoSize = TextFieldAutoSize.LEFT;
            t.text = label.toUpperCase();
            var bw = t.textWidth + 26;
            var b = new Sprite();
            b.x = x;
            var rest = function() {
                b.graphics.clear();
                b.graphics.beginFill(hud, 0.001);
                if (main) b.graphics.lineStyle(2, hud, 1.0);
                b.graphics.drawRect(0, 0, bw, 36);
                b.graphics.endFill();
                t.textColor = hud;
            };
            rest();
            b.addChild(t);
            b.buttonMode = true;
            var idx = k;
            b.addEventListener(MouseEvent.ROLL_OVER, function(e) {
                b.graphics.clear();
                b.graphics.beginFill(hud, 1.0);
                b.graphics.drawRect(0, 0, bw, 36);
                b.graphics.endFill();
                t.textColor = INK;
            });
            b.addEventListener(MouseEvent.ROLL_OUT, function(e) rest());
            b.addEventListener(MouseEvent.CLICK, function(e) send(0, idx));
            buttons.addChild(b);
            x += bw + 14;
        }
    }
}
