#!/usr/bin/env bash
# Regenerate every STL (each in its print orientation: print face at z = 0), the pane template SVG and the
# PNG previews from enclosure.scad. export.sh then makes the 3MF and STEP files from the STLs.
# Usage: hardware/enclosure/render.sh   (OPENSCAD=/path/to/openscad to override)
set -euo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
scad="$dir/enclosure.scad"
oscad=${OPENSCAD:-openscad}
mkdir -p "$dir/stl" "$dir/stl/revb" "$dir/images"

stl() { # name part [extra -D args...]
  local name=$1 part=$2; shift 2
  "$oscad" -q -D "part=\"$part\"" "$@" -o "$dir/stl/$name.stl" "$scad"
}
png() { # name part camera [extra -D args...]
  local name=$1 part=$2 cam=$3 fit="--autocenter --viewall"; shift 3
  [[ $name != button_wedge ]] || fit=""  # a section: the clipping boxes would spoil the automatic fit
  "$oscad" -q -D "part=\"$part\"" "$@" --camera="$cam" $fit \
    --imgsize=1200,800 --colorscheme=Tomorrow -o "$dir/images/$name.png" "$scad"
}

stl body body
stl body_no_jack body -D 'usb_panel="none"'
stl lid lid
stl usb_clamp usb_clamp
stl amps_mount amps_mount
stl amps_mount_rot90 amps_mount -D amps_rot=90
stl amps_mount_8-32_no_grommets amps_mount -D 'amps_screw="8-32"' -D grommets=false
stl button_boot_TPU button_boot
stl button_plunger button_plunger
stl visor visor
stl pane_template pane_template
"$oscad" -q -D 'part="pane_template_2d"' -o "$dir/stl/pane_template.svg" "$scad"

png assembly assembly 0,0,0,65,0,210,0 -D explode=25
png assembly_closed assembly 0,0,0,70,0,200,0
png body body 0,0,0,50,0,25,0
png body_usb_end body 0,0,0,70,0,60,0
png visor assembly 0,0,0,60,0,160,0
png lid_top lid 0,0,0,220,0,20,0
png lid_underside lid 0,0,0,40,0,20,0
png amps_mount amps_mount 0,0,0,45,0,30,0 --render
png assembly_mount assembly 0,0,0,125,0,30,0
png button_parts assembly 0,0,0,75,0,330,0 -D explode=12
png button_wedge button_view 69,9,16,90,0,90,88 --projection=o # section: at rest, clicked
png pane_template pane_template 0,0,0,0,0,0,0
png usb_clamp usb_clamp_view 0,0,0,50,0,320,0
# every exported part as it sits on the build plate, print face down
for p in body lid usb_clamp amps_mount button_boot button_plunger visor; do
  png "print_$p" "$p" 0,0,0,60,0,35,0
done
# Rev B board (hardware/rev-b): the parts that differ, into stl/revb, and two previews
for p in body lid visor button_plunger amps_mount pane_template; do
  "$oscad" -q -D "part=\"$p\"" -D 'board="revb"' -o "$dir/stl/revb/$p.stl" "$scad"
done
png revb_assembly assembly 0,0,0,65,0,210,0 -D explode=25 -D 'board="revb"'
png revb_body body 0,0,0,50,0,25,0 -D 'board="revb"'
echo "rendered into $dir/stl and $dir/images"
