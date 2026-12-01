# mq3.py - MicroPython driver for MQ-3 Alcohol Gas Sensor
# Based on Hanwei Electronics MQ-3 datasheets (MQ3.pdf & MQ-3.pdf):
#   - Heater voltage VH: 5.0V +/- 0.1V (~150-180 mA, RH ~ 31-33 Ohm)
#   - Circuit voltage Vc: 5.0V +/- 0.1V
#   - Sensing resistance: Rs = (Vc / VRL - 1) * RL
#   - Clean air ratio: Rs / R0 ~= 60 (Fig. 2, where R0 is Rs at 0.4 mg/L alcohol)
#   - Sensitivity curve: C (mg/L) ~= 0.4 * (Rs / R0)^(-1.43), 0.4 mg/L ~= 200 ppm

import time
from machine import ADC, Pin


class MQ3:
    """Driver for the MQ-3 semiconductor alcohol gas sensor (analog AO + optional digital DO)."""

    # Datasheet log-log curve parameters (MQ-3.pdf Fig. 2, p. 2)
    AIR_RATIO_DEFAULT = 60.0   # Rs/R0 in clean air
    REF_CONC_MG_L     = 0.4    # Reference alcohol concentration for R0 (mg/L)
    CURVE_EXPONENT    = -1.43  # -1 / 0.70 from log-log slope (0.1..10 mg/L)
    PPM_PER_MG_L      = 500.0  # 0.4 mg/L ~= 200 ppm (datasheet p. 2)
    BAC_RATIO         = 2.1    # Approximate breath mg/L -> blood promille (2100:1)

    MAX_CONC_MG_L     = 10.0

    def __init__(
        self,
        ao_pin,
        do_pin=None,
        vcc=5.0,
        rl_kohm=10.0,
        divider_ratio=1.0,
        samples=32,
        air_ratio=AIR_RATIO_DEFAULT,
    ):
        """
        Args:
            ao_pin: ESP32 ADC1 GPIO number (recommended: 32, 33, 34, 35, 36, 39) or ADC object.
            do_pin: Optional digital comparator output GPIO (active LOW on standard MQ-3 modules).
            vcc: Sensor circuit voltage Vc in Volts (standard 5.0V).
            rl_kohm: Load resistance RL in kOhm (cancels out after clean-air calibration).
            divider_ratio: V_adc / V_ao ratio (1.0 if direct, ~0.6667 for 1k+2k divider).
            samples: Number of ADC samples averaged per reading.
            air_ratio: Expected Rs/R0 in clean air (60.0 per Hanwei datasheet Fig. 2).
        """
        if isinstance(ao_pin, ADC):
            self.adc = ao_pin
        else:
            self.adc = ADC(Pin(ao_pin))

        try:
            self.adc.atten(ADC.ATTN_11DB)
        except Exception:
            pass
        try:
            self.adc.width(ADC.WIDTH_12BIT)
        except Exception:
            pass

        self.do = None
        if do_pin is not None:
            self.do = do_pin if isinstance(do_pin, Pin) else Pin(do_pin, Pin.IN)

        self.vcc = float(vcc)
        self.rl_kohm = float(rl_kohm)
        self.divider_ratio = float(divider_ratio)
        self.samples = max(1, int(samples))
        self.air_ratio = float(air_ratio)

        self._has_uv = hasattr(self.adc, "read_uv")
        self.r0_kohm = None
        self.v_air = None

    def read_raw_and_voltage(self):
        """Return averaged (raw_12bit, v_ao_volts)."""
        raw_sum = 0
        uv_sum = 0

        for _ in range(self.samples):
            raw_sum += self.adc.read()
            if self._has_uv:
                try:
                    uv_sum += self.adc.read_uv()
                except Exception:
                    self._has_uv = False

        raw_avg = raw_sum / self.samples
        if self._has_uv:
            v_adc = (uv_sum / self.samples) / 1_000_000.0
        else:
            v_adc = (raw_avg / 4095.0) * 3.3

        v_ao = v_adc / self.divider_ratio
        # Clamp strictly below Vcc to prevent division by zero or negative Rs
        if v_ao >= self.vcc - 0.005:
            v_ao = self.vcc - 0.005
        return raw_avg, v_ao

    def read_raw(self):
        raw_avg, _ = self.read_raw_and_voltage()
        return raw_avg

    def read_voltage(self):
        _, v_ao = self.read_raw_and_voltage()
        return v_ao

    def voltage_to_rs(self, v_rl):
        """Compute sensor resistance Rs (kOhm): Rs = (Vc / VRL - 1) * RL."""
        if v_rl <= 0.001:
            return 1e6
        return ((self.vcc / v_rl) - 1.0) * self.rl_kohm

    def read_rs(self):
        return self.voltage_to_rs(self.read_voltage())

    def calibrate_air(self, rounds=20, delay_ms=100):
        """
        Calibrate R0 in clean air (call after warm-up!).
        Returns calibrated R0 in kOhm.
        """
        v_sum = 0.0
        for _ in range(rounds):
            v_sum += self.read_voltage()
            if delay_ms > 0:
                time.sleep_ms(delay_ms)

        self.v_air = v_sum / rounds
        rs_air = self.voltage_to_rs(self.v_air)
        self.r0_kohm = rs_air / self.air_ratio
        return self.r0_kohm

    def ratio_to_mg_l(self, ratio):
        """Convert Rs/R0 ratio to alcohol vapor concentration in mg/L."""
        if ratio is None or ratio <= 0:
            return self.MAX_CONC_MG_L
        # Treat values near or above clean-air baseline as 0.00 mg/L
        if ratio >= self.air_ratio * 0.92:
            return 0.0
        conc = self.REF_CONC_MG_L * (ratio ** self.CURVE_EXPONENT)
        if conc < 0.0:
            return 0.0
        if conc > self.MAX_CONC_MG_L:
            return self.MAX_CONC_MG_L
        return conc

    def is_digital_alarm(self):
        """Return True if module DO comparator output is triggered (active LOW), or None."""
        if self.do is None:
            return None
        return self.do.value() == 0

    def classify_level(self, mg_l):
        if mg_l < 0.05:
            return "CLEAN"
        if mg_l < 0.15:
            return "TRACE"
        if mg_l < 0.40:
            return "WARN"
        return "HIGH!"

    def read_all(self):
        """Read all sensor metrics in a single averaged ADC pass."""
        raw, v_ao = self.read_raw_and_voltage()
        rs = self.voltage_to_rs(v_ao)

        if self.r0_kohm is None or self.r0_kohm <= 0:
            ratio = None
            mg_l = 0.0
        else:
            ratio = rs / self.r0_kohm
            mg_l = self.ratio_to_mg_l(ratio)

        return {
            "raw": raw,
            "voltage": v_ao,
            "rs_kohm": rs,
            "ratio": ratio,
            "mg_l": mg_l,
            "ppm": mg_l * self.PPM_PER_MG_L,
            "promille": mg_l * self.BAC_RATIO,
            "level": self.classify_level(mg_l),
            "alarm": self.is_digital_alarm(),
        }
