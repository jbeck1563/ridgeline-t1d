#!/usr/bin/env bash
# Print files for the E290 (Rev A) case, from the STLs render.sh made: per part a 3MF (print orientation,
# centred on the 256 mm P1S plate) and a STEP (FreeCAD, faceted from the STL), plus the pane template SVG.
# Usage: hardware/enclosure/export.sh <dest-dir>
#   FREECADCMD=/path/to/freecadcmd for the STEP files (a Windows freecadcmd.exe works from WSL); no FreeCAD, no STEP.
set -euo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
dest=${1:?usage: export.sh <dest-dir>}
parts=(body body_no_jack lid usb_clamp mount_adapter amps_base amps_base_8-32_no_grommets button_boot_TPU
       button_plunger visor pane_template pane_spacer)
mkdir -p "$dest"
stls=(); for p in "${parts[@]}"; do stls+=("$dir/stl/$p.stl"); done
python3 "$dir/stl_to_3mf.py" "$dest" "${stls[@]}"
cp "$dir/stl/pane_template.svg" "$dest/"

fc=${FREECADCMD:-freecadcmd}
if ! command -v "$fc" >/dev/null 2>&1; then echo "no FreeCAD ($fc): STEP files skipped"; exit 0; fi
path() { if [[ $fc == *.exe ]]; then wslpath -w "$1"; else printf '%s' "$1"; fi; }  # a Windows FreeCAD needs Windows paths
sep=/; [[ $fc == *.exe ]] && sep='\'
pairs=""
for p in "${parts[@]}"; do pairs+="(r'$(path "$dir/stl/$p.stl")', r'$(path "$dest")$sep$p.step'),"; done
"$fc" -c "
import Mesh, Part
for src, dst in [$pairs]:
    mesh = Mesh.Mesh(src)
    shell = Part.Shape(); shell.makeShapeFromMesh(mesh.Topology, 0.01)
    solid = Part.makeSolid(shell).removeSplitter()  # merges the coplanar facets into flat faces
    assert solid.isValid() and solid.Volume > 0, src
    solid.exportStep(dst)
" >/dev/null
for p in "${parts[@]}"; do [ -s "$dest/$p.step" ] || { echo "STEP export failed for $p"; exit 1; }; done
echo "3MF and STEP files in $dest"
