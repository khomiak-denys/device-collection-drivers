# Contributing

Thanks for helping! Code owner: [@khomiak-denys](https://github.com/khomiak-denys) (see `.github/CODEOWNERS`).

## Adding a new device

1. Pick a category under `src/` (`displays`, `sensors`, `actuators`, `input`, `memory`, or create a new one).
2. Create `src/<category>/<device>/` with exactly these subfolders:
   - `esp32-micropython/<device>.py`
   - `stm32-pure-c/<device>.h` and `<device>.c`
   - `datasheet/` (put PDFs here; keep `.gitkeep` until a PDF exists)
3. Add `src/<category>/<device>/README.md` with: wiring, MicroPython example, C example, and an **Instructions for agents** section (copy the structure from an existing device).
4. Add the device to the table in the root `README.md`.

## Coding rules

### MicroPython (`esp32-micropython/`)
- One self-contained file per device; only `machine`, `time`, `micropython`, `framebuf`, `math` imports.
- No blocking forever loops inside drivers; accept already-created `I2C` / `Pin` / `ADC` / `PWM` objects (or pin numbers).
- Raise `ValueError` for bad arguments, return `None` for "no reading".

### Pure C (`stm32-pure-c/`)
- C99 only. Driver `.c/.h` files must **not** include `stm32*.h`, `main.h` or any vendor header — use `hal_if.h` callbacks only.
- Only `stm32_hal_port.{h,c}` (in `src/common/stm32-pure-c/`) may include HAL headers.
- No dynamic allocation; no global state in drivers; every public function takes the device struct pointer.
- Public API prefix = device name (`ssd1306_*`, `sg90_*`).
- Must compile warning-free:

```powershell
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard `
  -Os -std=c99 -Wall -Wextra -Werror `
  -Isrc/common/stm32-pure-c -Isrc/<category>/<device>/stm32-pure-c `
  -c src/<category>/<device>/stm32-pure-c/<device>.c -o NUL
```

### Behaviour parity
The MicroPython and C drivers of one device should expose the same features and the same constants (addresses, timings, formulas). If you change one, update the other and the device README.

## Datasheets
Add PDFs only to `<device>/datasheet/`. Reference the section/page of the datasheet in comments where a timing or formula comes from.

## Commits & PRs
- Small focused commits: `<device>: <what changed>` (e.g. `sg90: add release()`).
- PR description: what was tested (board, wiring) and the compile command output for C.
- Do not commit build artifacts (`__pycache__`, `*.o`, `*.elf`).

By contributing you agree your work is released under the [MIT License](LICENSE).
