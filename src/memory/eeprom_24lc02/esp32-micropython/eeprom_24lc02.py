# eeprom_24lc02.py - MicroPython I2C driver for Microchip 24LC02B EEPROM
# Specs: 2 Kbit (256 bytes), 8-byte page write buffer, 7-bit I2C address 0x50 (0xA0 >> 1),
#        internal write cycle time <= 5 ms.

import time


class EEPROM24LC02:
    """I2C driver for 24LC02 / 24LC02B (256-byte, 8-byte page) serial EEPROM."""

    DEFAULT_ADDR = 0x50  # 7-bit address (0xA0 in 8-bit STM32 HAL notation)
    PAGE_SIZE    = 8     # Bytes per write page
    TOTAL_SIZE   = 256   # Total capacity in bytes

    def __init__(self, i2c, addr=DEFAULT_ADDR, total_size=TOTAL_SIZE, page_size=PAGE_SIZE, write_delay_ms=6):
        self.i2c = i2c
        self.addr = addr
        self.total_size = int(total_size)
        self.page_size = int(page_size)
        self.write_delay_ms = int(write_delay_ms)

    @classmethod
    def mem_addr(cls, page, offset=0):
        """Convert (page, offset) into linear byte address."""
        return page * cls.PAGE_SIZE + offset

    def _check_bounds(self, mem_addr, length):
        if mem_addr < 0 or length < 0 or (mem_addr + length) > self.total_size:
            raise ValueError(
                "EEPROM range out of bounds: addr={}, len={}, size={}".format(
                    mem_addr, length, self.total_size
                )
            )

    def is_ready(self):
        """Return True if the EEPROM acknowledges its I2C address."""
        try:
            self.i2c.writeto(self.addr, b"")
            return True
        except OSError:
            return False

    def wait_ready(self, timeout_ms=20):
        """Wait for internal write cycle completion via ACK polling (max ~5 ms)."""
        start = time.ticks_ms()
        while time.ticks_diff(time.ticks_ms(), start) < timeout_ms:
            if self.is_ready():
                return True
            time.sleep_ms(1)
        time.sleep_ms(self.write_delay_ms)
        return self.is_ready()

    def read(self, mem_addr, length):
        """Read `length` bytes starting at `mem_addr` and return bytes."""
        self._check_bounds(mem_addr, length)
        if length == 0:
            return b""
        return self.i2c.readfrom_mem(self.addr, mem_addr, length)

    def read_into(self, mem_addr, buf):
        """Read bytes directly into pre-allocated buffer `buf`."""
        self._check_bounds(mem_addr, len(buf))
        if len(buf) > 0:
            self.i2c.readfrom_mem_into(self.addr, mem_addr, buf)

    def read_byte(self, mem_addr):
        return self.read(mem_addr, 1)[0]

    def write(self, mem_addr, data):
        """
        Write bytes/bytearray starting at `mem_addr`.
        Automatically splits writes across 8-byte page boundaries to prevent wraparound.
        """
        if isinstance(data, str):
            data = data.encode("ascii")
        mv = memoryview(data)
        total = len(mv)
        self._check_bounds(mem_addr, total)

        offset = 0
        while offset < total:
            cur_addr = mem_addr + offset
            space_in_page = self.page_size - (cur_addr % self.page_size)
            chunk_len = min(space_in_page, total - offset)

            self.i2c.writeto_mem(self.addr, cur_addr, mv[offset : offset + chunk_len])
            self.wait_ready()
            offset += chunk_len

    def write_byte(self, mem_addr, value):
        self.write(mem_addr, bytes((value & 0xFF,)))

    def update(self, mem_addr, data):
        """Write only if current EEPROM content differs (reduces write-cycle wear)."""
        if isinstance(data, str):
            data = data.encode("ascii")
        raw = bytes(data)
        if self.read(mem_addr, len(raw)) != raw:
            self.write(mem_addr, raw)
            return True
        return False

    def write_str(self, mem_addr, text):
        self.write(mem_addr, text.encode("ascii"))

    def read_str(self, mem_addr, length):
        return self.read(mem_addr, length).decode("ascii")

    def erase_all(self, fill_byte=0xFF):
        """Fill entire 256-byte EEPROM with `fill_byte` (default 0xFF)."""
        page = bytes((fill_byte & 0xFF,)) * self.page_size
        for addr in range(0, self.total_size, self.page_size):
            self.i2c.writeto_mem(self.addr, addr, page)
            self.wait_ready()
