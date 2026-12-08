# mfrc522.py - MicroPython driver for NXP MFRC522 (RC522) 13.56 MHz RFID/NFC reader
# Reference: RC522.PDF (NXP MFRC522 Rev. 3.4, Sections 8.1.2, 8.1.4, 8.5-8.8, 9, 10).
# Supports SPI Mode 0 (MFRC522 / MFRC522_SPI) and I2C Fast mode up to 400 kHz (MFRC522_I2C).
# Operating voltage: 2.5 - 3.6 V (typ 3.3 V; NOT 5 V tolerant).

from micropython import const
import time
from machine import Pin

FIFO_SIZE = const(64)
DEFAULT_I2C_ADDR = const(0x28)  # RC522.PDF Section 8.1.4.5: EA=0, ADR[2:0]=000

# MFRC522 Register Addresses (RC522.PDF Table 20, pp. 34-35)
REG_COMMAND      = const(0x01)
REG_COM_IEN      = const(0x02)
REG_DIV_IEN      = const(0x03)
REG_COM_IRQ      = const(0x04)
REG_DIV_IRQ      = const(0x05)
REG_ERROR        = const(0x06)
REG_STATUS1      = const(0x07)
REG_STATUS2      = const(0x08)
REG_FIFO_DATA    = const(0x09)
REG_FIFO_LEVEL   = const(0x0A)
REG_WATER_LEVEL  = const(0x0B)
REG_CONTROL      = const(0x0C)
REG_BIT_FRAMING  = const(0x0D)
REG_COLL         = const(0x0E)

REG_MODE         = const(0x11)
REG_TX_MODE      = const(0x12)
REG_RX_MODE      = const(0x13)
REG_TX_CONTROL   = const(0x14)
REG_TX_ASK       = const(0x15)
REG_TX_SEL       = const(0x16)
REG_RX_SEL       = const(0x17)
REG_RX_THRESHOLD = const(0x18)
REG_DEMOD        = const(0x19)
REG_MF_TX        = const(0x1C)
REG_MF_RX        = const(0x1D)
REG_SERIAL_SPEED = const(0x1F)

REG_CRC_RESULT_H = const(0x21)
REG_CRC_RESULT_L = const(0x22)
REG_MOD_WIDTH    = const(0x24)
REG_RF_CFG       = const(0x26)
REG_GS_N         = const(0x27)
REG_CW_GS_P      = const(0x28)
REG_MOD_GS_P     = const(0x29)
REG_T_MODE       = const(0x2A)
REG_T_PRESCALER  = const(0x2B)
REG_T_RELOAD_H   = const(0x2C)
REG_T_RELOAD_L   = const(0x2D)
REG_T_CNT_VAL_H  = const(0x2E)
REG_T_CNT_VAL_L  = const(0x2F)

REG_AUTO_TEST    = const(0x36)
REG_VERSION      = const(0x37)

# MFRC522 Commands (RC522.PDF Table 149, p. 67)
CMD_IDLE         = const(0x00)
CMD_MEM          = const(0x01)
CMD_GEN_RAND_ID  = const(0x02)
CMD_CALC_CRC     = const(0x03)
CMD_TRANSMIT     = const(0x04)
CMD_NO_CMD_CHG   = const(0x07)
CMD_RECEIVE      = const(0x08)
CMD_TRANSCEIVE   = const(0x0C)
CMD_MF_AUTHENT   = const(0x0E)
CMD_SOFT_RESET   = const(0x0F)

# ISO/IEC 14443-A & MIFARE PICC commands
PICC_REQA        = const(0x26)
PICC_WUPA        = const(0x52)
PICC_CT          = const(0x88)
PICC_SEL_CL1     = const(0x93)
PICC_SEL_CL2     = const(0x95)
PICC_SEL_CL3     = const(0x97)
PICC_HLTA        = const(0x50)
PICC_AUTH_KEY_A  = const(0x60)
PICC_AUTH_KEY_B  = const(0x61)
PICC_READ        = const(0x30)
PICC_WRITE       = const(0xA0)

