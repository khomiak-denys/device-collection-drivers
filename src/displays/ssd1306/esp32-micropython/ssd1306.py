# ssd1306.py - MicroPython driver for SSD1306 128x64 OLED display
# Based on Solomon Systech SSD1306 datasheet (Rev 1.1) & Charge Pump App Note (Rev 0.4)

from micropython import const
import framebuf

# Fundamental & hardware configuration commands (Datasheet Table 9-1)
SET_CONTRAST        = const(0x81)
SET_ENTIRE_ON       = const(0xA4)
SET_NORM_INV        = const(0xA6)
SET_DISP            = const(0xAE)
SET_MEM_ADDR        = const(0x20)
SET_COL_ADDR        = const(0x21)
SET_PAGE_ADDR       = const(0x22)
SET_DISP_START_LINE = const(0x40)
SET_SEG_REMAP       = const(0xA0)
SET_MUX_RATIO       = const(0xA8)
SET_COM_OUT_DIR     = const(0xC0)
SET_DISP_OFFSET     = const(0xD3)
SET_COM_PIN_CFG     = const(0xDA)
SET_DISP_CLK_DIV    = const(0xD5)
SET_PRECHARGE       = const(0xD9)
SET_VCOM_DESEL      = const(0xDB)
SET_CHARGE_PUMP     = const(0x8D)


class SSD1306(framebuf.FrameBuffer):
    """Base SSD1306 driver backed by a MicroPython FrameBuffer (MONO_VLSB)."""

    def __init__(self, width, height, external_vcc=False):
        self.width = width
        self.height = height
        self.external_vcc = external_vcc
        self.pages = self.height // 8
        self.buffer = bytearray(self.pages * self.width)
        super().__init__(self.buffer, self.width, self.height, framebuf.MONO_VLSB)

        # Scratch 8x8 buffer used for integer-scaled text rendering
        self._glyph_buf = bytearray(8)
        self._glyph_fb = framebuf.FrameBuffer(self._glyph_buf, 8, 8, framebuf.MONO_HLSB)

        self.init_display()

    def init_display(self):
        # Initialization sequence per SSD1306 App Note Fig. 2
        com_pin_cfg = 0x02 if (self.width > 2 * self.height) else 0x12
        for cmd in (
            SET_DISP | 0x00,            # Display OFF (0xAE)
            SET_MEM_ADDR, 0x00,         # Horizontal Addressing Mode
            SET_DISP_START_LINE | 0x00, # Display start line = 0 (0x40)
            SET_SEG_REMAP | 0x01,       # Column 127 mapped to SEG0 (0xA1)
            SET_MUX_RATIO, self.height - 1,
            SET_COM_OUT_DIR | 0x08,     # Scan COM[N-1] -> COM0 (0xC8)
            SET_DISP_OFFSET, 0x00,      # No vertical offset
            SET_COM_PIN_CFG, com_pin_cfg,
            SET_DISP_CLK_DIV, 0x80,     # Default oscillator freq & divide ratio
            SET_PRECHARGE, 0x22 if self.external_vcc else 0xF1,
            SET_VCOM_DESEL, 0x30,       # ~0.83 x Vcc
            SET_CONTRAST, 0xFF,         # Max contrast
            SET_ENTIRE_ON,              # Resume to GDDRAM content (0xA4)
            SET_NORM_INV,               # Normal display (0xA6)
            SET_CHARGE_PUMP, 0x10 if self.external_vcc else 0x14,
            SET_DISP | 0x01,            # Display ON (0xAF)
        ):
            self.write_cmd(cmd)
        self.fill(0)
        self.show()

    def poweroff(self):
        self.write_cmd(SET_DISP | 0x00)

    def poweron(self):
        self.write_cmd(SET_DISP | 0x01)

    def contrast(self, contrast):
        self.write_cmd(SET_CONTRAST)
        self.write_cmd(contrast & 0xFF)

    def invert(self, invert):
        self.write_cmd(SET_NORM_INV | (invert & 1))

    def show(self):
        x0 = 0
        x1 = self.width - 1
        if self.width == 64:
            # 64px wide displays are shifted by 32 columns in GDDRAM
            x0 += 32
            x1 += 32
        self.write_cmd(SET_COL_ADDR)
        self.write_cmd(x0)
        self.write_cmd(x1)
        self.write_cmd(SET_PAGE_ADDR)
        self.write_cmd(0)
        self.write_cmd(self.pages - 1)
        self.write_data(self.buffer)

    def text_scaled(self, text, x, y, scale=2, color=1):
        """Render built-in 8x8 font scaled by an integer factor (e.g. 2 -> 16x16)."""
        if scale <= 1:
            self.text(text, x, y, color)
            return

        cx = x
        step = 8 * scale
        for ch in text:
            self._glyph_fb.fill(0)
            self._glyph_fb.text(ch, 0, 0, 1)
            for row in range(8):
                row_bits = self._glyph_buf[row]
                if not row_bits:
                    continue
                py = y + row * scale
                for col in range(8):
                    if row_bits & (0x80 >> col):
                        self.fill_rect(cx + col * scale, py, scale, scale, color)
            cx += step

    def write_cmd(self, cmd):
        raise NotImplementedError

    def write_data(self, buf):
        raise NotImplementedError


class SSD1306_I2C(SSD1306):
    """SSD1306 driver over I2C (Datasheet Section 8.1.5, default address 0x3C)."""

    def __init__(self, width, height, i2c, addr=0x3C, external_vcc=False):
        self.i2c = i2c
        self.addr = addr
        self._cmd_buf = bytearray(2)
        self._data_list = [b"\x40", None]  # Co=0, D/C#=1 (GDDRAM data stream)
        super().__init__(width, height, external_vcc)

    def write_cmd(self, cmd):
        self._cmd_buf[0] = 0x80  # Co=1, D/C#=0 (single command byte)
        self._cmd_buf[1] = cmd
        self.i2c.writeto(self.addr, self._cmd_buf)

    def write_data(self, buf):
        self._data_list[1] = buf
        self.i2c.writevto(self.addr, self._data_list)


class SSD1306_SPI(SSD1306):
    """SSD1306 driver over 4-wire SPI (Datasheet Section 8.1.3)."""

    def __init__(self, width, height, spi, dc, res, cs, external_vcc=False):
        import time

        self.rate = 10 * 1024 * 1024
        dc.init(dc.OUT, value=0)
        res.init(res.OUT, value=0)
        cs.init(cs.OUT, value=1)
        self.spi = spi
        self.dc = dc
        self.res = res
        self.cs = cs

        # Hardware reset pulse (minimum 3 us per Table 13-1)
        self.res(1)
        time.sleep_ms(1)
        self.res(0)
        time.sleep_ms(10)
        self.res(1)

        super().__init__(width, height, external_vcc)

    def write_cmd(self, cmd):
        self.spi.init(baudrate=self.rate, polarity=0, phase=0)
        self.cs(1)
        self.dc(0)
        self.cs(0)
        self.spi.write(bytearray([cmd]))
        self.cs(1)

    def write_data(self, buf):
        self.spi.init(baudrate=self.rate, polarity=0, phase=0)
        self.cs(1)
        self.dc(1)
        self.cs(0)
        self.spi.write(buf)
        self.cs(1)
