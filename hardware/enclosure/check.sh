#!/usr/bin/env bash
# Interference test: every pair below must not overlap (OpenSCAD reports an empty object).
# Both board variants (E290 and Rev B). Then a print test: every exported
# STL of both variants (stl/ and stl/revb/), as exported, must print without support (overhang.py).
# Usage: hardware/enclosure/check.sh   (OPENSCAD=/path/to/openscad to override)
set -euo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
oscad=${OPENSCAD:-openscad}
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
run() { # scad-expression -> OpenSCAD output, for board variant $variant. The source is inlined, not included,
  # so an OpenSCAD that cannot read this path (a Windows build under WSL) cannot turn every test into an empty pass.
  { cat "$dir/enclosure.scad"; printf '\npart = "none";\nboard = "%s";\n%s\n' "$variant" "$1"; } > "$tmp/t.scad"
  "$oscad" -o "$tmp/t.stl" "$tmp/t.scad" 2>&1 || true
}
empty() { grep -q 'Current top level object is empty' <<<"$1" && ! grep -qE '^(ERROR|WARNING: Can.t open)' <<<"$1"; }
check() { # label scad-expression
  if empty "$(run "$2")"; then echo "ok    $variant  $1"; else echo "FAIL  $variant  $1"; fail=1; fi
}
touches() { # label scad-expression: the pair must overlap (the test moves one part by a hair, or to its end position)
  # only a rendered solid counts: an OpenSCAD error must not pass
  if grep -q 'Top level object is a 3D object' <<<"$(run "$2")"; then echo "ok    $variant  $1"; else echo "FAIL  $variant  $1"; fail=1; fi
}
for variant in e290 revb; do
  # self-test: a real overlap must be reported, or every "ok" below means nothing
  if empty "$(run 'intersection() { body(); translate([0, 0, body_h - 1]) lid(); }')"; then
    echo "FAIL  $variant  self-test: a known overlap was not detected (check OpenSCAD and the file path)"; exit 1
  fi
  check "body vs closed lid"        'intersection() { body(); translate([0, 0, body_h]) lid(); }'
  check "body vs board + battery"   'intersection() { body(); board_envelope(); }'
  check "lid vs board"              'intersection() { translate([0, 0, body_h]) lid(); board_envelope(); }'
  check "plunger vs body"           'intersection() { body(); place_plunger(); }'
  check "plunger vs board"          'intersection() { place_plunger(); board_envelope(); }'
  check "plunger vs lid"            'intersection() { translate([0, 0, body_h]) lid(); place_plunger(); }'
  check "boot vs body"              'intersection() { body(); place_boot(); }'
  check "AMPS mount vs body"        'intersection() { body(); translate([0, 0, -0.01]) amps_mount(); } // faces touch at z = 0'
  check "USB jack + plug vs body"   'intersection() { body(); usb_jack(); }'
  check "USB jack + plug vs board"  'intersection() { usb_jack(); board_envelope(); }'
  check "USB jack + plug vs lid"    'intersection() { translate([0, 0, body_h]) lid(); usb_jack(); }'
  check "desiccant vs body"         'intersection() { body(); desiccant(); }'
  check "desiccant vs board"        'intersection() { desiccant(); board_envelope(); }'
  check "desiccant vs lid"          'intersection() { translate([0, 0, body_h]) lid(); desiccant(); }'
  check "desiccant vs USB jack"     'intersection() { desiccant(); usb_jack(); }'
  check "visor vs body"             'visor_preload = -0.1; intersection() { body(); place_visors(); }'
  check "visor vs lid"              'visor_preload = -0.1; intersection() { translate([0, 0, body_h]) lid(); place_visors(); }'
  check "visor vs lid screw heads"  'visor_preload = -0.1; intersection() { lid_screws(); place_visors(); }'
  check "pane vs lid"               'intersection() { translate([0, 0, body_h]) lid(); pane(); }'
  check "pane vs body"              'intersection() { body(); pane(); }'
  check "pane vs board"             'intersection() { pane(); board_envelope(); }'
  check "lid screws vs body"        'intersection() { body(); lid_screws(); } // the tips must not bottom out'
  check "lid screws vs lid"         'intersection() { translate([0, 0, body_h]) lid(); lid_screws(); }'
  check "mount screws vs body"      'intersection() { body(); mount_screws(); } // the tips must not bottom out'
  touches "mount screws reach 5 mm into the inserts" 'intersection() { translate([-10, -10, 4.9]) cube(200); mount_screws(); }'
  check "lanyard cord vs case"      'intersection() { union() { body(); translate([0, 0, body_h]) lid(); amps_mount(); mount_bar(); } lanyard(); }'
  check "mount bar vs body"         'intersection() { body(); translate([0, 0, -0.01]) mount_bar(); } // faces touch at z = 0'
  check "bar screws vs body"        'intersection() { body(); bar_screws(); }'
  check "bar screws vs bar"         'intersection() { mount_bar(); translate([0, 0, -0.01]) bar_screws(); }'
  touches "bar screws reach 5 mm into the case inserts" 'intersection() { translate([-10, -10, 4.9]) cube(200); bar_screws(); }'
  check "mount screws vs bar"       'intersection() { mount_bar(); mount_screws(); }'
  touches "USB-end mount screws reach 5 mm into the bar" 'intersection() { translate([mid_x, -10, 4.9 - bar_t]) cube(200); mount_screws(); }'
  check "XCDBP vs mount screws and hex key" 'intersection() { xcdbp(); union() { mount_screws(); mount_keys(); } }'
  touches "self-test: the XCDBP covers the USB-end case screws" 'intersection() { xcdbp(); for (p = usb_ins) m3_up(p, -mount_t, screw_l); }'
  for v in "" 'amps_pattern = "landscape_M4";' "grommets = false;"; do
    check "mount screws vs AMPS mount (${v:-default})" "$v intersection() { amps_mount(); translate([0, 0, -0.01]) mount_screws(); } // heads sit on the plate"
    check "bar vs AMPS mount (${v:-default})"          "$v intersection() { amps_mount(); translate([0, 0, 0.01]) mount_bar(); } // the bar lies on the step"
    check "bar screws vs AMPS mount (${v:-default})"   "$v intersection() { amps_mount(); bar_screws(); }"
    check "AMPS screws vs AMPS mount (${v:-default})"  "$v intersection() { amps_mount(); amps_screws(0.01); }"
    check "AMPS screws vs case, grommets squashed (${v:-default})" "$v intersection() { body(); amps_screws(grommets ? grommet_squash : 0); }"
    check "AMPS screws vs mount screws and bar (${v:-default})" "$v intersection() { union() { mount_screws(); bar_screws(); mount_bar(); } amps_screws(0); }"
  done
  if [ "$variant" = e290 ]; then # Rev B has no USB-end pads (the lid clamps its corners) and no hold-up bay (C1 is on the board)
    check "USB-end clamp vs body"     'intersection() { body(); usb_clamp(); }'
    check "USB-end clamp vs board"    'intersection() { translate([0, 0, 0.01]) usb_clamp(); board_envelope(); } // its feet sit on the PCB'
    check "USB-end clamp vs lid"      'intersection() { translate([0, 0, body_h]) lid(); usb_clamp(); }'
    check "USB-end clamp vs pane"     'intersection() { translate([0, 0, -0.01]) usb_clamp(); pane(); } // the pane sits on it'
    check "USB-end clamp vs USB jack" 'intersection() { usb_clamp(); usb_jack(); }'
    check "USB-end clamp vs hold-up"  'intersection() { usb_clamp(); holdup_bay(); }'
    check "USB-end clamp vs desiccant" 'intersection() { usb_clamp(); desiccant(); }'
    # GPIO21 button wedge. Under load the rod rests on the guide shelf, tol below the middle of its hole.
    u='btn_x[btn_i]'
    check "wedge at rest, rod raised by its play, vs board and button" 'intersection() { place_plunger(0, -tol * sqrt(2)); board_envelope(); }'
    check "wedge at rest vs hold-up"  'intersection() { place_plunger(); holdup_bay(); }'
    check "wedge at the click vs switch body"  "intersection() { place_plunger(btn_click, tol); button_body($u); }"
    check "wedge at the click vs pressed actuator" "intersection() { place_plunger(btn_click - 0.02, tol); button_actuator($u, btn_travel); }"
    touches "wedge clicks the button at btn_click" "intersection() { place_plunger(btn_click + 0.02, tol); button_actuator($u, btn_travel); }"
    touches "full stroke lifts the actuator 0.2 past its travel" "intersection() { place_plunger(btn_stroke, tol); button_actuator($u, btn_travel + 0.2); }"
    for push in 0 btn_click btn_stroke; do
      check "wedge pushed $push vs body"  "intersection() { body(); place_plunger($push, tol - 0.01); } // it slides on the shelf"
      check "wedge pushed $push vs board, battery, other buttons" "intersection() { place_plunger($push); board_envelope(false); }"
      check "wedge pushed $push vs lid"   "intersection() { translate([0, 0, body_h]) lid(); place_plunger($push); }"
    done
    touches "tipped by all its play, full stroke still lifts 0.15 past the travel" "intersection() { place_plunger_tipped(btn_stroke); button_actuator($u, btn_travel + 0.15); }"
    touches "hole and shelf stop the rod tipping further" 'intersection() { body(); place_plunger_tipped(btn_stroke, 1); }'
    # the two sources for the button (edge of the actuator from the board edge, height): photos, reference model
    for b in "0.65 2.45" "0.25 2.8"; do
      read -r y h <<<"$b"; a="translate([$u - 1.5, $y, z_pcb_back - $h"
      check "button at y $y, height $h: not pressed at rest" "intersection() { place_plunger(0, tol); $a]) cube([3, 2, 0.5]); }"
      touches "button at y $y, height $h: full stroke, rod tipped, clicks" "intersection() { place_plunger_tipped(btn_stroke); $a + btn_travel]) cube([3, 2, 0.5]); }"
    done
    check "boot nub enters the rod hole"  'intersection() { body(); translate([0, 0.01, 0]) boot_nub(btn_stroke); }'
    touches "wedge shoulders stop the plunger falling out" 'intersection() { body(); place_plunger(-0.5); }'
    touches "lid holds the board down against the button force (FPC end)" 'intersection() { translate([0, 0, body_h - 0.02]) lid(); board_envelope(); }'
    check "hold-up bay vs body"       'intersection() { body(); holdup_bay(); }'
    check "hold-up bay vs board"      'intersection() { holdup_bay(); board_envelope(); }'
    check "hold-up bay vs USB jack"   'intersection() { holdup_bay(); usb_jack(); }'
    check "hold-up bay vs lid"        'intersection() { holdup_bay(); translate([0, 0, body_h]) lid(); }'
    check "hold-up bay vs pane"       'intersection() { holdup_bay(); pane(); }'
    # the clamp must touch: lowered 0.02 it meets the board, raised 0.02 it meets the pane
    for t in 'translate([0, 0, -0.02]) usb_clamp(); board_envelope();' 'translate([0, 0, 0.02]) usb_clamp(); pane();'; do
      if empty "$(run "intersection() { $t }")"; then echo "FAIL  $variant  USB-end clamp does not reach: $t"; fail=1
      else echo "ok    $variant  USB-end clamp reaches: $t"; fi
    done
  else # the lid must still clamp the board: lowered 0.02, it meets the board's corners
    if empty "$(run 'intersection() { translate([0, 0, body_h - 0.01]) lid(); translate([0, 0, 0.01]) board_envelope(); }')"; then
      echo "FAIL  $variant  lid does not reach the board corners"; fail=1
    else echo "ok    $variant  lid clamps the board corners"; fi
  fi
done
python3 "$dir/overhang.py" "$dir"/stl/*.stl "$dir"/stl/revb/*.stl || fail=1
exit $fail
