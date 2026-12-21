"""Windows .ico of PNG pictures (as make_logo.ps1 writes): the small cut up to SMALL_MAX px, the full mark above."""
import shutil, struct, subprocess, sys, os
INKSCAPE = shutil.which("inkscape") or "inkscape"
full, small, out = sys.argv[1], sys.argv[2], sys.argv[3]
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
SMALL_MAX = 32
tmp = os.path.join(os.path.dirname(out), "_ico"); os.makedirs(tmp, exist_ok=True)
pics = []
for s in SIZES:
    p = os.path.join(tmp, f"{s}.png")
    subprocess.run([INKSCAPE, small if s <= SMALL_MAX else full, "--export-type=png", "--export-background-opacity=0",
                    f"--export-filename={p}", f"--export-width={s}", f"--export-height={s}"], check=True, capture_output=True)
    pics.append((s, open(p, "rb").read()))
head = struct.pack("<HHH", 0, 1, len(pics))
offset = 6 + 16 * len(pics); entries = b""; data = b""
for s, png in pics:
    side = 0 if s >= 256 else s
    entries += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(png), offset)
    offset += len(png); data += png
open(out, "wb").write(head + entries + data)
for f in os.listdir(tmp): os.remove(os.path.join(tmp, f))
os.rmdir(tmp)
print("wrote", out, len(head + entries + data), "bytes")
