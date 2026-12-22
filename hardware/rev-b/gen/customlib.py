"""Project symbols and footprints that KiCad 9's libraries lack (from the manufacturers' data sheets)."""
import re
import uuid

NS = uuid.NAMESPACE_URL


def U(key):
    return str(uuid.uuid5(NS, 'endo-reader-revb/lib/' + key))


def _pin(num, name, x, y, ang, etype='passive'):
    return (f'(pin {etype} line (at {x} {y} {ang}) (length 2.54) '
            f'(name "{name}" (effects (font (size 1.27 1.27)))) '
            f'(number "{num}" (effects (font (size 1.27 1.27)))))')


def _ic(name, left, right, fp, ds, desc, half_w=7.62):
    """Box symbol: left/right are [(num, name)] top to bottom; all pins passive (nets are checked by design.py)."""
    n = max(len(left), len(right))
    top = (n - 1) * 1.27
    pins = [_pin(num, nm, -half_w - 2.54, round(top - i * 2.54, 2), 0) for i, (num, nm) in enumerate(left)]
    pins += [_pin(num, nm, half_w + 2.54, round(top - i * 2.54, 2), 180) for i, (num, nm) in enumerate(right)]
    y0, y1 = top + 2.54, top - (n - 1) * 2.54 - 2.54
    props = [('Reference', 'U', 0, y0 + 2.54, False), ('Value', name, 0, y1 - 2.54, False),
             ('Footprint', fp, 0, y1 - 5.08, True), ('Datasheet', ds, 0, y1 - 7.62, True),
             ('Description', desc, 0, y1 - 10.16, True)]
    ptxt = ''.join(f'(property "{k}" "{v}" (at {x} {round(y, 2)} 0) (effects (font (size 1.27 1.27)){" (hide yes)" if h else ""}))'
                   for k, v, x, y, h in props)
    return (f'(symbol "{name}" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes) {ptxt} '
            f'(symbol "{name}_0_1" (rectangle (start {-half_w} {round(y0, 2)}) (end {half_w} {round(y1, 2)}) '
            f'(stroke (width 0.254) (type default)) (fill (type background)))) '
            f'(symbol "{name}_1_1" {" ".join(pins)}))')


def symbol(name):
    if name == 'BQ25185':
        # TI SLUSES5 (BQ25185) Figure 4-1, DLH WSON-10: thermal pad = GND
        return _ic('BQ25185', [('10', 'IN'), ('4', '~{CE}'), ('7', 'ILIM/VSET'), ('8', 'ISET'), ('6', 'TS/MR')],
                   [('1', 'SYS'), ('2', 'BAT'), ('9', 'STAT1'), ('3', 'STAT2'), ('5', 'GND'), ('11', 'EP')],
                   'Package_DFN_QFN:Texas_DLH0010A_WSON-10-1EP_2.2x2mm_P0.4mm_EP0.9x1.5mm',
                   'https://www.ti.com/lit/gpn/bq25185', '1-cell Li-ion linear charger with power path, 1 A, WSON-10')
    if name == 'MAX17048':
        # Analog Devices MAX17048/9 data sheet, TDFN-8 2x2 pin configuration: EP = GND
        return _ic('MAX17048', [('3', 'VDD'), ('2', 'CELL'), ('1', 'CTG'), ('6', 'QSTRT')],
                   [('8', 'SDA'), ('7', 'SCL'), ('5', '~{ALRT}'), ('4', 'GND'), ('9', 'EP')],
                   'Package_DFN_QFN:TDFN-8-1EP_2x2mm_P0.5mm_EP0.8x1.2mm',
                   'https://www.analog.com/media/en/technical-documentation/data-sheets/MAX17048-MAX17049.pdf',
                   '1-cell ModelGauge fuel gauge, I2C 0x36, TDFN-8')
    raise KeyError(name)


