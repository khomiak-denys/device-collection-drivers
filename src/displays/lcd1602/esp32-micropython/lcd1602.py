  # lcd1602.py - MicroPython driver for LCD1602 (KS0066 / HD44780)
# Supports PCF8574/PCF8574A I2C backpack (LCD1602_I2C) and 4-bit parallel GPIO (LCD1602_Parallel).
# Based on Waveshare LCD1602 datasheet (Sections 10-13).

from micropython import const
import time
from machine import Pin

# HD44780 / KS0066 instruction set (LCD1602.pdf Section 13)
CMD_CLEAR_DISPLAY   = const(0x01)
CMD_RETURN_HOME     = const(0x02)
CMD_ENTRY_MODE_SET  = const(0x04)
CMD_DISPLAY_CONTROL = const(0x08)
CMD_CURSOR_SHIFT    = const(0x10)
CMD_FUNCTION_SET    = const(0x20)
CMD_SET_CGRAM_ADDR  = const(0x40)
CMD_SET_DDRAM_ADDR  = const(0x80)

# Entry mode flags
ENTRY_INCREMENT     = const(0x02)
ENTRY_SHIFT_DISABLE = const(0x00)

# Display control flags
DISPLAY_ON          = const(0x04)
DISPLAY_OFF         = const(0x00)
CURSOR_ON           = const(0x02)
CURSOR_OFF          = const(0x00)
BLINK_ON            = const(0x01)
BLINK_OFF           = const(0x00)

# Function set flags
FUNC_4BIT_MODE      = const(0x00)
FUNC_2LINE          = const(0x08)
FUNC_5X7_DOTS       = const(0x00)

# Row DDRAM base addresses for 16x2 character LCD
ROW_OFFSETS = (0x00, 0x40)

# Standard PCF8574 I2C backpack bit mapping:
# P0=RS, P1=R/W, P2=E, P3=Backlight, P4..P7=D4..D7
PCF_MASK_RS        = const(0x01)
PCF_MASK_RW        = const(0x02)
PCF_MASK_E         = const(0x04)
PCF_MASK_BACKLIGHT = const(0x08)


class LCD1602Base:
    """Common HD44780/KS0066 4-bit protocol logic."""

    def __init__(self, cols=16, rows=2):
        self.cols = cols
        self.rows = rows
        self._display_ctrl = DISPLAY_ON | CURSOR_OFF | BLINK_OFF
        self._init_4bit()

    def _write_nibble(self, nibble, is_data=False):
        raise NotImplementedError

    def _write_byte(self, value, is_data):
        self._write_nibble((value >> 4) & 0x0F, is_data)
        self._write_nibble(value & 0x0F, is_data)

    def _init_4bit(self):
        # 4-bit initialization sequence per LCD1602.pdf Section 12
        time.sleep_ms(50)

        # Three 8-bit function-set nudges (0x03)
        self._write_nibble(0x03, is_data=False)
        time.sleep_ms(5)          # > 4.1 ms
        self._write_nibble(0x03, is_data=False)
        time.sleep_us(200)        # > 100 us
        self._write_nibble(0x03, is_data=False)
        time.sleep_us(200)

        # Switch to 4-bit interface (0x02)
        self._write_nibble(0x02, is_data=False)
        time.sleep_us(200)

        # Function Set: 4-bit, 2 lines, 5x7 dots (0x28)
        self.command(CMD_FUNCTION_SET | FUNC_4BIT_MODE | FUNC_2LINE | FUNC_5X7_DOTS)
        # Display OFF
        self.command(CMD_DISPLAY_CONTROL | DISPLAY_OFF)
        # Clear display
        self.clear()
        # Entry Mode: increment cursor, no shift (0x06)
        self.command(CMD_ENTRY_MODE_SET | ENTRY_INCREMENT | ENTRY_SHIFT_DISABLE)
        # Display ON, cursor OFF, blink OFF (0x0C)
        self.command(CMD_DISPLAY_CONTROL | self._display_ctrl)

    def command(self, cmd):
        self._write_byte(cmd & 0xFF, is_data=False)
        if cmd in (CMD_CLEAR_DISPLAY, CMD_RETURN_HOME):
            # Datasheet Section 13: Clear / Return Home takes up to 1.64 ms
            time.sleep_ms(2)

    def write_char(self, char_code):
        self._write_byte(char_code & 0xFF, is_data=True)

    def clear(self):
        self.command(CMD_CLEAR_DISPLAY)

    def home(self):
        self.command(CMD_RETURN_HOME)

    def display_on(self):
        self._display_ctrl |= DISPLAY_ON
        self.command(CMD_DISPLAY_CONTROL | self._display_ctrl)

    def display_off(self):
        self._display_ctrl &= ~DISPLAY_ON
        self.command(CMD_DISPLAY_CONTROL | self._display_ctrl)

    def move_to(self, col, row):
        row = max(0, min(row, self.rows - 1))
        col = max(0, min(col, self.cols - 1))
        self.command(CMD_SET_DDRAM_ADDR | (ROW_OFFSETS[row] + col))

    def putstr(self, text):
        for ch in text:
            code = ord(ch)
            # Map non-ASCII characters to '?' to match standard CGROM table
            self.write_char(code if 0x20 <= code <= 0x7E else 0x3F)

    def write_line(self, row, text):
        """Write a full line padded/truncated to display width (avoids flicker)."""
        padded = (text + (" " * self.cols))[:self.cols]
        self.move_to(0, row)
        self.putstr(padded)


