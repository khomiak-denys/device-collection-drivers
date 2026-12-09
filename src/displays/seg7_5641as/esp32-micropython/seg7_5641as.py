# seg7_5641as.py - MicroPython driver for XLITX 5641AS 4-digit 7-segment LED display
# Reference: 5641AS.pdf (pp. 1-3, 0.56" 4-digit Ultra-Bright Red Common-Cathode display).
# Multiplexed 4-digit drive with anti-ghosting blanking and zero-allocation timer ISR step().

from micropython import const
import time
from machine import Pin, Timer

NUM_DIGITS = const(4)
DEFAULT_DIGIT_US = const(2500)

# Segment bitmask layout (matches C99 driver)
BIT_A = const(0x01)
BIT_B = const(0x02)
BIT_C = const(0x04)
BIT_D = const(0x08)
BIT_E = const(0x10)
BIT_F = const(0x20)
BIT_G = const(0x40)
BIT_DP = const(0x80)

_DIGIT_FONT = (
    0x3F,  # 0
    0x06,  # 1
    0x5B,  # 2
    0x4F,  # 3
    0x66,  # 4
    0x6D,  # 5
    0x7D,  # 6
    0x07,  # 7
    0x7F,  # 8
    0x6F,  # 9
)

_HEX_FONT = (
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07,
    0x7F, 0x6F, 0x77, 0x7C, 0x39, 0x5E, 0x79, 0x71,
)

_FONT = {
    "0": 0x3F, "1": 0x06, "2": 0x5B, "3": 0x4F, "4": 0x66,
    "5": 0x6D, "6": 0x7D, "7": 0x07, "8": 0x7F, "9": 0x6F,
    "A": 0x77, "a": 0x77,
    "B": 0x7C, "b": 0x7C,
    "C": 0x39, "c": 0x58,
    "D": 0x5E, "d": 0x5E,
    "E": 0x79, "e": 0x79,
    "F": 0x71, "f": 0x71,
    "H": 0x76, "h": 0x74,
    "I": 0x30,
    "J": 0x1E,
    "L": 0x38,
    "n": 0x54,
    "O": 0x3F, "o": 0x5C,
    "P": 0x73, "p": 0x73,
    "q": 0x67,
    "r": 0x50,
    "S": 0x6D, "s": 0x6D,
    "T": 0x78, "t": 0x78,
    "U": 0x3E, "u": 0x1C,
    "Y": 0x6E, "y": 0x6E,
    " ": 0x00,
    "-": 0x40,
    "_": 0x08,
    "=": 0x48,
    "*": 0x63,  # degree symbol
}

_POW10 = (1.0, 10.0, 100.0, 1000.0)


def _to_out_pin(pin_or_num, inactive_level):
    if isinstance(pin_or_num, Pin):
        pin_or_num.value(inactive_level)
        return pin_or_num
    return Pin(int(pin_or_num), Pin.OUT, value=inactive_level)


