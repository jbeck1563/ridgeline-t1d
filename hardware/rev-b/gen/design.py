"""Dirt bike reader Rev B: parts and nets. Single source for the schematic, board, BOM and checks.

Board frame (KiCad coordinates = enclosure coordinates, see hardware/enclosure/enclosure.scad):
x along the board, 0 = display FPC end; y across, 0 = button (rider) edge; components on F.Cu,
which faces the back of the case; the e-paper panel is bonded to B.Cu (the display side).
"""

PARTS = []


def P(ref, lib, value, fp, pins, mpn='', mfr='', desc='', group='misc', nc=(), dnp=False, bom=True, nosub=False):
    PARTS.append(dict(ref=ref, lib=lib, value=value, fp=fp, pins=pins, mpn=mpn, mfr=mfr, desc=desc,
                      group=group, nc=list(nc), dnp=dnp, bom=bom, nosub=nosub))


RFP = {'0402': 'Resistor_SMD:R_0402_1005Metric', '0603': 'Resistor_SMD:R_0603_1608Metric',
       '1206': 'Resistor_SMD:R_1206_3216Metric'}
CFP = {'0402': 'Capacitor_SMD:C_0402_1005Metric', '0603': 'Capacitor_SMD:C_0603_1608Metric',
       '0805': 'Capacitor_SMD:C_0805_2012Metric'}
# Yageo code for a value: 10k -> 10K, 4.7k -> 4K7, 499R -> 499R, 1M -> 1M, 2.2R -> 2R2
YAGEO = {'100R': '100R', '1k': '1K', '4.7k': '4K7', '5.1k': '5K1', '10k': '10K', '13k': '13K', '49.9k': '49K9', '47k': '47K',
         '100k': '100K', '499R': '499R', '1M': '1M', '2.2R': '2R2', '47R': '47R'}
CAPS = {  # (value, size): (MPN, rating text)
    ('1nF', '0402'): ('CL05B102KB5NNNC', '50V X7R'), ('10nF', '0402'): ('CL05B103KB5NNNC', '50V X7R'),
    ('100nF', '0402'): ('CL05B104KO5NNNC', '16V X7R'), ('1uF', '0402'): ('CL05A105KA5NQNC', '25V X5R'),
    ('1uF', '0603'): ('CL10A105KA8NNNC', '25V X5R'), ('10uF', '0603'): ('CL10A106KP8NNNC', '10V X5R'),
    ('4.7uF', '0805'): ('CL21A475KAQNNNE', '25V X5R'), ('22uF', '0805'): ('CL21A226MAQNNNE', '25V X5R'),
}


def R(ref, val, a, b, size='0402', group='misc', desc=''):
    P(ref, 'Device:R', val, RFP[size], {'1': a, '2': b}, mpn=f'RC{size}FR-07{YAGEO[val]}L', mfr='Yageo',
      desc=desc or f'Resistor {val} 1% {size}', group=group)


def C(ref, val, a, b, size='0402', group='misc', desc=''):
    mpn, rating = CAPS[(val, size)]
    P(ref, 'Device:C', val, CFP[size], {'1': a, '2': b}, mpn=mpn, mfr='Samsung',
      desc=desc or f'Capacitor {val} {rating} {size}', group=group)


G, V3 = 'GND', '+3V3'

# ---------------- MCU ----------------
esp = {'3': V3, '45': 'ESP_EN', '4': 'ESP_IO0',
       '5': 'TS_ADC', '6': 'VBUS_SENSE', '8': 'CHG_STAT1', '9': 'CHG_STAT2', '10': 'CHG_CE',
       '11': 'EPD_BUSY', '12': 'EPD_RST', '13': 'EPD_DC', '14': 'EPD_CS', '15': 'EPD_MOSI', '16': 'EPD_SCK',
       '17': 'EPD_PWR_EN', '18': 'WDT_DONE', '19': 'WDT_ARM', '20': 'FG_ALRT', '21': 'HOLDUP_SENSE',
       '22': 'I2C_SDA', '23': 'USB_DN', '24': 'USB_DP', '25': 'BUTTON', '27': 'I2C_SCL',
       '39': 'U0TXD', '40': 'U0RXD'}
