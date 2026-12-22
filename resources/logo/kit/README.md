# Kodama logo kit

An acorn sneaking a look at its own beauty mark: the head turns away, the cognac cap is pulled down over the eyes,
and the eyes slide back to the mark on its cheek. Built from `resources/logo/source.svg` and, for small sizes,
`source-small.svg`: the drawings to edit (in Inkscape). See `kit-overview.png` for every version at a glance.
Earlier logos and the drawings that weren't chosen are in `resources/logo/variants/`.

## Which file to use

| File (`svg/`) | Use it for |
|---|---|
| `kodama-logo.svg` | The logo. Screens, README, website, print, anything 48 px and up |
| `kodama-logo-night.svg` | The logo on a dark background, in the lighter denim and cognac of the app's dark theme |
| `kodama-logo-ink.svg` | One colour, ink. Real holes, so it is transparent inside: stamps, engraving, cutting, embroidery |
| `kodama-logo-black.svg` / `kodama-logo-white.svg` | The one-colour logo in black, or in white on a dark or photo background |
| `kodama-logo-small.svg` / `kodama-logo-small-night.svg` | The small cut, 16 to 32 px: heavier lines, bigger eyes, no beauty mark |

`png/512` and `png/1024` hold transparent PNGs of each.

`icons/kodama.ico` is the Windows app icon: the small cut at 16–32 px, the logo at 40–256 px.
`icons/web/` is the web set: `favicon.ico`, `favicon.svg`, PNG icons, `apple-touch-icon.png`, a maskable icon,
`site.webmanifest` and `head-snippet.html` with the `<head>` tags. The large icons sit on a shirt-white tile.

## Colours

The logo uses four of the five brand colours:

| Name | HEX | RGB | In the logo |
|---|---|---|---|
| Ink | `#1E2633` | 30 38 51 | Outlines, pupils |
| Denim | `#2E4A6B` | 46 74 107 | The acorn |
| Cognac | `#9A5A2E` | 154 90 46 | The cap, the beauty mark |
| Shirt white | `#F7F4EE` | 247 244 238 | Eyes |
| Stitch gold | `#D9A441` | 217 164 65 | Not in it |

The night versions swap two of them for the app's dark theme's (`src/ui/theme.cpp`), as denim sinks into a dark
background: denim `#4F79A8`, cognac `#B87444`.

CMYK and Pantone matches aren't set yet: get a printer's proof before the first print run.

## Size and space

- **Minimum size:** the logo from 48 px (or about 12 mm in print). The one-colour versions from
  48 px (15 mm): their lines are thin. Below 48 px use the small cut, which is drawn for 16–32 px.
- **Clear space:** keep empty space round the logo about 1/9 of the logo's height. Nothing else (text, edges, other logos) goes inside it.
- **Backgrounds:** `kodama-logo.svg` is for light and mid-tone backgrounds, where its ink outline shows. On dark ones
  use the night version or the white one. On photos, use a solid tile behind it.

## Don't

- Recolour parts, swap the cap and acorn colours, or add gradients, glows or drop shadows.
- Stretch, squash, rotate or mirror it. The tilted cap and the turned head are on purpose; don't straighten them.
- Use the full-size logo below 48 px, or add a second outline or keyline round it.
- Move the pupils or the beauty mark: the eyes look at the mark.

## Rebuilding the kit

After changing `resources/logo/source.svg` or `source-small.svg`, run these from the repository's root. `scripts/build_kit.py` makes every
SVG from the drawings, `scripts/make_ico.py` the Windows icon, `scripts/render_kit.py` the PNGs and favicons, and
`scripts/make_logo_h.py` the app's title-bar logo. They need Python 3 with `skia-pathops` and `svgelements` (for the
one-colour cut-outs), and Inkscape on the PATH for the PNGs:

```powershell
python -m venv .venv; .venv\Scripts\pip install skia-pathops svgelements
.venv\Scripts\python resources\logo\kit\scripts\build_kit.py resources\logo resources\logo\kit
.venv\Scripts\python resources\logo\kit\scripts\make_ico.py resources\logo\kit\svg\kodama-logo.svg resources\logo\kit\svg\kodama-logo-small.svg resources\logo\kit\icons\kodama.ico
.venv\Scripts\python resources\logo\kit\scripts\render_kit.py resources\logo\kit
.venv\Scripts\python resources\logo\kit\scripts\make_logo_h.py resources\logo\kit\svg\kodama-logo-small.svg resources\logo\kit\svg\kodama-logo-small-night.svg src\ui\logo.h
```

`build_kit.py` tells the parts apart by their colours, and the beauty mark by its id (`beauty-mark`), so keep those
when editing.

`site.webmanifest` and `head-snippet.html` were made once, and `kit-overview.png` isn't remade by these.

## Where the app uses it

| File | Used for |
|---|---|
| `icons/kodama.ico` | The Windows app icon: built into `kodama.exe` (`resources/kodama.rc`), and the installer's icon (`installer/kodama.iss`) |
| `svg/kodama-logo-small.svg`, `svg/kodama-logo-small-night.svg` | The logo on the main window's title bar, in the light and the dark theme, as `src/ui/logo.h` (made by `make_logo_h.py`) |
| `svg/kodama-logo.svg` | The Linux icon, installed as `kodama.svg` (`CMakeLists.txt`), and the repository's `README.md` (with `svg/kodama-logo-night.svg` when GitHub is dark) |
| `icons/kodama-256.png` | The same as a 256 px PNG, installed as `kodama.png`: the AppImage's icon and its `.DirIcon`, which must be a PNG (`installer/make_appimage.sh`) |
