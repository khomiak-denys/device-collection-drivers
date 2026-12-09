# bmp280.py - MicroPython driver for Bosch BMP280 digital pressure & temperature sensor (I2C)
# Reference: BMP280.PDF (Bosch Sensortec BST-BMP280-DS001-19 Rev. 1.19).
# Supply: VDD = 1.71..3.6 V, VDDIO = 1.2..3.6 V (NOT 5 V tolerant).
# I2C addresses: 0x76 (SDO=GND, default) or 0x77 (SDO=VDDIO), CSB tied to VDDIO.

from micropython import const
import time
import math

ADDR_LOW       = const(0x76)
ADDR_HIGH      = const(0x77)
CHIP_ID        = const(0x58)
BME280_CHIP_ID = const(0x60)  # BME280 shares BMP280 T/P registers & compensation
SOFT_RESET_CMD = const(0xB6)

# Register map (BMP280.PDF Table 18, p. 24; BME280 humidity regs 0xA1, 0xE1..0xE7, 0xF2, 0xFD..0xFE)
REG_CALIB_START   = const(0x88)  # 24 bytes: 0x88..0x9F
REG_DIG_H1        = const(0xA1)
REG_ID            = const(0xD0)
REG_RESET         = const(0xE0)
REG_CALIB_H_START = const(0xE1)  # 7 bytes: 0xE1..0xE7
REG_CTRL_HUM      = const(0xF2)
REG_STATUS        = const(0xF3)
REG_CTRL_MEAS     = const(0xF4)
REG_CONFIG        = const(0xF5)
REG_PRESS_MSB     = const(0xF7)  # 6 bytes (BMP280) or 8 bytes (BME280)

# Power modes (Table 10, p. 15)
MODE_SLEEP  = const(0x00)
MODE_FORCED = const(0x01)
MODE_NORMAL = const(0x03)

# Oversampling settings (Tables 21-22, pp. 25-26)
OSRS_SKIP = const(0x00)
OSRS_X1   = const(0x01)
OSRS_X2   = const(0x02)
OSRS_X4   = const(0x03)
OSRS_X8   = const(0x04)
OSRS_X16  = const(0x05)

# IIR filter coefficients (Table 6 & Table 23, pp. 14, 26)
FILTER_OFF = const(0x00)
FILTER_2   = const(0x01)
FILTER_4   = const(0x02)
FILTER_8   = const(0x03)
FILTER_16  = const(0x04)

# Standby time in normal mode (Table 11, p. 17)
STANDBY_0_5_MS  = const(0x00)
STANDBY_62_5_MS = const(0x01)
STANDBY_125_MS  = const(0x02)
STANDBY_250_MS  = const(0x03)
STANDBY_500_MS  = const(0x04)
STANDBY_1000_MS = const(0x05)
STANDBY_2000_MS = const(0x06)
STANDBY_4000_MS = const(0x07)

_STATUS_MEASURING = const(0x08)
_STATUS_IM_UPDATE = const(0x01)


def _u16_le(buf, offset):
    return buf[offset] | (buf[offset + 1] << 8)


def _s16_le(buf, offset):
    v = buf[offset] | (buf[offset + 1] << 8)
    return v - 0x10000 if (v & 0x8000) else v