DEFAULT_KEY = b"\xFF\xFF\xFF\xFF\xFF\xFF"

# Status codes (matching C99 driver)
OK               = const(0)
ERR_NO_TAG       = const(1)
ERR_TIMEOUT      = const(2)
ERR_COLLISION    = const(3)
ERR_CRC          = const(4)
ERR_COMM         = const(5)

_BIT_POWER_DOWN  = const(0x10)
_BIT_FLUSH_BUF   = const(0x80)
_BIT_START_SEND  = const(0x80)
_BIT_CRC_IRQ     = const(0x04)
_BIT_RX_IRQ      = const(0x20)
_BIT_IDLE_IRQ    = const(0x10)
_BIT_TIMER_IRQ   = const(0x01)
_BIT_CRYPTO1_ON  = const(0x08)

_ERR_PROTOCOL    = const(0x01)
_ERR_PARITY      = const(0x02)
_ERR_CRC         = const(0x04)
_ERR_COLL        = const(0x08)
_ERR_BUF_OVFL    = const(0x10)


def _to_out_pin(pin_or_num, value):
    if isinstance(pin_or_num, Pin):
        pin_or_num.init(Pin.OUT, value=value)
        return pin_or_num
    return Pin(int(pin_or_num), Pin.OUT, value=value)