for n in ['1', '2', '42', '43'] + [str(i) for i in range(46, 66)]:
    esp[n] = G
P('U1', 'RF_Module:ESP32-S3-MINI-1', 'ESP32-S3-MINI-1-N8', 'RF_Module:ESP32-S2-MINI-1', esp,
  mpn='ESP32-S3-MINI-1-N8', mfr='Espressif', group='mcu', nosub=True,
  desc='ESP32-S3 module, 8 MB flash, no PSRAM, PCB antenna (overhangs the top edge)',
  nc=['7', '26', '28', '29', '30', '31', '32', '33', '34', '35', '36', '37', '38', '41', '44'])
C('C2', '10uF', V3, G, '0603', 'mcu')
C('C3', '100nF', V3, G, '0402', 'mcu')
R('R1', '10k', V3, 'ESP_EN', group='mcu', desc='EN pull-up')
C('C4', '1uF', 'ESP_EN', G, '0603', 'mcu', desc='EN delay (Espressif: RC on CHIP_PU)')
P('J4', 'Connector_Generic:Conn_01x06', 'TC2030-NL', 'Connector:Tag-Connect_TC2030-IDC-NL_2x03_P1.27mm_Vertical',
  {'1': V3, '2': 'ESP_EN', '3': 'U0TXD', '4': 'U0RXD', '5': 'ESP_IO0', '6': G},
  desc='Tag-Connect TC2030-NL programming/test pads (no part: pads only)', group='mcu', bom=False)
P('SW1', 'Switch:SW_Push', 'SKRTLAE010', 'Button_Switch_SMD:SW_Push_1P1T-MP_NO_Horizontal_Alps_SKRTLAE010',
  {'1': 'BUTTON', '2': G}, mpn='SKRTLAE010', mfr='Alps Alpine', group='mcu', nosub=True,
  desc='Side-push tactile switch at the bottom edge (glove button plunger, GPIO21)')
R('R2', '100k', V3, 'BUTTON', group='mcu', desc='Button pull-up (deep-sleep wake)')

# ---------------- USB-C, ESD ----------------
P('J1', 'Connector:USB_C_Receptacle_USB2.0_14P', 'USB-C', 'Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal',
  {'A4': 'VBUS', 'A9': 'VBUS', 'B4': 'VBUS', 'B9': 'VBUS', 'A1': G, 'A12': G, 'B1': G, 'B12': G, 'S1': G,
   'A5': 'USB_CC1', 'B5': 'USB_CC2', 'A6': 'USB_DP', 'B6': 'USB_DP', 'A7': 'USB_DN', 'B7': 'USB_DN'},
  mpn='USB4105-GF-A', mfr='GCT', group='usb',
  desc='USB-C receptacle, USB 2.0: charging + native USB programming (IP67 panel jack pigtail plugs in here)')
R('R3', '5.1k', 'USB_CC1', G, group='usb', desc='CC1 sink pull-down (5 V only)')
R('R4', '5.1k', 'USB_CC2', G, group='usb', desc='CC2 sink pull-down (5 V only)')
P('D1', 'Device:D_Zener', 'SMF12A', 'Diode_SMD:D_SOD-123F', {'1': 'VBUS', '2': G}, mpn='SMF12A', mfr='Littelfuse',
  group='usb', desc='VBUS TVS 12 V standoff, 19.9 V clamp (< BQ25185 25 V abs max)')
P('U8', 'Power_Protection:USBLC6-2SC6', 'USBLC6-2SC6', 'Package_TO_SOT_SMD:SOT-23-6',
  {'1': 'USB_DP', '6': 'USB_DP', '3': 'USB_DN', '4': 'USB_DN', '5': 'VBUS', '2': G},
  mpn='USBLC6-2SC6', mfr='STMicroelectronics', group='usb', desc='USB D+/D- ESD protection')
