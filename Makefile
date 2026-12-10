export PATH := $(HOME)/.local/bin:/usr/um/bin:$(PATH)
export VERILATOR_ROOT := $(HOME)/.local/share/verilator

PFINAL_DIR ?= ../pfinal_472-f26.group1
CONFIG     ?= doom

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

# Processor SystemVerilog sources from pfinal
CPU_SV = $(shell find $(PFINAL_DIR)/verilog/src -name "*.sv" \
           ! -name "icache_example.sv" \
           ! -path "*/P2_ref/*" \
           ! -path "*/rasterizer/*" \
           ! -name "div.sv" \
           ! -name "psel_gen.sv" | sort)

ifeq ($(CONFIG),doom)
    MEM_BLK_BYTES = 16
    CFG_DEFINES = -DCFG_BASELINE \
                  -DN=3 -DNUM_FU_ALU=3 -DROB_SZ=32 -DRS_SZ=16 -DRS_FIFOS=8 \
                  -DIBUF_SZ=12 -DLQ_SZ=8 -DSQ_SZ=8 \
                  -DICACHE_LINES=2048 -DICACHE_WAYS=4 -DICACHE_MSHRS=4 \
                  -DDCACHE_LINES=1024 -DDCACHE_WAYS=4 -DDCACHE_MSHRS=2 \
                  -DDCACHE_PREFETCH_MODE=2 -DDCACHE_PREFETCH_STREAMS=4 -DDCACHE_PREFETCH_DEPTH=4 \
                  -DBTB_SIZE=1024 -DBTB_WAYS=4 \
                  -DBP_LOCAL_PHT_BITS=6 -DBP_LOCAL_BHR_BITS=4 -DBP_GLOBAL_PHT_BITS=6 -DBP_TOURN_PHT_BITS=2 \
                  -DBP_LOCAL_N=2 -DBP_GLOBAL_N=2 -DBP_TOURN_N=2 \
                  -DRAS_DEPTH=8 -DMULT_STAGES=4
else ifeq ($(CONFIG),max_perf)
    MEM_BLK_BYTES = 8
    CFG_DEFINES = -DCFG_MAX_PERF
else
    MEM_BLK_BYTES = 8
    CFG_DEFINES = -DCFG_BASELINE
endif

SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)

VERILATOR = verilator
VFLAGS = --cc --exe --build -j 8 \
         -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD -Wno-WIDTH -Wno-UNOPTFLAT -Wno-SYMRSVDWORD \
         -O1 --output-split 15000 --x-initial unique --x-assign unique \
         $(CFG_DEFINES) -DMEM_BLOCK_BYTES=$(MEM_BLK_BYTES) -DMEM_SIZE_IN_BYTES=262144 -DCLOCK_PERIOD=1850 \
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
		-CFLAGS "$(SDL_CFLAGS) -O1 -DMEM_BLOCK_BYTES=$(MEM_BLK_BYTES)" \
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