class MFRC522Base:
    """Common protocol, RF, ISO/IEC 14443-A, and MIFARE Classic logic for MFRC522."""

    def __init__(self, rst=None):
        self.rst = _to_out_pin(rst, 1) if rst is not None else None
        self.last_sak = 0
        self.init()

    def init(self):
        """Reset and configure MFRC522 for ISO/IEC 14443-A 106 kBd operation."""
        if self.rst is not None:
            # RC522.PDF Section 8.8.1: NRSTPD LOW >= 100 ns; wait 50 ms for crystal
            self.rst.value(0)
            time.sleep_ms(2)
            self.rst.value(1)
            time.sleep_ms(50)
        else:
            self.soft_reset()

        self.write_reg(REG_TX_MODE, 0x00)
        self.write_reg(REG_RX_MODE, 0x00)
        self.write_reg(REG_MOD_WIDTH, 0x26)

        # RC522.PDF Section 8.5 (p. 30): TAuto=1, TPrescaler=169 -> 25 us tick; reload 1000 -> 25 ms
        self.write_reg(REG_T_MODE, 0x80)
        self.write_reg(REG_T_PRESCALER, 0xA9)
        self.write_reg(REG_T_RELOAD_H, 0x03)
        self.write_reg(REG_T_RELOAD_L, 0xE8)

        # Force 100% ASK modulation; CRC preset 0x6363, TxWaitRF=1
        self.write_reg(REG_TX_ASK, 0x40)
        self.write_reg(REG_MODE, 0x3D)
        self.antenna_on()

    def read_reg(self, reg):
        raise NotImplementedError

    def write_reg(self, reg, val):
        raise NotImplementedError

    def read_reg_buf(self, reg, length):
        raise NotImplementedError

    def write_reg_buf(self, reg, data):
        raise NotImplementedError

    def set_bitmask(self, reg, mask):
        self.write_reg(reg, self.read_reg(reg) | mask)

    def clear_bitmask(self, reg, mask):
        self.write_reg(reg, self.read_reg(reg) & (~mask & 0xFF))

    def soft_reset(self):
        """Issue SoftReset command and wait up to 50 ms for oscillator ready."""
        self.write_reg(REG_COMMAND, CMD_SOFT_RESET)
        t0 = time.ticks_ms()
        while time.ticks_diff(time.ticks_ms(), t0) < 50:
            time.sleep_ms(1)
            if (self.read_reg(REG_COMMAND) & _BIT_POWER_DOWN) == 0:
                return
        raise OSError("MFRC522 reset timeout")

    def get_version(self):
        """Read VersionReg (0x37); typical values: 0x90, 0x91, 0x92."""
        return self.read_reg(REG_VERSION)

    def antenna_on(self):
        val = self.read_reg(REG_TX_CONTROL)
        if (val & 0x03) != 0x03:
            self.write_reg(REG_TX_CONTROL, val | 0x03)

    def antenna_off(self):
        self.clear_bitmask(REG_TX_CONTROL, 0x03)

    def set_antenna_gain(self, gain):
        """Set receiver gain 0..7 (18..48 dB per RC522.PDF Table 98, p. 56)."""
        gain = int(gain)
        if not 0 <= gain <= 7:
            raise ValueError("gain must be 0..7")
        self.write_reg(REG_RF_CFG, gain << 4)

    def get_antenna_gain(self):
        """Return receiver gain 0..7."""
        return (self.read_reg(REG_RF_CFG) >> 4) & 0x07

    def power_down(self, hard=False):
        """Enter soft power-down (or hard power-down if `rst` pin was given and `hard=True`)."""
        if hard and self.rst is not None:
            self.rst.value(0)
            return
        self.set_bitmask(REG_COMMAND, _BIT_POWER_DOWN)

    def wake_up(self):
        """Exit hard or soft power-down and wait until oscillator is ready."""
        if self.rst is not None and self.rst.value() == 0:
            self.rst.value(1)
            time.sleep_ms(50)
        self.clear_bitmask(REG_COMMAND, _BIT_POWER_DOWN)
        t0 = time.ticks_ms()
        while time.ticks_diff(time.ticks_ms(), t0) < 50:
            if (self.read_reg(REG_COMMAND) & _BIT_POWER_DOWN) == 0:
                return
            time.sleep_ms(1)
        raise OSError("MFRC522 wake_up timeout")

    def calc_crc(self, data):
        """Compute 2-byte ISO/IEC 14443-A CRC via MFRC522 CRC coprocessor."""
        if not data or len(data) > FIFO_SIZE:
            raise ValueError("data length must be 1..64")
        self.write_reg(REG_COMMAND, CMD_IDLE)
        self.write_reg(REG_DIV_IRQ, _BIT_CRC_IRQ)
        self.write_reg(REG_FIFO_LEVEL, _BIT_FLUSH_BUF)
        self.write_reg_buf(REG_FIFO_DATA, data)
        self.write_reg(REG_COMMAND, CMD_CALC_CRC)

        t0 = time.ticks_ms()
        while True:
            if self.read_reg(REG_DIV_IRQ) & _BIT_CRC_IRQ:
                break
            if time.ticks_diff(time.ticks_ms(), t0) >= 20:
                self.write_reg(REG_COMMAND, CMD_IDLE)
                return None
        self.write_reg(REG_COMMAND, CMD_IDLE)
        return bytes((self.read_reg(REG_CRC_RESULT_L), self.read_reg(REG_CRC_RESULT_H)))

    def _communicate(self, command, wait_irq, tx_data, tx_last_bits=0, check_crc=False):
        if not tx_data or len(tx_data) > FIFO_SIZE:
            raise ValueError("tx_data length must be 1..64")

        self.write_reg(REG_COMMAND, CMD_IDLE)
        self.write_reg(REG_COM_IRQ, 0x7F)
        self.write_reg(REG_FIFO_LEVEL, _BIT_FLUSH_BUF)
        self.write_reg_buf(REG_FIFO_DATA, tx_data)
        self.write_reg(REG_BIT_FRAMING, tx_last_bits & 0x07)
        self.write_reg(REG_COMMAND, command)
        if command == CMD_TRANSCEIVE:
            self.set_bitmask(REG_BIT_FRAMING, _BIT_START_SEND)

        t0 = time.ticks_ms()
        while True:
            irq = self.read_reg(REG_COM_IRQ)
            if irq & wait_irq:
                break
            if irq & _BIT_TIMER_IRQ:
                return ERR_NO_TAG, b"", 0
            if time.ticks_diff(time.ticks_ms(), t0) >= 40:
                self.write_reg(REG_COMMAND, CMD_IDLE)
                return ERR_TIMEOUT, b"", 0

        err = self.read_reg(REG_ERROR)
        if err & (_ERR_BUF_OVFL | _ERR_PARITY | _ERR_PROTOCOL):
            return ERR_COMM, b"", 0
        if err & _ERR_COLL:
            return ERR_COLLISION, b"", 0
        if err & _ERR_CRC:
            return ERR_CRC, b"", 0

        fifo_len = min(FIFO_SIZE, self.read_reg(REG_FIFO_LEVEL))
        rx = self.read_reg_buf(REG_FIFO_DATA, fifo_len)
        valid_bits = self.read_reg(REG_CONTROL) & 0x07

        if check_crc:
            if len(rx) < 3:
                return ERR_CRC, rx, valid_bits
            crc = self.calc_crc(rx[:-2])
            if crc is None or rx[-2:] != crc:
                return ERR_CRC, rx, valid_bits

        return OK, rx, valid_bits

    def transceive(self, tx_data, tx_last_bits=0, check_crc=False):
        """Exchange data with a PICC; returns (status, rx_bytes, rx_valid_bits)."""
        return self._communicate(
            CMD_TRANSCEIVE, _BIT_RX_IRQ | _BIT_IDLE_IRQ, tx_data, tx_last_bits, check_crc
        )

    def request(self, req_mode=PICC_REQA):
        """Send REQA (0x26) or WUPA (0x52); returns 2-byte ATQA or None."""
        self.clear_bitmask(REG_COLL, 0x80)
        st, rx, valid_bits = self.transceive(bytes((req_mode & 0xFF,)), tx_last_bits=7)
        if st != OK or len(rx) != 2 or valid_bits != 0:
            return None
        return rx

    def _anticoll_level(self, sel_cmd):
        self.clear_bitmask(REG_COLL, 0x80)
        st, rx, valid_bits = self.transceive(bytes((sel_cmd, 0x20)))
        if st != OK or len(rx) != 5 or valid_bits != 0:
            return None
        if (rx[0] ^ rx[1] ^ rx[2] ^ rx[3]) != rx[4]:
            return None
        return rx

    def _select_level(self, sel_cmd, uid_bcc):
        tx = bytearray(9)
        tx[0] = sel_cmd
        tx[1] = 0x70
        tx[2:7] = uid_bcc
        crc = self.calc_crc(tx[:7])
        if crc is None:
            return None
        tx[7:9] = crc
        st, rx, valid_bits = self.transceive(tx, check_crc=True)
        if st != OK or len(rx) != 3 or valid_bits != 0:
            return None
        return rx[0]

    def select_card(self):
        """Run full ISO/IEC 14443-A anticollision + cascade select; returns UID bytes or None."""
        uid = bytearray()
        for sel_cmd in (PICC_SEL_CL1, PICC_SEL_CL2, PICC_SEL_CL3):
            uid_bcc = self._anticoll_level(sel_cmd)
            if uid_bcc is None:
                return None
            sak = self._select_level(sel_cmd, uid_bcc)
            if sak is None:
                return None
            if (sak & 0x04) and uid_bcc[0] == PICC_CT and sel_cmd != PICC_SEL_CL3:
                uid.extend(uid_bcc[1:4])
            else:
                uid.extend(uid_bcc[0:4])
                self.last_sak = sak
                return bytes(uid)
        return None

    def read_uid(self, req_mode=PICC_REQA):
        """Poll for a card (REQA/WUPA) and return its 4-, 7-, or 10-byte UID, or None."""
        if self.request(req_mode) is None:
            return None
        return self.select_card()

    def halt(self):
        """Put active PICC into HALT state (HLTA); returns True on success."""
        crc = self.calc_crc(b"\x50\x00")
        if crc is None:
            return False
        st, _, _ = self.transceive(b"\x50\x00" + crc)
        return st in (OK, ERR_NO_TAG, ERR_TIMEOUT)

    def auth(self, auth_mode, block_addr, key, uid):
        """Authenticate MIFARE Classic block (PICC_AUTH_KEY_A or PICC_AUTH_KEY_B)."""
        if auth_mode not in (PICC_AUTH_KEY_A, PICC_AUTH_KEY_B):
            raise ValueError("auth_mode must be PICC_AUTH_KEY_A (0x60) or PICC_AUTH_KEY_B (0x61)")
        if not 0 <= block_addr <= 255:
            raise ValueError("block_addr must be 0..255")
        if len(key) != 6:
            raise ValueError("key must be 6 bytes")
        if len(uid) < 4 or len(uid) > 10:
            raise ValueError("uid must be 4..10 bytes")

        # RC522.PDF Section 10.3.1.9 (p. 69): 12 bytes written to FIFO before MFAuthent
        buf = bytearray(12)
        buf[0] = auth_mode
        buf[1] = block_addr
        buf[2:8] = key
        buf[8:12] = uid[-4:]

        st, _, _ = self._communicate(CMD_MF_AUTHENT, _BIT_IDLE_IRQ, buf)
        if st != OK:
            return False
        return (self.read_reg(REG_STATUS2) & _BIT_CRYPTO1_ON) != 0

    def stop_crypto1(self):
        """Clear MFCrypto1On bit after MIFARE session before selecting another card."""
        self.clear_bitmask(REG_STATUS2, _BIT_CRYPTO1_ON)

    def read_block(self, block_addr):
        """Read 16 bytes from a MIFARE block; returns bytes(16) or None."""
        if not 0 <= block_addr <= 255:
            raise ValueError("block_addr must be 0..255")
        cmd = bytes((PICC_READ, block_addr))
        crc = self.calc_crc(cmd)
        if crc is None:
            return None
        st, rx, _ = self.transceive(cmd + crc, check_crc=True)
        if st != OK or len(rx) != 18:
            return None
        return rx[:16]

    def _mifare_ack_transceive(self, payload):
        st, rx, valid_bits = self.transceive(payload)
        return st == OK and len(rx) == 1 and valid_bits == 4 and (rx[0] & 0x0F) == 0x0A

    def write_block(self, block_addr, data):
        """Write 16 bytes to a MIFARE block; returns True on success."""
        if not 0 <= block_addr <= 255:
            raise ValueError("block_addr must be 0..255")
        if len(data) != 16:
            raise ValueError("data must be 16 bytes")

        cmd = bytes((PICC_WRITE, block_addr))
        crc = self.calc_crc(cmd)
        if crc is None or not self._mifare_ack_transceive(cmd + crc):
            return False

        crc = self.calc_crc(data)
        if crc is None:
            return False
        return self._mifare_ack_transceive(bytes(data) + crc)