R('R5', '100k', 'VBUS', 'VBUS_SENSE', group='usb', desc='VBUS sense divider top (5 V -> 2.5 V at the ADC)')
R('R6', '100k', 'VBUS_SENSE', G, group='usb', desc='VBUS sense divider bottom')

# ---------------- Charger, battery, fuel gauge ----------------
P('U2', 'endo:BQ25185', 'BQ25185DLHR', 'Package_DFN_QFN:Texas_DLH0010A_WSON-10-1EP_2.2x2mm_P0.4mm_EP0.9x1.5mm',
  {'10': 'VBUS', '4': 'CHG_CE', '7': 'CHG_ILIM', '8': 'CHG_ISET', '6': 'CHG_TS', '1': 'VSYS', '2': 'VBAT',
   '9': 'CHG_STAT1', '3': 'CHG_STAT2', '5': G, '11': G},
  mpn='BQ25185DLHR', mfr='Texas Instruments', group='charge', nosub=True,
  desc='1-cell charger with power path: 600 mA charge, 4.2 V, 1.1 A input limit, NTC window')
C('C5', '1uF', 'VBUS', G, '0603', 'charge', desc='Charger IN capacitor 1 uF 25 V')
C('C6', '10uF', 'VSYS', G, '0603', 'charge', desc='Charger SYS capacitor')
C('C7', '1uF', 'VBAT', G, '0603', 'charge', desc='Charger BAT capacitor 1 uF 25 V')
R('R7', '499R', 'CHG_ISET', G, group='charge', desc='ISET: ICHG = 300 A-ohm / 499 ohm = 601 mA')
R('R8', '13k', 'CHG_ILIM', G, group='charge', desc='ILIM/VSET: 4.2 V, 1.1 A input current limit')
R('R9', '100k', 'CHG_CE', G, group='charge', desc='/CE pull-down: charging enabled unless firmware disables it')
R('R10', '100k', V3, 'CHG_STAT1', group='charge', desc='STAT1 pull-up')
R('R11', '100k', V3, 'CHG_STAT2', group='charge', desc='STAT2 pull-up')
P('RT1', 'Device:Thermistor_NTC', '10k B3380', 'Resistor_SMD:R_0402_1005Metric', {'1': 'CHG_TS', '2': G},
  mpn='NCP15XH103F03RC', mfr='Murata', group='charge', nosub=True,
  desc='Charger NTC 10 k B3380, at the battery bay away from the charger')
R('R12', '100k', 'CHG_TS', 'TS_ADC', group='charge', desc='TS to ADC (firmware 5-45 C charge window)')
C('C8', '100nF', 'TS_ADC', G, '0402', 'charge', desc='TS ADC filter (10 ms with R12)')
P('J2', 'Connector_Generic:Conn_01x02', 'BATTERY', 'Connector_JST:JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal',
  {'1': 'BATT_P', '2': G}, mpn='S2B-PH-SM4-TB(LF)(SN)', mfr='JST', group='charge',
  desc='Battery, JST PH 2.0 mm: pin 1 = +, pin 2 = - (check the pack lead before plugging in)')
P('Q1', 'Transistor_FET:AO3401A', 'DMG2305UX-13', 'Package_TO_SOT_SMD:SOT-23', {'1': G, '2': 'VBAT', '3': 'BATT_P'},
  mpn='DMG2305UX-13', mfr='Diodes Inc', group='charge',
  desc='Battery reverse-polarity P-FET (gate to GND: off for a reversed pack)')
P('U3', 'endo:MAX17048', 'MAX17048G+T10', 'Package_DFN_QFN:TDFN-8-1EP_2x2mm_P0.5mm_EP0.8x1.2mm',
  {'3': 'VBAT', '2': 'VBAT', '1': G, '6': G, '8': 'I2C_SDA', '7': 'I2C_SCL', '5': 'FG_ALRT', '4': G, '9': G},
  mpn='MAX17048G+T10', mfr='Analog Devices', group='charge', nosub=True,
  desc='Fuel gauge, I2C 0x36 (ModelGauge, no sense resistor)')