class BMP280:
    """I2C driver for Bosch BMP280 digital barometric pressure and temperature sensor."""

    def __init__(
        self,
        i2c,
        addr=ADDR_LOW,
        mode=MODE_NORMAL,
        osrs_t=OSRS_X2,
        osrs_p=OSRS_X16,
        iir_filter=FILTER_4,
        standby=STANDBY_62_5_MS,
    ):
        self.i2c = i2c
        self.addr = int(addr)
        if self.addr not in (ADDR_LOW, ADDR_HIGH):
            raise ValueError("addr must be 0x76 or 0x77")

        self._tx1 = bytearray(1)
        self._rx1 = bytearray(1)
        self._raw6 = bytearray(6)
        self._raw8 = bytearray(8)
        self._t_fine = 0
        self.osrs_h = OSRS_X1

        chip_id = self.read_id()
        if chip_id not in (CHIP_ID, BME280_CHIP_ID):
            raise OSError("Unexpected BMP280 chip ID: 0x{:02X} (expected 0x58 or 0x60)".format(chip_id))
        self.chip_id = chip_id
        self.has_humidity = (chip_id == BME280_CHIP_ID)

        self.soft_reset()
        self._load_calibration()
        self.configure(mode=mode, osrs_t=osrs_t, osrs_p=osrs_p, iir_filter=iir_filter, standby=standby)

    def _write_reg(self, reg, val):
        self._tx1[0] = val & 0xFF
        self.i2c.writeto_mem(self.addr, reg & 0xFF, self._tx1)

    def _read_u8(self, reg):
        self.i2c.readfrom_mem_into(self.addr, reg & 0xFF, self._rx1)
        return self._rx1[0]

    def read_id(self):
        """Return Chip ID (0x58 for BMP280, register 0xD0)."""
        return self._read_u8(REG_ID)

    def soft_reset(self):
        """Reset sensor via 0xE0=0xB6 and wait for NVM calibration copy."""
        self._write_reg(REG_RESET, SOFT_RESET_CMD)
        time.sleep_ms(3)
        for _ in range(20):
            if (self._read_u8(REG_STATUS) & _STATUS_IM_UPDATE) == 0:
                return
            time.sleep_ms(2)
        raise OSError("BMP280 NVM copy timeout after reset")

    def _load_calibration(self):
        c = self.i2c.readfrom_mem(self.addr, REG_CALIB_START, 24)
        self.dig_T1 = _u16_le(c, 0)
        self.dig_T2 = _s16_le(c, 2)
        self.dig_T3 = _s16_le(c, 4)
        self.dig_P1 = _u16_le(c, 6)
        self.dig_P2 = _s16_le(c, 8)
        self.dig_P3 = _s16_le(c, 10)
        self.dig_P4 = _s16_le(c, 12)
        self.dig_P5 = _s16_le(c, 14)
        self.dig_P6 = _s16_le(c, 16)
        self.dig_P7 = _s16_le(c, 18)
        self.dig_P8 = _s16_le(c, 20)
        self.dig_P9 = _s16_le(c, 22)

        if self.has_humidity:
            self.dig_H1 = self._read_u8(REG_DIG_H1)
            h = self.i2c.readfrom_mem(self.addr, REG_CALIB_H_START, 7)
            self.dig_H2 = _s16_le(h, 0)
            self.dig_H3 = h[2]
            h4 = (h[3] << 4) | (h[4] & 0x0F)
            self.dig_H4 = h4 - 0x1000 if (h4 & 0x800) else h4
            h5 = (h[5] << 4) | ((h[4] >> 4) & 0x0F)
            self.dig_H5 = h5 - 0x1000 if (h5 & 0x800) else h5
            self.dig_H6 = h[6] - 0x100 if (h[6] & 0x80) else h[6]

    def is_measuring(self):
        """Return True while a conversion is in progress."""
        return (self._read_u8(REG_STATUS) & _STATUS_MEASURING) != 0

    def configure(
        self,
        mode=MODE_NORMAL,
        osrs_t=OSRS_X2,
        osrs_p=OSRS_X16,
        iir_filter=FILTER_4,
        standby=STANDBY_62_5_MS,
    ):
        """Configure power mode, oversampling, IIR filter, and normal-mode standby time."""
        if mode not in (MODE_SLEEP, MODE_FORCED, MODE_NORMAL):
            raise ValueError("invalid mode")
        if not (0 <= osrs_t <= 5) or not (0 <= osrs_p <= 5):
            raise ValueError("osrs_t and osrs_p must be 0..5")
        if not (0 <= iir_filter <= 4):
            raise ValueError("iir_filter must be 0..4")
        if not (0 <= standby <= 7):
            raise ValueError("standby must be 0..7")

        # Section 4.3.5 (p. 26): enter sleep mode before writing config
        self._write_reg(REG_CTRL_MEAS, MODE_SLEEP)
        if self.has_humidity:
            # BME280: ctrl_hum (0xF2) only takes effect after writing ctrl_meas (0xF4)
            self._write_reg(REG_CTRL_HUM, self.osrs_h & 0x07)
        self._write_reg(REG_CONFIG, ((standby & 0x07) << 5) | ((iir_filter & 0x07) << 2))
        self._write_reg(
            REG_CTRL_MEAS,
            ((osrs_t & 0x07) << 5) | ((osrs_p & 0x07) << 2) | (mode & 0x03),
        )
        self.osrs_t = osrs_t
        self.osrs_p = osrs_p
        self.mode = mode

    def trigger_forced(self):
        """Trigger one forced measurement and wait until conversion finishes."""
        self._write_reg(
            REG_CTRL_MEAS,
            ((self.osrs_t & 0x07) << 5) | ((self.osrs_p & 0x07) << 2) | MODE_FORCED,
        )
        for _ in range(60):
            time.sleep_ms(2)
            if not self.is_measuring():
                return
        raise OSError("BMP280 forced measurement timeout")

    def _read_raw_all(self):
        if self.has_humidity:
            self.i2c.readfrom_mem_into(self.addr, REG_PRESS_MSB, self._raw8)
            raw = self._raw8
            adc_p = (raw[0] << 12) | (raw[1] << 4) | (raw[2] >> 4)
            adc_t = (raw[3] << 12) | (raw[4] << 4) | (raw[5] >> 4)
            adc_h = (raw[6] << 8) | raw[7]
            return adc_t, adc_p, adc_h
        self.i2c.readfrom_mem_into(self.addr, REG_PRESS_MSB, self._raw6)
        raw = self._raw6
        adc_p = (raw[0] << 12) | (raw[1] << 4) | (raw[2] >> 4)
        adc_t = (raw[3] << 12) | (raw[4] << 4) | (raw[5] >> 4)
        return adc_t, adc_p, 0

    def read_raw(self):
        """Burst-read 20-bit uncompensated (adc_t, adc_p) from 0xF7..0xFC (Section 3.9)."""
        adc_t, adc_p, _ = self._read_raw_all()
        return adc_t, adc_p

    def compensate_humidity(self, adc_h):
        """Compensate raw 16-bit humidity (BME280 formula, returns Q22.10 %RH * 1024)."""
        v = self._t_fine - 76800
        v = (
            ((((adc_h << 14) - (self.dig_H4 << 20) - (self.dig_H5 * v)) + 16384) >> 15)
            * (
                (
                    (
                        (
                            (((v * self.dig_H6) >> 10) * (((v * self.dig_H3) >> 11) + 32768))
                            >> 10
                        )
                        + 2097152
                    )
                    * self.dig_H2
                    + 8192
                )
                >> 14
            )
        )
        v = v - (((((v >> 15) * (v >> 15)) >> 7) * self.dig_H1) >> 4)
        if v < 0:
            v = 0
        elif v > 419430400:
            v = 419430400
        return v >> 12

    def compensate(self, adc_t, adc_p):
        """Compensate raw 20-bit ADC values (BMP280.PDF Section 3.11.3, p. 22)."""
        var1 = (((adc_t >> 3) - (self.dig_T1 << 1)) * self.dig_T2) >> 11
        var2 = (((((adc_t >> 4) - self.dig_T1) * ((adc_t >> 4) - self.dig_T1)) >> 12) * self.dig_T3) >> 14
        self._t_fine = var1 + var2
        t_x100 = (self._t_fine * 5 + 128) >> 8

        var1_p = self._t_fine - 128000
        var2_p = var1_p * var1_p * self.dig_P6
        var2_p = var2_p + ((var1_p * self.dig_P5) << 17)
        var2_p = var2_p + (self.dig_P4 << 35)
        var1_p = ((var1_p * var1_p * self.dig_P3) >> 8) + ((var1_p * self.dig_P2) << 12)
        var1_p = (((1 << 47) + var1_p) * self.dig_P1) >> 33

        if var1_p == 0:
            p_q24_8 = 0
        else:
            p = 1048576 - adc_p
            p = ((p << 31) - var2_p) * 3125 // var1_p
            var1_p = (self.dig_P9 * (p >> 13) * (p >> 13)) >> 25
            var2_p = (self.dig_P8 * p) >> 19
            p = ((p + var1_p + var2_p) >> 8) + (self.dig_P7 << 4)
            p_q24_8 = p if p > 0 else 0

        return t_x100, p_q24_8

    def read(self):
        """Return (temp_c, pressure_hpa); triggers forced measurement if in sleep mode."""
        if self.mode == MODE_SLEEP:
            self.trigger_forced()
        adc_t, adc_p = self.read_raw()
        t_x100, p_q24_8 = self.compensate(adc_t, adc_p)
        temp_c = t_x100 / 100.0
        pressure_hpa = (p_q24_8 / 256.0) / 100.0
        return temp_c, pressure_hpa

    def read_all(self, sea_level_hpa=1013.25):
        """Return dict with temp_c, pressure_pa, pressure_hpa, pressure_mmhg, altitude_m, humidity_pct."""
        if self.mode == MODE_SLEEP:
            self.trigger_forced()
        adc_t, adc_p, adc_h = self._read_raw_all()
        t_x100, p_q24_8 = self.compensate(adc_t, adc_p)
        temp_c = t_x100 / 100.0
        pressure_pa = p_q24_8 / 256.0
        pressure_hpa = pressure_pa / 100.0
        pressure_mmhg = pressure_pa * 0.0075006168
        alt_m = 44330.0 * (1.0 - math.pow(pressure_hpa / sea_level_hpa, 0.190294957))
        humidity_pct = round(self.compensate_humidity(adc_h) / 1024.0, 1) if self.has_humidity else None
        return {
            "temp_c": round(temp_c, 2),
            "pressure_pa": round(pressure_pa, 1),
            "pressure_hpa": round(pressure_hpa, 2),
            "pressure_mmhg": round(pressure_mmhg, 1),
            "altitude_m": round(alt_m, 1),
            "humidity_pct": humidity_pct,
        }

    def altitude(self, sea_level_hpa=1013.25):
        """Estimate barometric altitude in meters relative to `sea_level_hpa`."""
        _, pressure_hpa = self.read()
        return 44330.0 * (1.0 - math.pow(pressure_hpa / sea_level_hpa, 0.190294957))