def supercap_footprint():
    """Eaton PHV-5R4V155-R laid flat on the board: 0.5 mm leads at 11.8 mm pitch (Eaton TD 4403, Sept 2024),
    bent 90 degrees 2 mm from the body. Body 22.0 x 17.3 x 9.0 mm max, origin = pin 1 (+)."""
    body_l, body_w, bend = 22.0, 17.3, 2.0
    x1 = -bend                 # body end nearest the leads
    x0 = x1 - body_l
    yc = 11.8 / 2               # leads centred on the body
    yb0, yb1 = yc - body_w / 2, yc + body_w / 2

    def line(a, b, layer, w):
        return (f'(fp_line (start {a[0]:.2f} {a[1]:.2f}) (end {b[0]:.2f} {b[1]:.2f}) (stroke (width {w}) (type solid)) '
                f'(layer "{layer}") (uuid "{U("sc" + layer + str(a) + str(b))}"))')

    def rect(xa, ya, xb, yb, layer, w):
        return ' '.join([line((xa, ya), (xb, ya), layer, w), line((xb, ya), (xb, yb), layer, w),
                         line((xb, yb), (xa, yb), layer, w), line((xa, yb), (xa, ya), layer, w)])
    pads = [f'(pad "1" thru_hole rect (at 0 0) (size 1.8 1.8) (drill 1.0) (layers "*.Cu" "*.Mask") (uuid "{U("scp1")}"))',
            f'(pad "2" thru_hole circle (at 0 11.8) (size 1.8 1.8) (drill 1.0) (layers "*.Cu" "*.Mask") (uuid "{U("scp2")}"))']
    gfx = [rect(x0, yb0, x1, yb1, 'F.Fab', 0.1), rect(x0 - 0.12, yb0 - 0.12, x1 + 0.12, yb1 + 0.12, 'F.SilkS', 0.12),
           rect(x0 - 0.5, yb0 - 0.5, 1.4, yb1 + 0.5, 'F.CrtYd', 0.05),
           line((1.6, -1.6), (2.6, -1.6), 'F.SilkS', 0.15), line((2.1, -2.1), (2.1, -1.1), 'F.SilkS', 0.15)]
    return (f'(footprint "Eaton_PHV-5R4V155_Horizontal" (version 20241229) (generator "endo-reader-gen") (layer "F.Cu") '
            f'(descr "Eaton PHV-5R4V155-R 1.5 F 5.4 V supercap laid flat, leads bent down 2 mm from the body, P11.8 mm, '
            f'body 22.0x17.3x9.0 mm max (Eaton Technical Data 4403)") (tags "supercapacitor EDLC Eaton PHV") '
            f'(property "Reference" "REF**" (at {x0 + 3:.2f} {yb0 - 1.2:.2f} 0) (layer "F.SilkS") (uuid "{U("scref")}") '
            f'(effects (font (size 1 1) (thickness 0.15)))) '
            f'(property "Value" "PHV-5R4V155-R" (at {(x0 + x1) / 2:.2f} {yc:.2f} 0) (layer "F.Fab") (uuid "{U("scval")}") '
            f'(effects (font (size 1 1) (thickness 0.15)))) '
            f'(attr through_hole) ' + ' '.join(gfx) + ' ' + ' '.join(pads) + ')')


FPC_DUAL = 'FPC_0.5mm_24P_Hirose-FH12_XUNPU-FPC-05F_Dual'


def fpc_dual_footprint(fpdir='/usr/share/kicad/footprints'):
    """KiCad's Hirose FH12-24S-0.5SH land with each fitting-nail pad grown to also cover the XUNPU FPC-05F-24PH20
    land (LCSC C2856805, stocked at JLCPCB). Signal pads are FH12's (0.3 x 1.3 at 0.5 mm, XUNPU asks 0.3 x 1.25),
    so the routed board keeps its tracks. Nail pads, footprint frame (pin row at y = -1.85, nails towards +y):
      FH12 (Hirose drawing): 1.8 x 2.2 at x +-7.65, y 1.4         -> x 6.75..8.55, y 0.30..2.50
      XUNPU (drawing FPC-05F-NPH20): 2.0 x 2.5, outer edge 2.69 beyond pin 1/24, 0.70 below the signal pads
                                                                   -> x 6.44..8.44, y -0.525..1.975
      union: x 6.44..8.55, y -0.525..2.50 -> 2.11 x 3.025 at x +-7.495, y 0.9875"""
    src = open(f'{fpdir}/Connector_FFC-FPC.pretty/Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal.kicad_mod').read()
    src = src.replace('"Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal"', f'"{FPC_DUAL}"')
    src = re.sub(r'\(descr "[^"]*"\)', '(descr "24-pin 0.5 mm bottom-contact FPC connector, dual land: Hirose FH12-24S-0.5SH(55) '
                 'or XUNPU FPC-05F-24PH20 (nail pads cover both data sheet lands; signal pads as FH12)")', src)
    n = src.count('(pad "MP"')
    assert n == 2, n
    for x in ('-7.65', '7.65'):
        old = f'(pad "MP" smd rect\n\t\t(at {x} 1.4)\n\t\t(size 1.8 2.2)'
        assert old in src, old
        src = src.replace(old, f'(pad "MP" smd rect\n\t\t(at {float(x) / 7.65 * 7.495:g} 0.9875)\n\t\t(size 2.11 3.025)')
    # silk beside each nail stops 0.2 mm short of the grown pad
    assert src.count('(end -7.65 0.04)') == 1 and src.count('(end 7.65 0.04)') == 1
    return src.replace('(end -7.65 0.04)', '(end -7.65 -0.73)').replace('(end 7.65 0.04)', '(end 7.65 -0.73)')
