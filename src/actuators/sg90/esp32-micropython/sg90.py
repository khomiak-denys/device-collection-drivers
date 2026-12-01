# sg90.py - MicroPython PWM driver for TowerPro SG90 micro servo (0-180 deg)
# Signal: 50 Hz PWM (20 ms period), pulse width ~500..2400 us -> 0..180 degrees.
# Wiring: Brown -> GND, Red -> 5V (VIN), Orange/Yellow -> ESP32 GPIO (3.3V logic OK).

import time
from machine import PWM, Pin


class SG90:
    """Driver for the SG90 micro servo motor using 50 Hz hardware PWM."""

    def __init__(self, pin, min_us=500, max_us=2400, min_angle=0, max_angle=180, freq=50):
        """
        Args:
            pin: ESP32 GPIO number (PWM-capable output, e.g. 13, 14, 25, 26, 27, 32, 33) or Pin.
            min_us: Pulse width in microseconds for min_angle (default 500 us).
            max_us: Pulse width in microseconds for max_angle (default 2400 us).
            min_angle: Minimum logical angle in degrees (default 0).
            max_angle: Maximum logical angle in degrees (default 180).
            freq: PWM frequency in Hz (standard servo = 50 Hz).
        """
        self.pin = pin if isinstance(pin, Pin) else Pin(pin, Pin.OUT)
        self.freq = int(freq)
        self.period_us = 1_000_000 // self.freq
        self.min_us = int(min_us)
        self.max_us = int(max_us)
        self.min_angle = float(min_angle)
        self.max_angle = float(max_angle)

        self.pwm = PWM(self.pin, freq=self.freq)
        self._has_duty_ns = hasattr(self.pwm, "duty_ns")
        self.angle = None
        self.pulse_us = 0

    def write_us(self, pulse_us):
        """Set raw PWM pulse width in microseconds (0 disables output)."""
        if pulse_us <= 0:
            self.pulse_us = 0
            if self._has_duty_ns:
                self.pwm.duty_ns(0)
            else:
                self.pwm.duty_u16(0)
            return

        pulse_us = max(self.min_us, min(self.max_us, int(pulse_us)))
        self.pulse_us = pulse_us

        if self._has_duty_ns:
            self.pwm.duty_ns(pulse_us * 1000)
        else:
            duty_u16 = int((pulse_us * 65535) // self.period_us)
            self.pwm.duty_u16(duty_u16)

    def write_angle(self, angle):
        """Move servo to target angle in degrees (clamped to min_angle..max_angle)."""
        angle = max(self.min_angle, min(self.max_angle, float(angle)))
        ratio = (angle - self.min_angle) / (self.max_angle - self.min_angle)
        pulse_us = int(round(self.min_us + ratio * (self.max_us - self.min_us)))
        self.angle = angle
        self.write_us(pulse_us)
        return self.angle

    def center(self):
        """Move servo to the midpoint angle (90 deg by default)."""
        return self.write_angle((self.min_angle + self.max_angle) / 2.0)

    def move_smooth(self, target_angle, step_deg=2.0, step_delay_ms=15, on_step=None):
        """
        Smoothly sweep from the current angle to target_angle.
        Optional callback on_step(angle, pulse_us) is called at each step.
        """
        target = max(self.min_angle, min(self.max_angle, float(target_angle)))
        if self.angle is None:
            self.write_angle(target)
            if on_step is not None:
                on_step(self.angle, self.pulse_us)
            return

        step = abs(float(step_deg))
        if step <= 0:
            step = 1.0

        current = self.angle
        direction = 1.0 if target >= current else -1.0

        while abs(target - current) > step:
            current += direction * step
            self.write_angle(current)
            if on_step is not None:
                on_step(self.angle, self.pulse_us)
            if step_delay_ms > 0:
                time.sleep_ms(step_delay_ms)

        self.write_angle(target)
        if on_step is not None:
            on_step(self.angle, self.pulse_us)

    def release(self):
        """Stop PWM pulses so servo relaxes (eliminates holding buzz & saves power)."""
        self.write_us(0)

    def deinit(self):
        """Release servo and deinitialize PWM peripheral."""
        self.release()
        self.pwm.deinit()
