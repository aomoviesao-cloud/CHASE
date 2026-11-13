package;

import flash.display.MovieClip;
import flash.display.Sprite;
import flash.events.Event;
import flash.events.KeyboardEvent;
import flash.events.MouseEvent;
import flash.text.TextField;
import flash.text.TextFieldAutoSize;
import flash.text.TextFormat;

// The C.H.A.S.E. command window (Interface/DPLCMenu.swf). It only draws what
// Papyrus sends (DPLC:Controller.WindowRender) and reports clicks back:
//   root1.Show(title, info, t1, a1, s1, t2, a2, s2, t3, a3, s3, buttons)
//     t = list title ("" hides the list), a = rows, s = selected row (-1 none)
//   f4se.SendExternalEvent("DPLC_Menu", list, index)
//     list 1..3 = a row, 0 = a button, -1 = the window is ready, -2 = close (Esc/Tab)
class DPLCMenu extends Sprite {
    static inline var W = 1280.0;
    static inline var H = 720.0;
    static inline var ROW_H = 26.0;
    static inline var TOP = 96.0;
    static inline var ROWS = 18;  // rows shown per list before it scrolls
    static inline var FONT = "$MAIN_Font";
    static inline var TEXT = 0xC8FFC8;
    static inline var DIM = 0x6FA06F;
    static inline var PANEL = 0x0A140A;
    static inline var PICK = 0x1F5A1F;
    static inline var HOVER = 0x143A14;

    static var inst:DPLCMenu;

    var title:TextField;
    var info:TextField;
    var lists:Array<Sprite> = [];
    var listRows:Array<Array<String>> = [[], [], []];
    var listPick:Array<Int> = [-1, -1, -1];
    var listTop:Array<Int> = [0, 0, 0];
    var listTitles:Array<String> = ["", "", ""];
    var buttons:Sprite;
    // x and width of the three lists and the info panel
    var colX:Array<Float> = [40.0, 250.0, 600.0];
    var colW:Array<Float> = [200.0, 340.0, 240.0];

    static function main() {
        inst = new DPLCMenu();
        var root:Dynamic = flash.Lib.current;
        root.addChild(inst);
        // Papyrus calls root1.Show(...) (UI.Invoke); root1 is this movie's root
        root.Show = inst.show;
        // Seen 2026-11-13: in the game nothing was drawn (only the cursor): the boot
        // waited for an added-to-stage that never came. Built with -D dontWaitStage
        // now, and "ready" goes on the first frame, which always comes.
        inst.addEventListener(Event.ENTER_FRAME, inst.ready);
    }

    function new() {
        super();
        graphics.beginFill(0x000000, 0.55);
        graphics.drawRect(0, 0, W, H);
        graphics.endFill();
        graphics.beginFill(PANEL, 0.92);
        graphics.lineStyle(2, DIM, 1.0);
        graphics.drawRect(24, 24, W - 48, H - 48);
        graphics.endFill();
        title = text(40, 36, W - 80, 30, 26, TEXT, false);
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
        info = text(870, TOP, W - 870 - 44, H - TOP - 120, 17, TEXT, true);
        addChild(info);
        buttons = new Sprite();
        buttons.y = H - 84;
        addChild(buttons);
    }

    function ready(e:Event) {
        removeEventListener(Event.ENTER_FRAME, ready);
        var root:Dynamic = flash.Lib.current;
        if (root.stage != null) root.stage.addEventListener(KeyboardEvent.KEY_DOWN, key);
        else root.addEventListener(KeyboardEvent.KEY_DOWN, key);
        send(-1, 0);
    }

    function key(e:KeyboardEvent) {
        if (e.keyCode == 27 || e.keyCode == 9) send(-2, 0);  // Esc, Tab
    }

    function send(list:Int, index:Int) {
        var root:Dynamic = flash.Lib.current;
        if (root.f4se != null) root.f4se.SendExternalEvent("DPLC_Menu", list, index);
    }

