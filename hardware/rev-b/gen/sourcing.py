"""Where each Rev B part is bought. Keyed by manufacturer part number (design.py MPN).

mouser: Mouser PN (checked 2026-12-21 through Findchips' live Mouser rows; mouser.com and digikey.com refused
        automated reads, so no DigiKey PN is given: search DigiKey by the MPN).
lcsc:   LCSC PN of the exact MPN (checked on jlcpcb.com/partdetail). '' = not stocked by LCSC.
cls:    JLCPCB class of the exact MPN: Basic, Extended, or none (not at JLC).
basic:  LCSC PN of a JLC Basic part with the same value, package, tolerance and equal or better rating, for an
        assembler that prefers Basic parts. Never for a no-substitution part.
alt:    a second orderable MPN (Mouser PN in brackets) when the first was out of stock at Mouser.
why:    why the part is Extended / consigned (ORDERING.md quotes it).
height: body height in mm, for parts over 3 mm (the enclosure models these).
"""

S = {}


def s(mpn, mouser, lcsc, cls, basic='', alt='', why='', height=None):
    S[mpn] = dict(mouser=mouser, lcsc=lcsc, cls=cls, basic=basic, alt=alt, why=why, height=height)


RES_WHY = 'JLC Basic resistors are UNI-ROYAL: the Basic column gives the equivalent'
# resistors (Yageo RC series, 1 %)
s('RC0402FR-0710KL', '603-RC0402FR-0710KL', 'C60490', 'Extended', 'C25744', why=RES_WHY)
s('RC0402FR-07100KL', '603-RC0402FR-07100KL', 'C60491', 'Extended', 'C25741', why=RES_WHY)
s('RC0402FR-071ML', '603-RC0402FR-071ML', 'C138033', 'Extended', 'C26083', why=RES_WHY)
s('RC0402FR-07100RL', '603-RC0402FR-07100RL', 'C106232', 'Extended', 'C25076', why=RES_WHY)
s('RC0402FR-075K1L', '603-RC0402FR-075K1L', 'C105872', 'Extended', 'C25905', why=RES_WHY)
s('RC0603FR-072R2L', '603-RC0603FR-072R2L', 'C112307', 'Extended', 'C22939', why=RES_WHY)
s('RC1206FR-0747RL', '603-RC1206FR-0747RL', 'C137268', 'Extended',
  why='no Basic 47R 1206 (charge resistor: 1206 for the 90 mA inrush into C1)')
s('RC0402FR-0749K9L', '603-RC0402FR-0749K9L', 'C137969', 'Extended', alt='ERJ-2RKF4992X (667-ERJ-2RKF4992X)',
  why='no Basic 49.9k; sets the TPL5010 watchdog interval (47k would cut it to about 6.3 min, too close '
      'to the 6 min cold refresh gap)')
s('RC0402FR-07499RL', '603-RC0402FR-07499RL', 'C137970', 'Extended',
  why='no Basic 499R; sets the BQ25185 charge current (601 mA)')
s('RC0402FR-0713KL', '603-RC0402FR-0713KL', 'C138057', 'Extended',
  why='no Basic 13k; sets the BQ25185 4.2 V / 1.1 A ILIM-VSET point')
# capacitors (Samsung)
s('CL05B102KB5NNNC', '187-CL05B102KB5NNNC', 'C14442', 'Extended', 'C1523', why='Samsung MPN not Basic: Basic equivalent given')
s('CL05B104KO5NNNC', '187-CL05B104KO5NNNC', 'C1525', 'Basic', alt='GRM155R71C104KA88D (81-GRM155R71C104KA88)')
s('CL05A105KA5NQNC', '187-CL05A105KA5NQNC', 'C52923', 'Basic')
s('CL10A105KA8NNNC', '187-CL10A105KA8NNNC', 'C5673', 'Extended', 'C15849',
  why='25 V Samsung MPN not Basic: Basic equivalent is the 50 V CL10A105KB8NNNC')
