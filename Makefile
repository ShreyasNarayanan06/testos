export PATH := $(HOME)/.local/bin:/usr/um/bin:$(PATH)
export VERILATOR_ROOT := $(HOME)/.local/share/verilator

PFINAL_DIR ?= ../pfinal_472-f26.group1

# RISC-V Toolchain (CAEN)
GCC     = riscv gcc
OBJCOPY = riscv objcopy
OBJDUMP = riscv objdump
ELF2HEX = riscv elf2hex

CFLAGS  = -mno-relax -march=rv32im -mabi=ilp32 -mno-div -mstrict-align \
          -ffreestanding -nostdlib -Os -Wall -Wextra -Iinclude
ASFLAGS = -mno-relax -march=rv32im -mabi=ilp32 -Iinclude
LDFLAGS = -T linker.lds -nostdlib -lgcc

C_SRCS   = $(wildcard src/*.c)
C_OBJS   = $(patsubst src/%.c,build/%.o,$(C_SRCS))
ASM_OBJS = build/crt0.o build/trap.o

# Processor SystemVerilog sources from pfinal demo branch
CPU_SV = $(shell find $(PFINAL_DIR)/verilog/src -name "*.sv" \
           ! -name "icache_example.sv" \
           ! -path "*/P2_ref/*" \
           ! -path "*/rasterizer/*" \
           ! -name "div.sv" \
           ! -name "psel_gen.sv" | sort)

SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)

VERILATOR = verilator
VFLAGS = --cc --exe --build -j 8 \
         -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD -Wno-WIDTH -Wno-UNOPTFLAT -Wno-SYMRSVDWORD -O1 --output-split 15000 --x-initial unique --x-assign unique \
         -DCFG_MAX_PERF -DMEM_SIZE_IN_BYTES=262144 -DCLOCK_PERIOD=1850 \
         -I$(PFINAL_DIR)/verilog/inc \
         --top-module sim_top

.PHONY: all os sim run verify clean

all: os sim

build:
	mkdir -p build

build/%.o: boot/%.s | build
	$(GCC) $(ASFLAGS) -c $< -o $@

build/%.o: src/%.c | build
	$(GCC) $(CFLAGS) -c $< -o $@

build/os.elf: $(ASM_OBJS) $(C_OBJS) linker.lds
	$(GCC) $(CFLAGS) $(ASM_OBJS) $(C_OBJS) $(LDFLAGS) -o $@
	@echo "Checking for unsupported div/rem instructions..."
	@if $(OBJDUMP) -d $@ | grep -qE '\s(div|divu|rem|remu)\s'; then \
		echo "ERROR: div/rem instruction found in $@!"; exit 1; \
	fi
	@echo "OK: zero div/rem instructions."

build/os.bin: build/os.elf
	$(OBJCOPY) -O binary $< $@

build/os.mem: build/os.elf
	$(ELF2HEX) 8 32768 $< > $@

os: build/os.bin build/os.mem

sim/os_sim: sim/sim_top.sv sim/psel_gen.sv $(CURDIR)/sim/sim_main.cpp $(CPU_SV)
	$(VERILATOR) $(VFLAGS) sim/sim_top.sv sim/psel_gen.sv $(CPU_SV) $(CURDIR)/sim/sim_main.cpp \
		-CFLAGS "$(SDL_CFLAGS) -O1" \
		-LDFLAGS "$(SDL_LIBS) -Wl,--export-dynamic-symbol=shmget" \
		-Mdir sim/obj -o $(CURDIR)/sim/os_sim

sim: sim/os_sim

run: os sim
	SDL_RENDER_DRIVER=software ./sim/os_sim build/os.bin

verify: os sim
	./sim/os_sim build/os.bin --headless \
		--boot-cycles 300000 \
		--keys "ps\nirqtest\ninfo\necho irq works\ntheme blue\nshutdown\n" \
		--max-cycles 6000000 \
		--dump build/verify.ppm

clean:
	rm -rf build sim/obj sim/os_sim