class MFRC522(MFRC522Base):
    """SPI driver for NXP MFRC522 (RC522) 13.56 MHz RFID/NFC reader."""

    def __init__(self, spi, cs, rst=None):
        """
        Args:
            spi: Configured machine.SPI (or SoftSPI) with polarity=0, phase=0, <= 10 MHz.
            cs: GPIO number or Pin connected to NSS/SDA (active LOW).
            rst: Optional GPIO number or Pin connected to NRSTPD/RST (active LOW).
                 If None, SoftReset is used during initialization.
        """
        self.spi = spi
        self.cs = _to_out_pin(cs, 1)
        self._tx2 = bytearray(2)
        self._rx2 = bytearray(2)
        super().__init__(rst=rst)

    def init(self):
        self.cs.value(1)
        super().init()

    def read_reg(self, reg):
        """Read a single 8-bit register over SPI (RC522.PDF Tables 6 & 8)."""
        self._tx2[0] = ((reg << 1) & 0x7E) | 0x80
        self._tx2[1] = 0x00
        self.cs.value(0)
        self.spi.write_readinto(self._tx2, self._rx2)
        self.cs.value(1)
        return self._rx2[1]

    def write_reg(self, reg, val):
        """Write a single 8-bit register over SPI (RC522.PDF Tables 7 & 8)."""
        self._tx2[0] = (reg << 1) & 0x7E
        self._tx2[1] = val & 0xFF
        self.cs.value(0)
        self.spi.write(self._tx2)
        self.cs.value(1)

    def read_reg_buf(self, reg, length):
        """Read `length` bytes from a register over SPI (e.g. FIFODataReg)."""
        if length < 0 or length > FIFO_SIZE:
            raise ValueError("length must be 0..64")
        if length == 0:
            return b""
        addr = ((reg << 1) & 0x7E) | 0x80
        tx = bytearray(length + 1)
        rx = bytearray(length + 1)
        for i in range(length):
            tx[i] = addr
        tx[length] = 0x00
        self.cs.value(0)
        self.spi.write_readinto(tx, rx)
        self.cs.value(1)
        return bytes(rx[1:])

    def write_reg_buf(self, reg, data):
        """Write a buffer to a register over SPI (e.g. FIFODataReg)."""
        if len(data) > FIFO_SIZE:
            raise ValueError("data length must be <= 64")
        if not data:
            return
        tx = bytearray(len(data) + 1)
        tx[0] = (reg << 1) & 0x7E
        tx[1:] = data
        self.cs.value(0)
        self.spi.write(tx)
        self.cs.value(1)