s('CL10A106KP8NNNC', '187-CL10A106KP8NNNC', 'C19702', 'Basic')
s('CL21A475KAQNNNE', '187-CL21A475KAQNNNE', 'C1779', 'Basic')
s('CL21A226MAQNNNE', '', 'C45783', 'Basic', alt='GRM21BR61A226ME51L (81-GRM21BR61A226ME1L), 10 V is enough on 3V3')
# semiconductors, modules, connectors
s('ESP32-S3-MINI-1-N8', '356-ESP32S3MINI1N8', 'C2913206', 'Extended', why='module (never Basic)')
s('BQ25185DLHR', '595-BQ25185DLHR', 'C19725033', 'Extended', why='charger IC with power path (no Basic equivalent)')
s('TPS63031DSKR', '595-TPS63031DSKR', 'C15516', 'Extended', why='buck-boost IC (no Basic equivalent)')
s('TPL5010DDCR', '595-TPL5010DDCR', 'C473912', 'Extended', why='nano-power watchdog (no Basic equivalent)')
s('TPS22917DBVR', '595-TPS22917DBVR', 'C2681320', 'Extended', why='panel load switch, 0.5 uA quiescent (no Basic equivalent)')
s('LM66100DCKR', '595-LM66100DCKR', 'C2869734', 'Extended', why='ideal diode for the supercap (no Basic equivalent)')
s('MAX17048G+T10', '700-MAX17048G+T10', 'C2682616', 'Extended', why='fuel gauge (no Basic equivalent)')
s('USBLC6-2SC6', '511-USBLC6-2SC6', 'C7519', 'Extended', why='USB ESD array (brand part; no checked Basic equivalent)')
s('SMF12A', '576-SMF12A', 'C207255', 'Extended', why='VBUS TVS, 12 V standoff (brand part)')
s('DMG2305UX-13', '621-DMG2305UX-13', 'C144153', 'Extended', why='battery reverse-protection P-FET, 52 mOhm at 2.5 V gate')
s('2N7002BK,215', '771-2N7002BK215', 'C282405', 'Extended', why='logic N-FET (brand part, ESD-protected gate)')
s('SI1308EDL-T1-GE3', '78-SI1308EDL-T1-GE3', 'C469327', 'Extended', why='panel boost switch, from the panel reference')
s('MBR0530T1G', '863-MBR0530T1G', 'C82046', 'Extended', why='Schottky (brand part)')
s('NCP15XH103F03RC', '81-NCP15XH103F03RC', 'C77131', 'Extended', why='NTC: the firmware table is for this B-value')
s('SKRTLAE010', '688-SKRTLA', 'C110293', 'Extended', why='side-push switch the case button presses', height=None)
s('FH12-24S-0.5SH(55)', '798-FH12-24S-0.5SH55', 'C202112', 'Extended',
  why='panel FPC connector (mates the GDEY029T94 tail); JLCPCB had 0: it places the XUNPU part on J3\'s dual land (JLC below)')
s('S2B-PH-SM4-TB(LF)(SN)', '306-S2BPHSM4TBLFSN', 'C295747', 'Extended',
  why='battery socket (mates the pack plug); JLCPCB had 0: it places the XUNPU PH clone (JLC below)',
  height=6.0)
s('USB4105-GF-A', '640-USB4105-GF-A', 'C3020560', 'Extended',
  why='USB-C receptacle at Mouser; JLCPCB had 5: it places the -120 stake variant (JLC below)', height=3.3)
s('VLS3012HBX-1R5M', '810-VLS3012HBX-1R5M', 'C307871', 'Extended',
  why='1.5 uH, Isat 4.4 A, 67 mOhm; JLCPCB had 40: it places the Sunlord SWPA3015S1R5MT (JLC below)')
s('SWPA5040S470MT', '', 'C86617', 'Extended',
  alt='SRN5040-470M (652-SRN5040-470M), Bourns 47 uH 0.9 A 5040: check its land against the 1.4 x 4.2 mm pads first',
  why='panel boost inductor from the panel reference; Sunlord is only at LCSC', height=4.0)
s('PHV-5R4V155-R', '504-PHV-5R4V155-R', '', 'none',
  why='1.5 F hold-up supercap, leaded: not at LCSC; consign or hand-solder', height=9.0)
s('TC2030-NL', '', '', 'none', why='footprint only (Tag-Connect pads, nothing fitted)')

# JLCPCB assembly (jlcpcb.py): where JLCPCB cannot place the exact MPN from stock, the LCSC part it places instead.
# Checked on jlcpcb.com/partdetail on 2026-12-22 (stock at JLCPCB in brackets; the exact part first):
#   (LCSC PN, MPN placed, why it fits)
JLC = {
    'USB4105-GF-A': ('C5184243', 'USB4105-GF-A-120',
                     'GCT USB4105-GF-A with the 1.20 mm shell stake (blank = 0.95 mm, GCT ordering grid): same land and '
                     'contacts. C3020560 had 5 (pre-order 23 days), C5184243 3,958'),
    'S2B-PH-SM4-TB(LF)(SN)': ('C3029440', 'WAFER-PH2.0-2PWB',
                              'XUNPU JST-PH SMD right-angle header, mates the same PH plug. Land per its drawing: pads '
                              '1.0 x 3.5 at 2.0 mm, nails 1.5 x 3.5 centred 3.35 mm out and 5.70 mm back (J2 land: '
                              '1.5 x 3.4, 3.35, 5.75). JST C295747 had 0, C3029440 252,178'),
    'FH12-24S-0.5SH(55)': ('C2856805', 'FPC-05F-24PH20',
                           'XUNPU 24-pin 0.5 mm bottom-contact flip-lock FPC, 2.0 mm high: J3 is a dual land '
                           '(customlib.fpc_dual_footprint) that takes it or the Hirose. Hirose C202112 had 0, '
                           'C2856805 51,214'),
    'VLS3012HBX-1R5M': ('C83434', 'SWPA3015S1R5MT',
                        'Sunlord 1.5 uH, the part L1\'s land (L_Sunlord_SWPA3015S) is drawn for. Isat 2.30 A min, '
                        'DCR 65 mOhm max (Sunlord SWPA3015S data sheet); the TPS63031 needs 1.71 A (1.3 A max average '
                        'switch limit + 0.12 A half ripple at 1.8 V in, + 20 % per TI). TDK C307871 had 40, C83434 12,124'),
}
