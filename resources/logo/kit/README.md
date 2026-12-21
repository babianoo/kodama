# Kodama logo kit

The capped acorn: a denim acorn with a cognac cap, a three-leaf quiff, oval eyes and a spiral mouth.
Built from `resources/logo/source.svg`, the drawing to edit (in Inkscape). See `kit-overview.png` for every
version at a glance.

## Which file to use

| File (`svg/`) | Use it for |
|---|---|
| `kodama-logo.svg` | The logo. Screens, README, website, anything 48 px and up on a light background |
| `kodama-logo-on-dark.svg` | The same, with a shirt-white keyline, for dark backgrounds (and anywhere the background is unknown) |
| `kodama-logo-flat.svg` | Five brand colours, no shading: print, stickers, merch, anywhere colours must be few |
| `kodama-logo-ink.svg` | One colour, ink. Real holes, so it is transparent inside: stamps, engraving, cutting, embroidery |
| `kodama-logo-black.svg` / `kodama-logo-white.svg` | The one-colour logo in black, or in white on a dark or photo background |
| `kodama-logo-small.svg` | The small cut, 16 to 32 px: heavier lines, bigger eyes, no streaks or midribs, a short mouth curl, a thin keyline |

`png/512` and `png/1024` hold transparent PNGs of each.

`icons/kodama.ico` is the Windows app icon: the small cut at 16–32 px, the logo with its keyline at 40–256 px.
`icons/web/` is the web set: `favicon.ico`, `favicon.svg`, PNG icons, `apple-touch-icon.png`, a maskable icon,
`site.webmanifest` and `head-snippet.html` with the `<head>` tags. The large icons sit on a shirt-white tile.

## Colours

The five brand colours (the flat version uses only these):

| Name | HEX | RGB | In the logo |
|---|---|---|---|
| Ink | `#1E2633` | 30 38 51 | Outlines, midribs |
| Denim | `#2E4A6B` | 46 74 107 | The acorn |
| Stitch gold | `#D9A441` | 217 164 65 | The leaves, the tiny eye |
| Cognac | `#9A5A2E` | 154 90 46 | The cap |
| Shirt white | `#F7F4EE` | 247 244 238 | Eyes, mouth, the keyline |

The full-colour logo adds tints of these for shading:

| HEX | Where |
|---|---|
| `#22385A` | Shadow side of the acorn, shadow under the cap |
| `#C58D2B`, `#A17426` | Middle and back leaf |
| `#B26E3C` | Cap rim |
| `#7A4422` | Cap streaks |

CMYK and Pantone matches aren't set yet: get a printer's proof before the first print run.

## Size and space

- **Minimum size:** the logo and the flat version from 48 px (or about 12 mm in print). The one-colour versions from
  48 px (15 mm): their lines are thin. Below 48 px use the small cut, which is drawn for 16–32 px.
- **Clear space:** keep empty space round the logo at least as tall as the cap's rim band with its outline, about 1/9
  of the logo's height. Nothing else (text, edges, other logos) goes inside it.
- **Backgrounds:** the full-colour and flat versions on light backgrounds; on dark ones use `on-dark` or the white
  one-colour version. On photos, use `on-dark` or a solid tile behind the logo.

## Don't

- Recolour parts, swap the cap and acorn colours, or add gradients, glows or drop shadows.
- Stretch, squash, rotate or mirror it. Its lopsided eyes and leaning leaves are on purpose; don't straighten them.
- Use the full-colour logo below 48 px, or without its keyline on a dark background.
- Move, add or remove leaves, eyes or streaks, or redraw the spiral.

## Rebuilding the kit

After changing `resources/logo/source.svg`, run these from the repository's root. `scripts/build_kit.py` makes every
SVG from the drawing, `scripts/make_ico.py` the Windows icon, `scripts/render_kit.py` the PNGs and favicons, and
`scripts/make_logo_h.py` the app's title-bar logo. They need Python 3 with `skia-pathops` and `svgelements` (for the
one-colour cut-outs and keylines), and Inkscape on the PATH for the PNGs:

```powershell
python -m venv .venv; .venv\Scripts\pip install skia-pathops svgelements
.venv\Scripts\python resources\logo\kit\scripts\build_kit.py resources\logo\source.svg resources\logo\kit\svg
.venv\Scripts\python resources\logo\kit\scripts\make_ico.py resources\logo\kit\svg\kodama-logo-on-dark.svg resources\logo\kit\svg\kodama-logo-small.svg resources\logo\kit\icons\kodama.ico
.venv\Scripts\python resources\logo\kit\scripts\render_kit.py resources\logo\kit
.venv\Scripts\python resources\logo\kit\scripts\make_logo_h.py resources\logo\kit\svg\kodama-logo-small.svg src\ui\logo.h
```

`build_kit.py` finds the drawing's parts by their ids in `source.svg` (`path5`, `ellipse18` and so on), so keep
those when editing: Inkscape does, unless a part is deleted and drawn again.

The app tile (`icons/web/kodama-logo-app-icon.svg`), the maskable icon and `site.webmanifest` were made once with
the logo-design skill's `export_variants.py` (tile `#F7F4EE`); `render_kit.py` re-renders the rest from them.
`kit-overview.png` isn't remade by these.

## Where the app uses it

| File | Used for |
|---|---|
| `icons/kodama.ico` | The Windows app icon: built into `kodama.exe` (`resources/kodama.rc`), and the installer's icon (`installer/kodama.iss`) |
| `svg/kodama-logo-small.svg` | The logo on the main window's title bar, as `src/ui/logo.h` (made by `make_logo_h.py`) |
| `svg/kodama-logo-on-dark.svg` | The Linux icon, installed as `kodama.svg` (`CMakeLists.txt`) |
| `icons/kodama-256.png` | The same as a 256 px PNG, installed as `kodama.png`: the AppImage's icon and its `.DirIcon`, which must be a PNG (`installer/make_appimage.sh`) |
| `svg/kodama-logo.svg`, `svg/kodama-logo-on-dark.svg` | The repository's `README.md`, in light and dark mode |