class Seg7_5641AS:
    """Multiplexed 4-digit 7-segment LED display driver for XLITX 5641AS (Common-Cathode)."""

    def __init__(
        self,
        seg_pins,
        digit_pins,
        seg_active_high=True,
        digit_active_high=False,
    ):
        """
        Args:
            seg_pins: 7 or 8 Pin objects/GPIO numbers in order (A, B, C, D, E, F, G[, DP]).
                      8th item may be None if DP is unconnected.
            digit_pins: 4 Pin objects/GPIO numbers in order (DIG1, DIG2, DIG3, DIG4) L->R.
            seg_active_high: True for common-cathode direct drive (5641AS default).
            digit_active_high: False for common-cathode direct sink (5641AS default);
                               set True when driving cathodes through NPN transistors.
        """
        if len(seg_pins) not in (7, 8):
            raise ValueError("seg_pins must have 7 or 8 entries (A..G[, DP])")
        if len(digit_pins) != NUM_DIGITS:
            raise ValueError("digit_pins must have 4 entries (DIG1..DIG4)")

        self._seg_on = 1 if seg_active_high else 0
        self._seg_off = 0 if seg_active_high else 1
        self._dig_on = 1 if digit_active_high else 0
        self._dig_off = 0 if digit_active_high else 1

        segs = []
        for idx in range(8):
            p = seg_pins[idx] if idx < len(seg_pins) else None
            if idx < 7 and p is None:
                raise ValueError("segments A..G cannot be None")
            segs.append(_to_out_pin(p, self._seg_off) if p is not None else None)
        self._seg = tuple(segs)

        digs = []
        for p in digit_pins:
            if p is None:
                raise ValueError("digit_pins entries cannot be None")
            digs.append(_to_out_pin(p, self._dig_off))
        self._dig = tuple(digs)

        self._buf = bytearray(NUM_DIGITS)
        self._active_digit = 0
        self._enabled = True
        self._last_step_us = time.ticks_us()
        self._poll_started = False
        self._timer = None
        self._timer_cb = self._on_timer

        self._blank_outputs()

    def _blank_outputs(self):
        dig_off = self._dig_off
        seg_off = self._seg_off
        for d in self._dig:
            d.value(dig_off)
        for s in self._seg:
            if s is not None:
                s.value(seg_off)

    def _write_dashes(self):
        buf = self._buf
        for i in range(NUM_DIGITS):
            buf[i] = BIT_G

    def _commit(self, local):
        buf = self._buf
        for i in range(NUM_DIGITS):
            buf[i] = local[i]

    @staticmethod
    def encode_char(ch):
        """Encode a single ASCII character to a 7-segment bitmask (0x00 if unsupported)."""
        if not ch:
            return 0
        return _FONT.get(ch[0], 0)

    def clear(self):
        """Clear all 4 digit buffers to 0x00."""
        buf = self._buf
        for i in range(NUM_DIGITS):
            buf[i] = 0

    def off(self):
        """Disable display output and blank all GPIOs immediately (buffer preserved)."""
        self.set_enabled(False)

    def set_enabled(self, on):
        """Enable or disable display output; disabling blanks all GPIOs immediately."""
        self._enabled = bool(on)
        if not self._enabled:
            self._blank_outputs()

    def set_raw(self, pos, mask):
        """Set raw segment bitmask at digit position 0..3."""
        if not 0 <= pos < NUM_DIGITS:
            raise ValueError("pos must be 0..3")
        self._buf[pos] = mask & 0xFF

    def set_dp(self, pos, on=True):
        """Set or clear the decimal point at digit position 0..3."""
        if not 0 <= pos < NUM_DIGITS:
            raise ValueError("pos must be 0..3")
        if on:
            self._buf[pos] |= BIT_DP
        else:
            self._buf[pos] &= ~BIT_DP

    def show_text(self, text):
        """Display up to 4 characters L->R; inline '.' attaches DP to the preceding digit."""
        local = [0, 0, 0, 0]
        pos = 0
        prev_can_take_dp = False

        if text is not None:
            for ch in text:
                if ch == ".":
                    if prev_can_take_dp and pos > 0:
                        local[pos - 1] |= BIT_DP
                        prev_can_take_dp = False
                        continue
                    if pos >= NUM_DIGITS:
                        break
                    local[pos] = BIT_DP
                    pos += 1
                    prev_can_take_dp = False
                else:
                    if pos >= NUM_DIGITS:
                        break
                    local[pos] = _FONT.get(ch, 0)
                    pos += 1
                    prev_can_take_dp = True

        self._commit(local)

    def show_int(self, value, leading_zeros=False):
        """Display signed integer in -999..9999. Out of range shows '----' and returns False."""
        value = int(value)
        if value < -999 or value > 9999:
            self._write_dashes()
            return False

        local = [0, 0, 0, 0]
        neg = value < 0
        mag = -value if neg else value

        if leading_zeros:
            stop = 1 if neg else 0
            for pos in range(NUM_DIGITS - 1, stop - 1, -1):
                local[pos] = _DIGIT_FONT[mag % 10]
                mag //= 10
            if neg:
                local[0] = BIT_G
        else:
            pos = NUM_DIGITS - 1
            while True:
                local[pos] = _DIGIT_FONT[mag % 10]
                mag //= 10
                pos -= 1
                if mag == 0 or pos < 0:
                    break
            if neg and pos >= 0:
                local[pos] = BIT_G

        self._commit(local)
        return True

    def show_float(self, value, decimals=1):
        """Display float with decimals in 0..3. Out of range shows '----' and returns False."""
        if decimals not in (0, 1, 2, 3):
            raise ValueError("decimals must be 0..3")

        scaled = float(value) * _POW10[decimals]
        if not (-999.5 < scaled < 9999.5):
            self._write_dashes()
            return False

        scaled_int = int(scaled + 0.5) if scaled >= 0.0 else int(scaled - 0.5)
        if scaled_int < -999 or scaled_int > 9999 or (scaled_int < 0 and decimals >= 3):
            self._write_dashes()
            return False

        local = [0, 0, 0, 0]
        neg = scaled_int < 0
        mag = -scaled_int if neg else scaled_int
        min_digits = decimals + 1
        pos = NUM_DIGITS - 1
        count = 0

        while (count < min_digits or mag > 0) and pos >= 0:
            local[pos] = _DIGIT_FONT[mag % 10]
            mag //= 10
            pos -= 1
            count += 1

        if neg and pos >= 0:
            local[pos] = BIT_G
        if decimals > 0:
            local[NUM_DIGITS - 1 - decimals] |= BIT_DP

        self._commit(local)
        return True

    def show_hex(self, value, leading_zeros=True):
        """Display unsigned 16-bit integer (0..0xFFFF) as 4 hexadecimal digits."""
        value = int(value)
        if value < 0 or value > 0xFFFF:
            raise ValueError("value must be 0..0xFFFF")

        local = [0, 0, 0, 0]
        if leading_zeros:
            for pos in range(NUM_DIGITS - 1, -1, -1):
                local[pos] = _HEX_FONT[value & 0x0F]
                value >>= 4
        else:
            pos = NUM_DIGITS - 1
            while True:
                local[pos] = _HEX_FONT[value & 0x0F]
                value >>= 4
                pos -= 1
                if value == 0 or pos < 0:
                    break

        self._commit(local)

    def show_clock(self, left, right, dot=True):
        """Display two 2-digit numbers (0..99) as LL.RR (DP on digit 1 when dot is True)."""
        left = int(left)
        right = int(right)
        if not (0 <= left <= 99) or not (0 <= right <= 99):
            raise ValueError("left and right must be 0..99")

        local = (
            _DIGIT_FONT[left // 10],
            _DIGIT_FONT[left % 10] | (BIT_DP if dot else 0),
            _DIGIT_FONT[right // 10],
            _DIGIT_FONT[right % 10],
        )
        self._commit(local)

    def step(self):
        """Advance multiplexing by one digit (zero-allocation, ISR-safe)."""
        d = self._active_digit & 0x03
        enabled = self._enabled
        mask = self._buf[d] if enabled else 0

        digs = self._dig
        dig_off = self._dig_off
        digs[0].value(dig_off)
        digs[1].value(dig_off)
        digs[2].value(dig_off)
        digs[3].value(dig_off)

        segs = self._seg
        seg_on = self._seg_on
        seg_off = self._seg_off
        for s in range(8):
            pin = segs[s]
            if pin is not None:
                pin.value(seg_on if ((mask >> s) & 1) else seg_off)

        if enabled and mask:
            digs[d].value(self._dig_on)

        self._active_digit = (d + 1) & 0x03

    def _on_timer(self, _timer):
        self.step()

    def poll(self, digit_us=DEFAULT_DIGIT_US):
        """Non-blocking polling helper for main loop; returns True when stepped."""
        if digit_us <= 0:
            digit_us = DEFAULT_DIGIT_US
        now = time.ticks_us()
        if not self._poll_started:
            self._last_step_us = now
            self._poll_started = True
            self.step()
            return True
        if time.ticks_diff(now, self._last_step_us) >= digit_us:
            self._last_step_us = now
            self.step()
            return True
        return False

    def start_timer(self, timer_id=0, period_ms=2):
        """Start periodic hardware timer multiplexing (default 2 ms/digit -> 125 Hz)."""
        if period_ms <= 0:
            raise ValueError("period_ms must be > 0")
        self.stop_timer()
        self._timer = Timer(timer_id)
        self._timer.init(period=period_ms, mode=Timer.PERIODIC, callback=self._timer_cb)

    def stop_timer(self):
        """Stop hardware timer multiplexing if active and blank the display outputs."""
        if self._timer is not None:
            self._timer.deinit()
            self._timer = None
        self._blank_outputs()

    def deinit(self):
        """Stop timer and blank all display GPIOs."""
        self.stop_timer()
