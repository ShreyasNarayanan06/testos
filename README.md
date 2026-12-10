# TestOS RISC-V (`testos-riscv`)

RV32IM port of `testos` targeting the `pfinal_472-f26.group1` out-of-order RISC-V processor (`cpu.sv`), paired with a live Verilator + SDL2 simulator.

## Features
- **320x240 8-bit VGA Framebuffer Terminal** (`0x1004_0000`, `40x30` 8x8 font grid using `doom_palette.hex`)
- **PS/2 Set 2 Keyboard Polling** (`0x1000_0304`)
- **Shell Commands**: `help`, `clear`, `echo <text>`, `info`, `usr`, `theme <color>`, `te` (text editor, `Ctrl+Q` to save), `ls`, `cat <file>`, `uptime`, `shutdown`
- **In-RAM Filesystem** + physical heap allocator (`kmalloc`/`kfree`)

## Usage
```bash
# Build OS + Verilator/SDL2 simulator and run live interactive window (requires X11/VNC display):
make run

# Run headless scripted verification and dump build/verify.ppm:
make verify
```
