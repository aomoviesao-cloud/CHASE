# HUD status widget (DPLCStatus.swf)

A small bar at the top centre of the HUD, shown while the player stands in a held
place that is being restored. It is the game's own workshop resource bar (the
Food / Water / Power / Defense / Beds bar of workshop mode), taken from
`Interface/Workshop.swf`, so icons, text fields, fonts and brackets are the game's.

## Files

- `layout.xml` - the new inside of Workshop.swf's root sprite (sprite 146, class
  `Workshop`): only the bar's pieces, by the game file's character ids
  (40 bar plate, 101 resource icon, 42 beds icon, 43 / 44 the bar's label / value text
  fields, 80 the bar brackets). Everything else of the workshop menu (button bar,
  item cards, lists, perk panels) is no longer placed, so none of its code runs.
- `scripts/Workshop.as` - replaces the workshop menu's class: lays the pieces out,
  takes no input, runs no IMenu / BGSCodeObj code.

## Build

```
xmake dplc-hud --game="<Fallout 4 folder>" --ffdec="<JPEXS FFDec folder>" [--java="<java.exe>"]
```

Java comes from `--java`, else `JAVA_HOME\bin\java.exe`, else `java` on PATH.
Steps: Workshop.swf out of `Fallout4 - Interface.ba2` (Archive2, into out/vanilla-ui),
FFDec `-swf2xml`, sprite 146's timeline replaced with layout.xml, `-xml2swf`, then
`-importScript ui/hud` -> `out/ui/DPLCStatus.swf`. Work files are in `out/ui/hud/`.
The task stops with a message if the game's Workshop.swf no longer has the pieces
layout.xml counts on. `xmake dplc-package` ships the file as `Interface/DPLCStatus.swf`
when it exists.

## Papyrus

The widget is loaded into the HUD menu with F4SE's `UI.Load`; F4SE puts it in a Loader
under `root1` and reports where it ended up (`destVar`, e.g. `root1.instance12.instance13`;
the numbers are not fixed, so keep the reported path, never hard-code it).

```papyrus
string StatusPath  ; "" until loaded

Function ShowStatusWidget()
    if StatusPath == "" || !(UI.Get("HUDMenu", StatusPath + ".alive") as bool)
        StatusPath = ""
        UI.Load("HUDMenu", "root1", "DPLCStatus.swf", self, "OnStatusLoaded")  ; not immediate
    endif
EndFunction

; F4SE calls this on the receiver (a Function, fixed parameters).
Function OnStatusLoaded(bool success, string menuName, string sourceVar, string destVar, string assetPath)
    if success
        StatusPath = destVar + ".WorkshopBase_mc"
        Var[] c = new Var[1]
        c[0] = DPLC:Plugin.HudColor()  ; 0xRRGGBB
        UI.Invoke("HUDMenu", StatusPath + ".SetColor", c)
    endif
EndFunction
```

Then:

```papyrus
Var[] a = new Var[2]
a[0] = "Back Street Apparel"
a[1] = "Power|Lamps|2/4;Safety|Boards|0/6;Happy|Paintings|0/2;People|Crew|3"
UI.Invoke("HUDMenu", StatusPath + ".SetStatus", a)

Var[] m = new Var[1]
m[0] = "Wood 12  Steel 3  Glass 0"
UI.Invoke("HUDMenu", StatusPath + ".SetMaterials", m)

UI.Invoke("HUDMenu", StatusPath + ".Clear")  ; when he leaves the place
```

The same functions are also set on the loaded root, so `destVar + ".SetStatus"` works
as well; `destVar + ".WorkshopBase_mc.SetStatus"` (a class method) is the sure one.

| Function | Arguments |
|---|---|
| `SetStatus(title, rows)` | title in the leftmost plate (`""`: none). rows: up to 6, `Icon\|Label\|Value` joined by `;`. Icon: `Water`, `Power`, `People`, `Food`, `Safety`, `Happy`, `PowerCentered` (frames of the game's resource icon) or `Beds` (the bar's beds icon), any case; empty or unknown: no icon. `Label\|Value` (first part not an icon name) and `Label` alone also work. Labels and title are shown in capitals; text starting with `$` is the game's translation key (e.g. `$FOOD`). Empty title and rows hide the bar. |
| `SetMaterials(text)` | a small line under the bar; `""` hides it. |
| `SetColor(rgb)` or `SetColor(r, g, b)` | tint, 0xRRGGBB or 0..255 each. Default white: call it once after loading. |
| `Clear()` | hides everything. |
| `SetTop(px)` | pixels below the HUD's safe-area top (default 0). |
| `SetScale(k)` | size of the whole widget (default 1, the workshop menu's size). |
| `SetBacking(alpha)` | darkness of the plates, 0..1 (default 0.45). |
| `SetFollowHud(on)` | default true: hidden (alpha 0) while the HUD's compass is hidden. |

Readable with `UI.Get`: `alive`, `shown`, `rowsShown`, `barWidth`, `hudFound` (the
vanilla compass was found), `version`.

## Placement and visibility

- Top centre, inside the HUD's safe area: `Extensions.visibleRect` plus the HUD root's
  `SafeY` (the same rule as the HUD's own TopCenterGroup); if `SafeY` cannot be read,
  28.5 px (where the workshop menu has its bar). Re-checked every 60 frames.
- The engine shows and hides the HUD's own pieces per HUD mode; it does not know this
  clip. So the widget copies the compass (`root1.BottomCenterGroup_mc.CompassWidget_mc`,
  itself and its parents: visible and alpha): hidden while the compass is hidden. With a
  HUD mod that moves or renames the compass it is simply always shown.
- Mouse and tab are off on the whole widget.

## Not verified without the game

Checked here: FFDec compiles the class, the SWF has sprite 146 = `Workshop` with only
the bar pieces, root `WorkshopBase_mc`, the font import of fonts_en.swf; a Flash player
(Ruffle) draws the bar laid out as intended (icons, plates, both bracket ends, materials
line, edge cases). Not seen in game:

- that `UI.Load` into `HUDMenu` works with this file and the `destVar` path form above;
- the game's fonts in the reused text fields (they name `$MAIN_Font_Bold` from
  fonts_en.swf as in the workshop menu; expected to work as the game's font library
  serves every menu, but text made by code in this project once showed as boxes);
- masks on the bracket ends in Scaleform (if ignored, the full-width bracket shape shows);
- the plates: in workshop mode the dark plate behind each piece is drawn by the engine
  (shaded background on the bar's background clips; the shape itself is white at alpha 0).
  Here it is darkened by a colour transform instead (`SetBacking`); the DLL could register
  the plates as shaded backgrounds (`RE::BSGFxShaderFXTarget::EnableShadedBackground`) for
  the exact look;
- the HUD colour: the engine tints only its own HUD pieces, so `SetColor` is needed;
- compass-follow in each HUD mode (Pip-Boy, dialogue, VATS, power armor, workshop mode);
- overlap: the bar sits where the enemy health bar appears (top centre) and a full bar
  (title + 6 rows, about 1020 px at scale 1) reaches the top-left quest notifications;
  `SetTop` / `SetScale` move or shrink it;
- the HUD menu is rebuilt on some loads: check `alive` before use and load again.