C('C9', '100nF', 'VBAT', G, '0402', 'charge', desc='Fuel gauge VDD')
R('R13', '10k', V3, 'I2C_SDA', group='charge', desc='I2C pull-up (100 kHz, short bus)')
R('R14', '10k', V3, 'I2C_SCL', group='charge', desc='I2C pull-up (100 kHz, short bus)')
R('R15', '100k', V3, 'FG_ALRT', group='charge')

# ---------------- Hold-up: VSYS -> D2 -> VHOLD; C1 via R16 / U5 ----------------
P('D2', 'Diode:MBR0530', 'MBR0530T1G', 'Diode_SMD:D_SOD-123', {'2': 'VSYS', '1': 'VHOLD'},
  mpn='MBR0530T1G', mfr='onsemi', group='hold', nosub=True,
  desc='VSYS -> VHOLD: blocks the supercap from feeding VSYS, so the battery-loss sense sees the loss')
C('C10', '10uF', 'VHOLD', G, '0603', 'hold')
R('R16', '47R', 'VHOLD', 'VCAP', '1206', group='hold', desc='Supercap charge resistor, 1206 (90 mA peak, tau 70 s)')
P('C1', 'Device:C_Polarized', '1.5F 5.4V', 'endo:Eaton_PHV-5R4V155_Horizontal', {'1': 'VCAP', '2': G},
  mpn='PHV-5R4V155-R', mfr='Eaton', group='hold', nosub=True,
  desc='Hold-up supercap 1.5 F 5.4 V, leaded, laid flat (hand-solder; longer lead = +)')
P('U5', 'Power_Management:LM66100DCK', 'LM66100DCKR', 'Package_TO_SOT_SMD:SOT-363_SC-70-6',
  {'1': 'VCAP', '6': 'VHOLD', '3': 'VHOLD', '2': G}, mpn='LM66100DCKR', mfr='Texas Instruments',
  group='hold', nc=['4', '5'], nosub=True,
  desc='Supercap -> VHOLD ideal diode, CE = VOUT (always-on reverse blocking); ST (open drain) unused, left open')
R('R17', '100k', 'VSYS', G, group='hold', desc='VSYS bleed: pulls VSYS under the Q2 threshold about 2 s after the battery goes (40 uA)')
R('R18', '10k', 'VSYS', 'HOLD_GATE', group='hold', desc='Q2 gate resistor')
P('Q2', 'Transistor_FET:2N7002', '2N7002BK', 'Package_TO_SOT_SMD:SOT-23', {'1': 'HOLD_GATE', '2': G, '3': 'HOLDUP_SENSE'},
  mpn='2N7002BK,215', mfr='Nexperia', group='hold', desc='Battery-loss sense: drain low = VSYS present')
R('R19', '1M', V3, 'HOLDUP_SENSE', group='hold', desc='Sense pull-up: 3.3 uA while the battery is present')

# ---------------- 3.3 V buck-boost ----------------
P('U4', 'Regulator_Switching:TPS63031DSK', 'TPS63031DSKR', 'Package_SON:WSON-10-1EP_2.5x2.5mm_P0.5mm_EP1.2x2mm',
  {'5': 'VHOLD', '8': 'VHOLD', '6': 'VHOLD', '7': G, '4': 'BB_L1', '2': 'BB_L2', '9': G, '11': G, '3': G,
   '1': V3, '10': V3}, mpn='TPS63031DSKR', mfr='Texas Instruments', group='rail', nosub=True,
  desc='3.3 V buck-boost, 1.8-5.5 V in: runs the hold-up cap down to ~1.8 V')
P('L1', 'Device:L', '1.5uH', 'Inductor_SMD:L_Sunlord_SWPA3015S', {'1': 'BB_L1', '2': 'BB_L2'},
  mpn='VLS3012HBX-1R5M', mfr='TDK', group='rail',
  desc='Buck-boost inductor 1.5 uH 3x3 mm, Isat 4.4 A, 67 mOhm (fits the SWPA3015 land: TDK terminals land on its pads)')
