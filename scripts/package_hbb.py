#!/usr/bin/env python3
"""Create a correctly rooted Homebrew Channel ZIP."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile
root=Path(__file__).resolve().parents[1]
app=root/"release"/"staging"/"WiiChannelCreator"
required=("boot.dol","meta.xml","icon.png")
missing=[name for name in required if not (app/name).is_file()]
if missing: raise SystemExit("Missing release files: "+", ".join(missing))
png=(app/"icon.png").read_bytes()
if png[:8]!=b"\\x89PNG\\r\\n\\x1a\\n" or int.from_bytes(png[16:20],"big")!=128 or int.from_bytes(png[20:24],"big")!=48:
    raise SystemExit("icon.png must be a valid 128x48 PNG")
if (app/"boot.dol").stat().st_size<1024: raise SystemExit("boot.dol is too small; refusing to package")
out=root/"release"/"WiiChannelCreator-HBC.zip"
with ZipFile(out,"w",ZIP_DEFLATED,compresslevel=9) as z:
    for f in sorted(app.rglob("*")):
        if f.is_file(): z.write(f,Path("WiiChannelCreator")/f.relative_to(app))
print(out)