    function text(x:Float, y:Float, w:Float, h:Float, size:Int, color:Int, multi:Bool):TextField {
        var t = new TextField();
        t.embedFonts = true;
        t.defaultTextFormat = new TextFormat(FONT, size, color);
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

    public function show(t:String, inf:String, t1:String, a1:Array<Dynamic>, s1:Float, t2:String, a2:Array<Dynamic>, s2:Float,
            t3:String, a3:Array<Dynamic>, s3:Float, btns:Array<Dynamic>) {
        title.text = t == null ? "" : t;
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
        drawButtons(btns);
    }

    function drawList(i:Int) {
        var s = lists[i];
        clear(s);
        if (listTitles[i] == "") return;
        var w = colW[i];
        s.addChild(text(0, -30, w, 26, 19, DIM, false));
        cast(s.getChildAt(0), TextField).text = listTitles[i].toUpperCase();
        var rows = listRows[i];
        var top = listTop[i];
        var shown = Std.int(Math.min(ROWS, rows.length - top));
        for (k in 0...shown) {
            var idx = top + k;
            s.addChild(row(rows[idx], w, k * ROW_H, idx == listPick[i], function() send(i + 1, idx)));
        }
        if (top > 0)
            s.addChild(row("  ...more above", w, -ROW_H * 0.0 - 4 + ROWS * ROW_H + 4, false, function() scroll(i, -ROWS + 2)));
        if (top + ROWS < rows.length)
            s.addChild(row("  ...more below", w, ROWS * ROW_H + 4 + (top > 0 ? ROW_H : 0), false, function() scroll(i, ROWS - 2)));
    }

    static function clear(s:Sprite) {
        while (s.numChildren > 0) s.removeChildAt(0);
    }

    function scroll(i:Int, by:Int) {
        var max = Std.int(Math.max(0, listRows[i].length - ROWS));
        listTop[i] = Std.int(Math.max(0, Math.min(max, listTop[i] + by)));
        drawList(i);
    }

    function row(label:String, w:Float, y:Float, picked:Bool, click:Void->Void):Sprite {
        var r = new Sprite();
        r.y = y;
        var fill = picked ? PICK : PANEL;
        paint(r, w, ROW_H - 2, fill, picked ? TEXT : 0x000000, picked ? 1.0 : 0.0);
        var t = text(8, 2, w - 12, ROW_H - 4, 17, picked ? 0xFFFFFF : TEXT, false);
        t.text = label;
        r.addChild(t);
        r.buttonMode = true;
        r.addEventListener(MouseEvent.ROLL_OVER, function(e) if (!picked) paint(r, w, ROW_H - 2, HOVER, DIM, 1.0));
        r.addEventListener(MouseEvent.ROLL_OUT, function(e) if (!picked) paint(r, w, ROW_H - 2, PANEL, 0x000000, 0.0));
        r.addEventListener(MouseEvent.CLICK, function(e) click());
        return r;
    }

    function paint(s:Sprite, w:Float, h:Float, fill:Int, line:Int, lineAlpha:Float) {
        s.graphics.clear();
        s.graphics.lineStyle(1, line, lineAlpha);
        s.graphics.beginFill(fill, 1.0);
        s.graphics.drawRect(0, 0, w, h);
        s.graphics.endFill();
    }

    function drawButtons(btns:Array<Dynamic>) {
        clear(buttons);
        if (btns == null) return;
        var x = 40.0;
        var y = 0.0;
        for (k in 0...btns.length) {
            var label = Std.string(btns[k]);
            var t = text(12, 8, 400, 28, 19, TEXT, false);
            t.autoSize = TextFieldAutoSize.LEFT;
            t.text = label;
            var bw = Math.max(96.0, t.textWidth + 28);
            if (x + bw > W - 40) {
                x = 40.0;
                y -= 46;
            }
            var b = new Sprite();
            b.x = x;
            b.y = y;
            paint(b, bw, 38, HOVER, DIM, 1.0);
            b.addChild(t);
            b.buttonMode = true;
            var idx = k;
            b.addEventListener(MouseEvent.ROLL_OVER, function(e) paint(b, bw, 38, PICK, TEXT, 1.0));
            b.addEventListener(MouseEvent.ROLL_OUT, function(e) paint(b, bw, 38, HOVER, DIM, 1.0));
            b.addEventListener(MouseEvent.CLICK, function(e) send(0, idx));
            buttons.addChild(b);
            x += bw + 10;
        }
    }
}
