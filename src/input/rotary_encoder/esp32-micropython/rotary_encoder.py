# rotary_encoder.py - Interrupt-driven MicroPython driver for KY-040 Rotary Encoder
# Based on Handson Technology KY-040 datasheet (2-bit Gray code quadrature + pushbutton SW).
# Wiring (ESP32-WROOM-32):
#   "+" -> 3V3 (safe 3.3V pull-ups!), GND -> GND, CLK/DT/SW -> GPIOs with PULL_UP (e.g. 25, 26, 27)

import time
from machine import Pin

# 16-entry Gray-code quadrature state transition table: index = (prev_ab << 2) | curr_ab
# Bounce only toggles between adjacent states (+1 / -1) and cancels out cleanly.
_TRANSITIONS = (
    0,  1, -1,  0,
   -1,  0,  0,  1,
    1,  0,  0, -1,
    0, -1,  1,  0,
)


class RotaryEncoder:
    """Quadrature rotary encoder driver with hardware IRQ decoding and debounced SW button."""

    def __init__(
        self,
        clk_pin,
        dt_pin,
        sw_pin=None,
        min_val=None,
        max_val=None,
        initial_val=0,
        steps_per_detent=2,
        reverse=False,
    ):
        """
        Args:
            clk_pin: GPIO number or Pin connected to KY-040 CLK (pin A).
            dt_pin: GPIO number or Pin connected to KY-040 DT (pin B).
            sw_pin: Optional GPIO number or Pin connected to KY-040 SW (active LOW).
                    Use a GPIO with internal pull-up (avoid input-only GPIO34-39).
            min_val: Optional lower bound for value clamping.
            max_val: Optional upper bound for value clamping.
            initial_val: Starting position value.
            steps_per_detent: Quadrature transitions per mechanical click
                              (2 for standard KY-040 half-cycle detents, 4 for full-cycle).
            reverse: Invert rotation direction if True.
        """
        self.clk = clk_pin if isinstance(clk_pin, Pin) else Pin(clk_pin, Pin.IN, Pin.PULL_UP)
        self.dt = dt_pin if isinstance(dt_pin, Pin) else Pin(dt_pin, Pin.IN, Pin.PULL_UP)
        self.sw = None
        if sw_pin is not None:
            self.sw = sw_pin if isinstance(sw_pin, Pin) else Pin(sw_pin, Pin.IN, Pin.PULL_UP)

        self.min_val = min_val
        self.max_val = max_val
        self.steps_per_detent = max(1, int(steps_per_detent))
        self.direction = -1 if reverse else 1

        self._value = int(initial_val)
        self._sub_steps = 0
        self._delta_acc = 0
        self._state = (self.clk.value() << 1) | self.dt.value()

        # Button debounce / short-vs-long press tracking
        self._btn_pressed = False
        self._btn_press_ms = 0
        self._btn_long_fired = False

        irq_trigger = Pin.IRQ_RISING | Pin.IRQ_FALLING
        self.clk.irq(trigger=irq_trigger, handler=self._irq_handler)
        self.dt.irq(trigger=irq_trigger, handler=self._irq_handler)

    def _irq_handler(self, _pin):
        new_state = (self.clk.value() << 1) | self.dt.value()
        step = _TRANSITIONS[(self._state << 2) | new_state]
        self._state = new_state
        if step == 0:
            return

        self._sub_steps += step * self.direction
        spd = self.steps_per_detent
        if self._sub_steps >= spd:
            self._sub_steps -= spd
            self._apply_delta(1)
        elif self._sub_steps <= -spd:
            self._sub_steps += spd
            self._apply_delta(-1)

    def _apply_delta(self, delta):
        new_val = self._value + delta
        if self.min_val is not None and new_val < self.min_val:
            new_val = self.min_val
        if self.max_val is not None and new_val > self.max_val:
            new_val = self.max_val
        actual = new_val - self._value
        if actual != 0:
            self._value = new_val
            self._delta_acc += actual

    @property
    def value(self):
        return self._value

    def set_value(self, val):
        if self.min_val is not None and val < self.min_val:
            val = self.min_val
        if self.max_val is not None and val > self.max_val:
            val = self.max_val
        self._value = int(val)
        self._sub_steps = 0
        self._delta_acc = 0

    def read_delta(self):
        """Return accumulated detent clicks since last call and reset delta to 0."""
        d = self._delta_acc
        self._delta_acc = 0
        return d

    def is_button_pressed(self):
        """Return True while SW pushbutton is currently held down."""
        if self.sw is None:
            return False
        return self.sw.value() == 0

    def poll_button(self, debounce_ms=40, long_press_ms=700):
        """
        Poll the SW button in the main loop.
        Returns:
            'short' on release after a short click,
            'long' once when held past long_press_ms,
            None otherwise.
        """
        if self.sw is None:
            return None

        now = time.ticks_ms()
        pressed = self.sw.value() == 0

        if pressed and not self._btn_pressed:
            self._btn_pressed = True
            self._btn_press_ms = now
            self._btn_long_fired = False
            return None

        if pressed and self._btn_pressed:
            if not self._btn_long_fired and time.ticks_diff(now, self._btn_press_ms) >= long_press_ms:
                self._btn_long_fired = True
                return "long"
            return None

        if not pressed and self._btn_pressed:
            held_ms = time.ticks_diff(now, self._btn_press_ms)
            was_long = self._btn_long_fired
            self._btn_pressed = False
            self._btn_long_fired = False
            if not was_long and held_ms >= debounce_ms:
                return "short"

        return None

    def deinit(self):
        """Disable GPIO interrupts."""
        self.clk.irq(handler=None)
        self.dt.irq(handler=None)
