# Instructions for AI agents (repo-wide)

Read the `README.md` inside the device folder you are touching **before** editing anything.

## Layout contract
- `src/<category>/<device>/esp32-micropython/` – MicroPython driver (`<device>.py`).
- `src/<category>/<device>/stm32-pure-c/` – C99 driver (`<device>.h/.c`).
- `src/<category>/<device>/datasheet/` – user-provided PDFs. **Read-only for you; never invent datasheet values** – if the PDF is missing, say so and use values already present in the driver comments.
- `src/common/stm32-pure-c/` – `hal_if.h` and `stm32_hal_port.{h,c}`.

## Hard rules
1. C drivers never include vendor/HAL headers. Hardware access only via `hal_if.h` callbacks.
2. Keep MicroPython and C drivers feature-equivalent; update both plus the device README.
3. After editing C code, compile it with the command in `CONTRIBUTING.md` (`-Wall -Wextra -Werror`, Cortex-M4F). Do not claim success without running it.
4. ESP32 GPIOs are 3.3 V, not 5 V tolerant (HC-SR04 ECHO, MQ-3 AO need a divider or 3.3 V supply). Preserve and extend wiring warnings in READMEs.
5. Don't add demo/launcher scripts, VS Code tasks or build files unless the user asks.
6. Language: code and comments in English; answer the user in the language they use.

## Adding or changing a device
Follow "Adding a new device" in `CONTRIBUTING.md` and update the table in the root `README.md`.
