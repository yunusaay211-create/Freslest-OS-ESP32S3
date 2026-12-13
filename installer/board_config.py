"""Installer-only authoring for the fixed fl_board v1 flash record."""
import os
import struct
import zlib

ADDRESS = 0x12000
SECTOR = struct.pack('<HBBII16sI', 0x50aa, 1, 0x41, ADDRESS, 4096, b'fl_board', 0)
GROUPS = {
    'spi': ('MOSI', 'SCK'), 'sd': ('MISO', 'SD_CS'),
    'lcd': ('TFT_CS', 'DC', 'RST', 'BL'),
    'vga': ('B0', 'B1', 'G0', 'G1', 'G2', 'R0', 'R1', 'R2', 'HSYNC', 'VSYNC'),
    'df': ('RX', 'TX'), 'pwm': ('PWM',), 'dht': ('DHT',), 'bat': ('BAT',),
    'keys': ('UP', 'DOWN', 'LEFT', 'RIGHT', 'OK', 'BACK', 'FIRE'),
}
TITLES = {'spi':'SPI · LCD / SD', 'sd':'microSD', 'lcd':'LCD', 'vga':'VGA',
          'df':'DFPlayer Mini', 'pwm':'PWM', 'dht':'DHT', 'bat':'ADC1', 'keys':'Buttons'}
BITS = dict(sd=1, df=2, pwm=4, dht=8, bat=16, lcd=32, vga=64)
VGA = ((41,8,13,14,2,42,40,39), (None,42,None,None,40,None,None,39),
       (None,8,None,None,2,None,None,39), (None,8,13,14,2,42,40,39))
PINS = tuple(pin for pins in GROUPS.values() for pin in pins)
DEFAULT = dict(zip(PINS, (11,12,46,0,10,9,8,41,*VGA[0],47,48,17,18,21,38,1,4,5,6,7,15,16,3), strict=True))


def numeric(value):
    return not value or (len(value) <= 2 and value.isascii() and value.isdigit() and int(value) <= 50)


class Board:
    def __init__(self, display):
        if display not in ('ili9488','ili9341','vga'):
            raise ValueError('Invalid display')
        self.display = display
        self.primary = 'vga' if display == 'vga' else 'lcd'
        self.values = {}
        self.enabled = set()
        self.restore()

    def restore(self, group=None):
        for g in (GROUPS if group is None else [group]):
            if g in BITS:
                self.enabled.add(g)
            for pin in GROUPS[g]:
                self.values[pin] = str(DEFAULT[pin])
            if g == 'vga':
                self.preset(0)

    def preset(self, mode):
        if mode not in range(len(VGA)):
            raise ValueError('Invalid VGA mode')
        self.mode = mode
        for pin, value in zip(GROUPS['vga'], VGA[mode]):
            self.values[pin] = '' if value is None else str(value)

    def active(self, group, index=0):
        if group == 'spi':
            return bool(self.enabled & {'lcd','sd'})
        if group == 'keys':
            return True
        if group == 'vga' and index < 8 and VGA[self.mode][index] is None:
            return False
        return group in self.enabled

    def check(self, language='tr'):
        def tr(a,b):
            return a if language == 'tr' else b
        errors, warnings, numbers, occupied = [], [], [], {}
        if self.primary not in self.enabled or self.enabled - BITS.keys():
            errors.append(tr('Ana ekran etkin olmalı.', 'The primary display is required.'))
        for g, pins in GROUPS.items():
            for i, pin in enumerate(pins):
                if not self.active(g,i):
                    numbers.append(-1)
                    continue
                label = f'{TITLES[g]} / {pin}'
                raw = self.values[pin]
                if not raw or not numeric(raw):
                    errors.append(label + tr(' için 0–50 arasında sayı gir.', ' requires a number from 0 to 50.'))
                    continue
                n = int(raw)
                numbers.append(n)
                reason = None
                if n in (22,23,24,25,49,50):
                    reason = tr('bu kartta yok', 'unavailable')
                elif 26 <= n <= 37:
                    reason = 'Flash / PSRAM'
                elif n in (19,20,43,44,45):
                    reason = tr('USB, UART veya besleme için ayrılmış', 'reserved for USB, UART or supply')
                elif n == 46 and pin not in ('MISO','RX'):
                    reason = tr('yalnızca MISO veya RX', 'MISO or RX only')
                elif pin == 'BAT' and not 1 <= n <= 10:
                    reason = 'ADC1 GPIO 1–10'
                elif pin in ('OK','BACK') and n > 21:
                    reason = tr('uyandırma için RTC GPIO gerekli', 'requires an RTC wake pin')
                if reason:
                    errors.append(f'{label} · GPIO{n} · {reason}')
                # The parked TFT keeps CS high. Only DC, reset and BL can
                # share VGA lines, and never with another active TFT line.
                mask = 1 if pin in ('DC','RST','BL') else 2 if g == 'vga' else 3
                for prev, modes in occupied.get(n, []):
                    if modes & mask:
                        errors.append(f'GPIO{n} · {prev} + {label} ' + tr('çakışıyor', 'conflict'))
                    else:
                        warnings.append(f'GPIO{n} · {prev} / {label} · ' + tr('ayrı ekran modları','separate display modes'))
                occupied.setdefault(n, []).append((label,mask))
        for n in sorted(occupied):
            if n in (0,3,46):
                warnings.append(f'GPIO{n} · ' + tr('Açılış seviyesini kontrol et.', 'Check the boot strap level.'))
            if n in (38,48):
                warnings.append(f'GPIO{n} · ' + tr('Kart üzerindeki LED bağlantısını kontrol et.', 'Check the on-board LED connection.'))
        return errors, warnings, numbers

    def encode(self, language='tr'):
        errors, _, numbers = self.check(language)
        if errors:
            raise ValueError(errors[0])
        flags = sum(BITS[g] for g in self.enabled)
        install_id = int.from_bytes(os.urandom(4), 'little') or 1
        body = struct.pack('<4sBBBB30bBBI', b'FLGP', 1, 48, flags, self.mode, *numbers,
                           2 if self.primary == 'vga' else 0, 0, install_id)
        return body + struct.pack('<I', zlib.crc32(body))