MFRC522_SPI = MFRC522


class MFRC522_I2C(MFRC522Base):
    """I2C driver for NXP MFRC522 (RC522) (RC522.PDF Section 8.1.4, default addr 0x28)."""

    def __init__(self, i2c, addr=DEFAULT_I2C_ADDR, rst=None):
        """
        Args:
            i2c: Configured machine.I2C (up to 400 kHz Fast mode).
            addr: 7-bit I2C address (0x28..0x2F when EA=0; default 0x28).
            rst: Optional GPIO number or Pin connected to NRSTPD/RST (active LOW).
        """
        self.i2c = i2c
        self.addr = int(addr)
        self._rx1 = bytearray(1)
        self._tx2 = bytearray(2)
        super().__init__(rst=rst)

    def read_reg(self, reg):
        """Read a single 8-bit register over I2C (RC522.PDF Section 8.1.4.7, Fig. 17)."""
        self.i2c.readfrom_mem_into(self.addr, reg & 0x3F, self._rx1)
        return self._rx1[0]

    def write_reg(self, reg, val):
        """Write a single 8-bit register over I2C (RC522.PDF Section 8.1.4.6, Fig. 17)."""
        self._tx2[0] = reg & 0x3F
        self._tx2[1] = val & 0xFF
        self.i2c.writeto(self.addr, self._tx2)

    def read_reg_buf(self, reg, length):
        """Read `length` bytes from a register over I2C (e.g. FIFODataReg)."""
        if length < 0 or length > FIFO_SIZE:
            raise ValueError("length must be 0..64")
        if length == 0:
            return b""
        return bytes(self.i2c.readfrom_mem(self.addr, reg & 0x3F, length))

    def write_reg_buf(self, reg, data):
        """Write a buffer to a register over I2C (e.g. FIFODataReg)."""
        if len(data) > FIFO_SIZE:
            raise ValueError("data length must be <= 64")
        if not data:
            return
        tx = bytearray(len(data) + 1)
        tx[0] = reg & 0x3F
        tx[1:] = data
        self.i2c.writeto(self.addr, tx)
