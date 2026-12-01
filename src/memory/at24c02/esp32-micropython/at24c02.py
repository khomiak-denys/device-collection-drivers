# at24c02.py - MicroPython I2C driver for AT24C02 / AT24C02C EEPROM
# Specs: 2 Kbit (256 bytes), 8-byte page buffer, 7-bit I2C address 0x50..0x57 (via A2/A1/A0),
#        write cycle time tWR <= 5 ms (up to 10 ms on legacy revisions), optional WP pin.

import time
from machine import Pin


class AT24C02:
    """I2C driver for AT24C02 256-byte EEPROM with A2/A1/A0 addressing and optional WP pin."""

    BASE_ADDR  = 0x50  # 0b1010_A2_A1_A0 -> 0x50..0x57
    PAGE_SIZE  = 8
    TOTAL_SIZE = 256

    def __init__(
        self,
        i2c,
        addr=None,
        a2=0,
        a1=0,
        a0=0,
        wp_pin=None,
        write_delay_ms=10,
    ):
        """
        Args:
            i2c: Initialized machine.I2C instance.
            addr: Explicit 7-bit I2C address (0x50..0x57). If None, computed from a2/a1/a0.
            a2, a1, a0: Hardware address pin states (0 or 1) used when addr is None.
            wp_pin: Optional GPIO number or Pin connected to AT24C02 WP (pin 7).
                    When provided, WP is kept HIGH (protected) and pulled LOW only during writes.
            write_delay_ms: Fallback delay if ACK polling is not supported.
        """
        self.i2c = i2c
        if addr is None:
            self.addr = self.BASE_ADDR | ((a2 & 1) << 2) | ((a1 & 1) << 1) | (a0 & 1)
        else:
            self.addr = int(addr)
        self.write_delay_ms = int(write_delay_ms)

        self.wp = None
        if wp_pin is not None:
            self.wp = wp_pin if isinstance(wp_pin, Pin) else Pin(wp_pin, Pin.OUT, value=1)

    @classmethod
    def make_addr(cls, a2=0, a1=0, a0=0):
        return cls.BASE_ADDR | ((a2 & 1) << 2) | ((a1 & 1) << 1) | (a0 & 1)

    @classmethod
    def mem_addr(cls, page, offset=0):
        return page * cls.PAGE_SIZE + offset

    def set_write_protect(self, enabled):
        """Control hardware WP pin if configured (True=read-only, False=writable)."""
        if self.wp is not None:
            self.wp.value(1 if enabled else 0)

    def _check_bounds(self, mem_addr, length):
        if mem_addr < 0 or length < 0 or (mem_addr + length) > self.TOTAL_SIZE:
            raise ValueError(
                "AT24C02 range out of bounds: addr={}, len={}, size={}".format(
                    mem_addr, length, self.TOTAL_SIZE
                )
            )

    def is_ready(self):
        """Return True if AT24C02 acknowledges its I2C address."""
        try:
            self.i2c.writeto(self.addr, b"")
            return True
        except OSError:
            return False

    def wait_ready(self, timeout_ms=20):
        """Wait for internal write cycle via ACK polling."""
        start = time.ticks_ms()
        while time.ticks_diff(time.ticks_ms(), start) < timeout_ms:
            if self.is_ready():
                return True
            time.sleep_ms(1)
        time.sleep_ms(self.write_delay_ms)
        return self.is_ready()

    def read(self, mem_addr, length):
        self._check_bounds(mem_addr, length)
        if length == 0:
            return b""
        return self.i2c.readfrom_mem(self.addr, mem_addr, length)

    def read_into(self, mem_addr, buf):
        self._check_bounds(mem_addr, len(buf))
        if len(buf) > 0:
            self.i2c.readfrom_mem_into(self.addr, mem_addr, buf)

    def read_byte(self, mem_addr):
        return self.read(mem_addr, 1)[0]

    def write(self, mem_addr, data, verify=False):
        """
        Write bytes/str starting at `mem_addr` with automatic 8-byte page splitting.
        If verify=True, reads back and raises OSError if mismatch (catches WP=HIGH).
        """
        if isinstance(data, str):
            data = data.encode("ascii")
        mv = memoryview(data)
        total = len(mv)
        self._check_bounds(mem_addr, total)
        if total == 0:
            return

        self.set_write_protect(False)
        try:
            offset = 0
            while offset < total:
                cur_addr = mem_addr + offset
                page_space = self.PAGE_SIZE - (cur_addr % self.PAGE_SIZE)
                chunk_len = min(page_space, total - offset)

                self.i2c.writeto_mem(self.addr, cur_addr, mv[offset : offset + chunk_len])
                self.wait_ready()
                offset += chunk_len
        finally:
            self.set_write_protect(True)

        if verify and self.read(mem_addr, total) != bytes(mv):
            raise OSError("AT24C02 write verification failed (check WP pin)")

    def write_byte(self, mem_addr, value, verify=False):
        self.write(mem_addr, bytes((value & 0xFF,)), verify=verify)

    def update(self, mem_addr, data, verify=False):
        """Write only if current EEPROM data differs (saves write cycles)."""
        if isinstance(data, str):
            data = data.encode("ascii")
        raw = bytes(data)
        if self.read(mem_addr, len(raw)) != raw:
            self.write(mem_addr, raw, verify=verify)
            return True
        return False

    def write_str(self, mem_addr, text, verify=False):
        self.write(mem_addr, text.encode("ascii"), verify=verify)

    def read_str(self, mem_addr, length):
        return self.read(mem_addr, length).decode("ascii")

    def erase_all(self, fill_byte=0xFF):
        """Fill all 256 bytes with `fill_byte` (default 0xFF)."""
        page = bytes((fill_byte & 0xFF,)) * self.PAGE_SIZE
        self.set_write_protect(False)
        try:
            for addr in range(0, self.TOTAL_SIZE, self.PAGE_SIZE):
                self.i2c.writeto_mem(self.addr, addr, page)
                self.wait_ready()
        finally:
            self.set_write_protect(True)
