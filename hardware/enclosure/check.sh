#!/usr/bin/env bash
# Interference test: every pair below must not overlap (OpenSCAD reports an empty object).
# Both board variants (E290 and Rev B). Then a print test: the exported lid and visor STLs of both variants
# (stl/ and stl/revb/) must have no overhang that needs support.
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
  check "adapter vs body"           'intersection() { body(); translate([0, 0, -0.01]) mount_adapter(); } // faces touch at z = 0'
  check "USB jack + plug vs body"   'intersection() { body(); usb_jack(); }'
  check "USB jack + plug vs board"  'intersection() { usb_jack(); board_envelope(); }'
  check "USB jack + plug vs lid"    'intersection() { translate([0, 0, body_h]) lid(); usb_jack(); }'
  check "desiccant vs body"         'intersection() { body(); desiccant(); }'
  check "desiccant vs board"        'intersection() { desiccant(); board_envelope(); }'
  check "desiccant vs USB jack"     'intersection() { desiccant(); usb_jack(); }'
  check "visor vs body"             'visor_preload = -0.1; intersection() { body(); place_visors(); }'
  check "visor vs lid"              'visor_preload = -0.1; intersection() { translate([0, 0, body_h]) lid(); place_visors(); }'
  if [ "$variant" = e290 ]; then # Rev B has no USB-end pads (the lid clamps its corners) and no hold-up bay (C1 is on the board)
    check "USB-end pads vs body"      'intersection() { body(); usb_pads(); }'
    check "USB-end pads vs board"     'intersection() { usb_pads(); board_envelope(); }'
    check "USB-end pads vs lid"       'intersection() { translate([0, 0, body_h]) lid(); usb_pads(); }'
    check "hold-up bay vs body"       'intersection() { body(); holdup_bay(); }'
    check "hold-up bay vs board"      'intersection() { holdup_bay(); board_envelope(); }'
    check "hold-up bay vs USB jack"   'intersection() { holdup_bay(); usb_jack(); }'
  else # the lid must still clamp the board: lowered 0.02, it meets the board's corners
    if empty "$(run 'intersection() { translate([0, 0, body_h - 0.01]) lid(); translate([0, 0, 0.01]) board_envelope(); }')"; then
      echo "FAIL  $variant  lid does not reach the board corners"; fail=1
    else echo "ok    $variant  lid clamps the board corners"; fi
  fi
done
python3 "$dir/overhang.py" "$dir/stl/lid.stl" "$dir/stl/visor.stl" "$dir/stl/revb/lid.stl" "$dir/stl/revb/visor.stl" || fail=1
exit $fail