class LCD1602_I2C(LCD1602Base):
    """LCD1602 driver via PCF8574 / PCF8574A I2C adapter (default addr 0x27)."""

    def __init__(self, i2c, addr=0x27, cols=16, rows=2, backlight=True):
        self.i2c = i2c
        self.addr = addr
        self._backlight = PCF_MASK_BACKLIGHT if backlight else 0
        self._buf = bytearray(1)
        # Ensure outputs start low with desired backlight state
        self._write_raw(self._backlight)
        super().__init__(cols=cols, rows=rows)

    def _write_raw(self, byte_val):
        self._buf[0] = byte_val & 0xFF
        self.i2c.writeto(self.addr, self._buf)

    def _write_nibble(self, nibble, is_data=False):
        data = ((nibble & 0x0F) << 4) | self._backlight
        if is_data:
            data |= PCF_MASK_RS
        self._write_raw(data | PCF_MASK_E)
        time.sleep_us(1)
        self._write_raw(data & ~PCF_MASK_E)
        time.sleep_us(40)

    def set_backlight(self, on):
        self._backlight = PCF_MASK_BACKLIGHT if on else 0
        self._write_raw(self._backlight)


class LCD1602_Parallel(LCD1602Base):
    """Direct 4-bit parallel GPIO driver for LCD1602 (tie R/W pin to GND)."""

    def __init__(self, rs, en, d4, d5, d6, d7, cols=16, rows=2):
        self.rs = rs if isinstance(rs, Pin) else Pin(rs, Pin.OUT, value=0)
        self.en = en if isinstance(en, Pin) else Pin(en, Pin.OUT, value=0)
        self.data_pins = (
            d4 if isinstance(d4, Pin) else Pin(d4, Pin.OUT, value=0),
            d5 if isinstance(d5, Pin) else Pin(d5, Pin.OUT, value=0),
            d6 if isinstance(d6, Pin) else Pin(d6, Pin.OUT, value=0),
            d7 if isinstance(d7, Pin) else Pin(d7, Pin.OUT, value=0),
        )
        super().__init__(cols=cols, rows=rows)

    def _write_nibble(self, nibble, is_data=False):
        self.rs.value(1 if is_data else 0)
        self.data_pins[0].value((nibble >> 0) & 1)
        self.data_pins[1].value((nibble >> 1) & 1)
        self.data_pins[2].value((nibble >> 2) & 1)
        self.data_pins[3].value((nibble >> 3) & 1)
        self.en.value(0)
        time.sleep_us(2)
        self.en.value(1)
        time.sleep_us(2)
        self.en.value(0)
        time.sleep_us(50)