C('C11', '10uF', 'VHOLD', G, '0603', 'rail', desc='Buck-boost VIN')
C('C12', '100nF', 'VHOLD', G, '0402', 'rail', desc='Buck-boost VINA')
C('C13', '22uF', V3, G, '0805', 'rail', desc='Buck-boost VOUT')
C('C14', '10uF', V3, G, '0603', 'rail', desc='Buck-boost VOUT')

# ---------------- Watchdog ----------------
P('U6', 'Timer:TPL5010', 'TPL5010DDCR', 'Package_TO_SOT_SMD:SOT-23-6',
  {'1': V3, '2': G, '3': 'WDT_DELAY', '4': 'WDT_DONE', '6': 'WDT_RSTN'}, mpn='TPL5010DDCR', mfr='Texas Instruments',
  group='wdt', nc=['5'], nosub=True, desc='External watchdog, 3 min: firmware pulses DONE after each refresh')
C('C15', '100nF', V3, G, '0402', 'wdt')
R('R20', '49.9k', 'WDT_DELAY', G, group='wdt', desc='TPL5010 interval 7.1 min (longer than the 6 min cold refresh gap)')
R('R21', '100k', 'WDT_DONE', G, group='wdt', desc='DONE held low while the ESP32 resets')
R('R22', '100k', V3, 'WDT_RSTN', group='wdt', desc='RSTn open-drain pull-up')
P('Q3', 'Transistor_FET:2N7002', '2N7002BK', 'Package_TO_SOT_SMD:SOT-23', {'1': 'WDT_ARM', '2': 'WDT_RSTN', '3': 'ESP_EN'},
  mpn='2N7002BK,215', mfr='Nexperia', group='wdt', desc='Watchdog arm: RSTn reaches EN only while firmware drives WDT_ARM high')
R('R23', '100k', 'WDT_ARM', G, group='wdt', desc='Arm gate pull-down')
C('C16', '100nF', 'WDT_ARM', G, '0402', 'wdt', desc='Holds the arm gate ~10 ms after reset: a clean EN pulse')

# ---------------- E-paper: load switch, boost, FPC ----------------
P('U7', 'Power_Management:TPS22917DBV', 'TPS22917DBVR', 'Package_TO_SOT_SMD:SOT-23-6',
  {'1': V3, '2': G, '3': 'EPD_PWR_EN', '4': 'EPD_CT', '5': 'EPD_QOD', '6': 'EPD_VCC'}, mpn='TPS22917DBVR',
  mfr='Texas Instruments', group='epd', nosub=True, desc='Panel power switch, quick output discharge on')
R('R24', '100k', 'EPD_PWR_EN', G, group='epd', desc='Panel off while the ESP32 is in reset')
R('R27', '100R', 'EPD_QOD', 'EPD_VCC', group='epd', desc='QOD resistor: discharges the panel rail at switch-off')
C('C17', '1nF', 'EPD_CT', V3, '0402', 'epd', desc='CT to VIN: slows panel switch-on (inrush)')
C('C18', '4.7uF', 'EPD_VCC', G, '0805', 'epd', desc='Panel VCI')
C('C19', '100nF', 'EPD_VCC', G, '0402', 'epd')
P('L2', 'Device:L', '47uH', 'Inductor_SMD:L_Sunlord_SWPA5040S', {'1': 'EPD_VCC', '2': 'EPD_SW'},
  mpn='SWPA5040S470MT', mfr='Sunlord', group='epd', desc='Panel boost inductor 47 uH (Good Display reference)')
P('Q4', 'Transistor_FET:Si1308EDL', 'SI1308EDL-T1-GE3', 'Package_TO_SOT_SMD:SOT-323_SC-70',
  {'1': 'EPD_GDR', '2': 'EPD_RESE', '3': 'EPD_SW'}, mpn='SI1308EDL-T1-GE3', mfr='Vishay', group='epd',
  desc='Panel boost switch (Good Display reference)')
