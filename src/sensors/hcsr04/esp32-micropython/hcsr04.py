# hcsr04.py - MicroPython driver for HC-SR04 Ultrasonic Distance Sensor
# Based on HC-SR04 datasheet (range 2-400 cm, 10 us trigger pulse, 40 kHz burst)
# WARNING: HC-SR04 ECHO outputs 5V! Use a voltage divider (e.g. 1k + 2k -> 3.33V)
# before connecting ECHO to an ESP32 3.3V GPIO pin.

import time
from machine import Pin, time_pulse_us


class HCSR04:
    """Driver for the HC-SR04 ultrasonic distance sensor (2 GPIO pins: TRIG, ECHO)."""

    MIN_RANGE_CM = 2.0
    MAX_RANGE_CM = 400.0

    def __init__(self, trigger_pin, echo_pin, echo_timeout_us=30_000, sound_speed_mps=343.0):
        """
        Args:
            trigger_pin: GPIO number or Pin object connected to HC-SR04 TRIG.
            echo_pin: GPIO number or Pin object connected to HC-SR04 ECHO (via 5V->3.3V divider!).
            echo_timeout_us: Timeout waiting for echo pulse in microseconds (30000 us ~= 5 m).
            sound_speed_mps: Speed of sound in m/s (default 343.0 m/s at ~20 C).
        """
        self.trigger = (
            trigger_pin if isinstance(trigger_pin, Pin)
            else Pin(trigger_pin, Pin.OUT, value=0)
        )
        self.echo = (
            echo_pin if isinstance(echo_pin, Pin)
            else Pin(echo_pin, Pin.IN)
        )
        self.echo_timeout_us = echo_timeout_us
        # Round-trip microseconds per cm: 2 / (sound_speed_mps * 100 / 1_000_000)
        self._us_per_cm = 20_000.0 / sound_speed_mps
        self._last_measure_ms = 0

    def set_temperature(self, temp_c):
        """Adjust speed of sound for ambient temperature in Celsius."""
        sound_speed = 331.3 + 0.606 * temp_c
        self._us_per_cm = 20_000.0 / sound_speed

    def measure_pulse_us(self, min_interval_ms=60):
        """
        Trigger a 10 us pulse and return the ECHO high pulse duration in microseconds.
        Returns None on timeout (no echo / out of range).
        """
        # Wait between pings so lingering echoes dissipate (datasheet Section 5)
        if min_interval_ms > 0 and self._last_measure_ms:
            elapsed = time.ticks_diff(time.ticks_ms(), self._last_measure_ms)
            if elapsed < min_interval_ms:
                time.sleep_ms(min_interval_ms - elapsed)

        # Ensure clean LOW -> 10 us HIGH -> LOW trigger pulse (datasheet Section 3)
        self.trigger.value(0)
        time.sleep_us(5)
        self.trigger.value(1)
        time.sleep_us(10)
        self.trigger.value(0)

        pulse_us = time_pulse_us(self.echo, 1, self.echo_timeout_us)
        self._last_measure_ms = time.ticks_ms()

        # time_pulse_us returns -1 (timeout waiting for start) or -2 (timeout waiting for end)
        if pulse_us < 0:
            return None
        return pulse_us

    def distance_cm(self, clamp=False):
        """
        Measure distance in centimeters.
        Returns float or None if no echo received (or out of 2..400 cm when clamp=True).
        """
        pulse_us = self.measure_pulse_us()
        if pulse_us is None:
            return None
        dist = pulse_us / self._us_per_cm
        if clamp and not (self.MIN_RANGE_CM <= dist <= self.MAX_RANGE_CM):
            return None
        return dist

    def distance_mm(self):
        """Measure distance in millimeters (int) or None on timeout."""
        dist_cm = self.distance_cm()
        if dist_cm is None:
            return None
        return int(round(dist_cm * 10))

    def distance_filtered_cm(self, samples=5, min_interval_ms=60):
        """
        Take multiple measurements and return the median in cm to reject false echoes.
        Returns None if all samples timed out.
        """
        readings = []
        for _ in range(samples):
            pulse_us = self.measure_pulse_us(min_interval_ms=min_interval_ms)
            if pulse_us is not None:
                dist = pulse_us / self._us_per_cm
                if self.MIN_RANGE_CM <= dist <= self.MAX_RANGE_CM:
                    readings.append(dist)

        if not readings:
            return None

        readings.sort()
        mid = len(readings) // 2
        if len(readings) % 2 == 1:
            return readings[mid]
        return (readings[mid - 1] + readings[mid]) / 2.0
