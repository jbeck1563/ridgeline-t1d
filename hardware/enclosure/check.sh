#!/usr/bin/env bash
# Interference test: every pair below must not overlap (OpenSCAD reports an empty object).
# Then a print test: stl/lid.stl, as exported, must have no overhang that needs support.
# Usage: hardware/enclosure/check.sh   (OPENSCAD=/path/to/openscad to override)
set -euo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
oscad=${OPENSCAD:-openscad}
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
check() { # label scad-expression
  printf 'include <%s>\npart = "none";\n%s\n' "$dir/enclosure.scad" "$2" > "$tmp/t.scad"
  out=$("$oscad" -o "$tmp/t.stl" "$tmp/t.scad" 2>&1 || true)
  if grep -q 'Current top level object is empty' <<<"$out"; then
    echo "ok    $1"
  else
    echo "FAIL  $1"; fail=1
  fi
}
check "body vs closed lid"        'intersection() { body(); translate([0, 0, body_h]) lid(); }'
check "body vs board + battery"   'intersection() { body(); board_envelope(); }'
check "lid vs board"              'intersection() { translate([0, 0, body_h]) lid(); board_envelope(); }'
check "plunger vs body"           'intersection() { body(); place_plunger(); }'
check "plunger vs board"          'intersection() { place_plunger(); board_envelope(); }'
check "plunger vs lid"            'intersection() { translate([0, 0, body_h]) lid(); place_plunger(); }'
check "boot vs body"              'intersection() { body(); place_boot(); }'
check "adapter vs body"           'intersection() { body(); translate([0, 0, -0.01]) mount_adapter(); } // faces touch at z = 0'
check "USB-end pads vs body"      'intersection() { body(); usb_pads(); }'
check "USB-end pads vs board"     'intersection() { usb_pads(); board_envelope(); }'
check "USB-end pads vs lid"       'intersection() { translate([0, 0, body_h]) lid(); usb_pads(); }'
python3 "$dir/overhang.py" "$dir/stl/lid.stl" || fail=1
exit $fail