R('R25', '2.2R', 'EPD_RESE', G, '0603', group='epd', desc='Boost current sense (RESE)')
R('R26', '1M', 'EPD_GDR', G, group='epd', desc='Boost gate pull-down')
P('D3', 'Diode:MBR0530', 'MBR0530T1G', 'Diode_SMD:D_SOD-123', {'2': 'EPD_SW', '1': 'EPD_VGH'},
  mpn='MBR0530T1G', mfr='onsemi', group='epd', desc='VGH rectifier')
C('C20', '4.7uF', 'EPD_SW', 'EPD_N', '0805', 'epd', desc='Negative charge-pump coupling')
P('D4', 'Diode:MBR0530', 'MBR0530T1G', 'Diode_SMD:D_SOD-123', {'2': 'EPD_N', '1': G},
  mpn='MBR0530T1G', mfr='onsemi', group='epd', desc='Charge-pump clamp')
P('D5', 'Diode:MBR0530', 'MBR0530T1G', 'Diode_SMD:D_SOD-123', {'2': 'EPD_VGL', '1': 'EPD_N'},
  mpn='MBR0530T1G', mfr='onsemi', group='epd', desc='VGL rectifier')
for i, n in enumerate(['EPD_VGH', 'EPD_VGL', 'EPD_VSH1', 'EPD_VSH2', 'EPD_VSL', 'EPD_VCOM', 'EPD_VDD']):
    C(f'C{21 + i}', '1uF', n, G, '0603', 'epd', desc=f'Panel {n[4:]} 1 uF 25 V')
fpc = {'1': None, '2': 'EPD_GDR', '3': 'EPD_RESE', '4': None, '5': 'EPD_VSH2', '6': None, '7': None, '8': G,
       '9': 'EPD_BUSY', '10': 'EPD_RST', '11': 'EPD_DC', '12': 'EPD_CS', '13': 'EPD_SCK', '14': 'EPD_MOSI',
       '15': 'EPD_VCC', '16': 'EPD_VCC', '17': G, '18': 'EPD_VDD', '19': None, '20': 'EPD_VSH1', '21': 'EPD_VGH',
       '22': 'EPD_VSL', '23': 'EPD_VGL', '24': 'EPD_VCOM'}
P('J3', 'Connector_Generic:Conn_01x24', 'FH12-24S-0.5SH(55)', 'endo:FPC_0.5mm_24P_Hirose-FH12_XUNPU-FPC-05F_Dual',
  {k: v for k, v in fpc.items() if v}, mpn='FH12-24S-0.5SH(55)', mfr='Hirose', group='epd', nosub=True,
  nc=[k for k, v in fpc.items() if not v],
  desc='Panel FPC 24p 0.5 mm, bottom contact: Good Display GDEY029T94 (1 NC, 4 NC, 6-7 TSCL/TSDA, 19 VPP open); '
       'dual land, also takes the XUNPU FPC-05F-24PH20')

# ---------------- Test points (pads only) ----------------
for i, n in enumerate(['VBAT', 'VSYS', 'VHOLD', V3, G, 'VCAP', 'EPD_VCC', 'CHG_TS']):
    P(f'TP{i + 1}', 'Connector:TestPoint', n, 'TestPoint:TestPoint_Pad_D1.5mm', {'1': n}, group='test', bom=False,
      desc=f'Test pad {n}')

# Nets fed only through passive parts or connectors: flag them for ERC.
PWR_FLAGS = ['GND', 'VBUS', 'VBAT', 'VSYS', 'VCAP']

# Group titles for the schematic.
GROUPS = [('mcu', 'MCU: ESP32-S3-MINI-1-N8, glove button, TC2030 programming pads'),
          ('usb', 'USB-C: 5 V charging + native USB, ESD'),
          ('charge', 'Charger (NTC window), reverse-protected battery, fuel gauge'),
          ('hold', 'Hold-up: battery-loss sense + 1.5 F supercap (NO DATA on loss)'),
          ('rail', '3.3 V buck-boost (runs from the supercap down to ~1.8 V)'),
          ('wdt', 'External watchdog (armed by firmware while riding)'),
          ('epd', 'E-paper: power switch, boost (Good Display reference), 24-pin FPC'),
          ('test', 'Test pads')]
