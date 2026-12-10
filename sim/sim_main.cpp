#include "Vsim_top.h"
#include "verilated.h"

#include <SDL.h>
#include <algorithm>
#include <cerrno>
#include <sys/shm.h>

/* SDL 2.26's X11 software framebuffer calls shmget() + XShmAttach(), which
 * triggers an unhandled X11 BadRequest (MIT-SHM) over macOS XQuartz SSH
 * forwarding. Returning -1/ENOSYS here makes SDL2 cleanly fall back to
 * standard XPutImage without touching MIT-SHM. */
extern "C" int shmget(key_t, size_t, int) {
    errno = ENOSYS;
    return -1;
}
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

static constexpr uint32_t RAM_SIZE    = 256u * 1024u;
static constexpr uint32_t FB_W        = 320u;
static constexpr uint32_t FB_H        = 240u;
static constexpr uint32_t FB_WORDS    = (FB_W * FB_H) / 4u;
static constexpr uint32_t NUM_TAGS    = 15u;

struct MemModel {
    std::vector<uint8_t> ram;
    uint64_t loaded_data[NUM_TAGS + 1]{};
    uint32_t cycles_left[NUM_TAGS + 1]{};
    bool waiting_for_bus[NUM_TAGS + 1]{};
    uint32_t latency = 4;

    MemModel() : ram(RAM_SIZE, 0) {}

    bool load_file(const std::string &path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        f.seekg(0, std::ios::end);
        std::streamsize sz = f.tellg();
        f.seekg(0, std::ios::beg);
        if (sz <= 0 || static_cast<uint64_t>(sz) > RAM_SIZE) return false;
        f.read(reinterpret_cast<char *>(ram.data()), sz);
        return true;
    }

    void on_negedge(Vsim_top *top) {
        uint8_t  next_tx_tag   = 0;
        uint64_t next_data     = 0;
        uint8_t  next_data_tag = 0;

        uint32_t addr = top->proc2mem_addr;
        uint8_t  cmd  = top->proc2mem_command; /* 0=NONE, 1=LOAD, 2=STORE */
        uint8_t  sz   = top->proc2mem_size;    /* 0=B, 1=H, 2=W, 3=D */

        bool valid_addr = (addr < RAM_SIZE);
        uint64_t load_val = 0;

        if (valid_addr && (cmd == 1 || cmd == 2)) {
            uint32_t baddr = addr & ~7u;
            uint32_t boff  = addr & 7u;
            if (cmd == 1) {
                uint64_t blk = 0;
                std::memcpy(&blk, &ram[baddr], 8);
                switch (sz) {
                    case 0: load_val = (blk >> (boff * 8u)) & 0xFFULL; break;
                    case 1: load_val = (blk >> ((boff & ~1u) * 8u)) & 0xFFFFULL; break;
                    case 2: load_val = (blk >> ((boff & ~3u) * 8u)) & 0xFFFFFFFFULL; break;
                    default: load_val = blk; break;
                }
            } else {
                switch (sz) {
                    case 0:
                        ram[addr] = static_cast<uint8_t>(top->proc2mem_data & 0xFFULL);
                        break;
                    case 1: {
                        uint16_t v = static_cast<uint16_t>(top->proc2mem_data & 0xFFFFULL);
                        std::memcpy(&ram[addr & ~1u], &v, 2);
                        break;
                    }
                    case 2: {
                        uint32_t v = static_cast<uint32_t>(top->proc2mem_data & 0xFFFFFFFFULL);
                        std::memcpy(&ram[addr & ~3u], &v, 4);
                        break;
                    }
                    default: {
                        uint64_t v = top->proc2mem_data;
                        std::memcpy(&ram[baddr], &v, 8);
                        break;
                    }
                }
            }
        }

        bool bus_filled  = false;
        bool acquire_tag = valid_addr && (cmd == 1 || cmd == 2);

        for (uint32_t i = 1; i <= NUM_TAGS; i++) {
            if (cycles_left[i] > 0) {
                cycles_left[i]--;
            } else if (acquire_tag && !waiting_for_bus[i]) {
                next_tx_tag    = static_cast<uint8_t>(i);
                acquire_tag    = false;
                cycles_left[i] = latency;
                if (cmd == 1) {
                    waiting_for_bus[i] = true;
                    loaded_data[i]     = load_val;
                }
            }

            if (cycles_left[i] == 0 && waiting_for_bus[i] && !bus_filled) {
                bus_filled         = true;
                waiting_for_bus[i] = false;
                next_data_tag      = static_cast<uint8_t>(i);
                next_data          = loaded_data[i];
            }
        }

        top->mem2proc_transaction_tag = next_tx_tag;
        top->mem2proc_data            = next_data;
        top->mem2proc_data_tag        = next_data_tag;
    }
};

struct Ps2Tx {
    std::deque<uint8_t> queue;
    bool active = false;
    uint16_t frame = 0; /* 11 bits: [0]=start(0), [8:1]=data, [9]=parity, [10]=stop(1) */
    int bit_idx = 0;
    int sub_cyc = 0;
    int gap_cyc = 0;

    void push_byte(uint8_t b) {
        queue.push_back(b);
    }

    void push_key(uint8_t code, bool extended, bool released) {
        if (extended) queue.push_back(0xE0);
        if (released) queue.push_back(0xF0);
        queue.push_back(code);
    }

    bool busy() const { return active || !queue.empty() || gap_cyc > 0; }

    void tick(uint8_t &ps2_clk, uint8_t &ps2_dat) {
        if (gap_cyc > 0) {
            gap_cyc--;
            ps2_clk = 1;
            ps2_dat = 1;
            return;
        }
        if (!active) {
            if (queue.empty()) {
                ps2_clk = 1;
                ps2_dat = 1;
                return;
            }
            uint8_t code = queue.front();
            queue.pop_front();
            uint8_t par = 1; /* odd parity */
            for (int i = 0; i < 8; i++) par ^= ((code >> i) & 1u);
            frame = static_cast<uint16_t>((1u << 10) | (static_cast<uint16_t>(par) << 9) |
                                          (static_cast<uint16_t>(code) << 1) | 0u);
            active  = true;
            bit_idx = 0;
            sub_cyc = 0;
        }

        /* 16 cycles per bit: 0..3 setup (clk=1), 4..11 low (clk=0), 12..15 high (clk=1) */
        ps2_dat = static_cast<uint8_t>((frame >> bit_idx) & 1u);
        ps2_clk = (sub_cyc >= 4 && sub_cyc < 12) ? 0 : 1;

        sub_cyc++;
        if (sub_cyc >= 16) {
            sub_cyc = 0;
            bit_idx++;
            if (bit_idx >= 11) {
                active  = false;
                gap_cyc = 24;
                ps2_clk = 1;
                ps2_dat = 1;
            }
        }
    }
};

struct Ps2Map {
    uint8_t code;
    bool extended;
};

static Ps2Map sdl_to_ps2(SDL_Scancode sc) {
    switch (sc) {
        case SDL_SCANCODE_A: return {0x1C, false};
        case SDL_SCANCODE_B: return {0x32, false};
        case SDL_SCANCODE_C: return {0x21, false};
        case SDL_SCANCODE_D: return {0x23, false};
        case SDL_SCANCODE_E: return {0x24, false};
        case SDL_SCANCODE_F: return {0x2B, false};
        case SDL_SCANCODE_G: return {0x34, false};
        case SDL_SCANCODE_H: return {0x33, false};
        case SDL_SCANCODE_I: return {0x43, false};
        case SDL_SCANCODE_J: return {0x3B, false};
        case SDL_SCANCODE_K: return {0x42, false};
        case SDL_SCANCODE_L: return {0x4B, false};
        case SDL_SCANCODE_M: return {0x3A, false};
        case SDL_SCANCODE_N: return {0x31, false};
        case SDL_SCANCODE_O: return {0x44, false};
        case SDL_SCANCODE_P: return {0x4D, false};
        case SDL_SCANCODE_Q: return {0x15, false};
        case SDL_SCANCODE_R: return {0x2D, false};
        case SDL_SCANCODE_S: return {0x1B, false};
        case SDL_SCANCODE_T: return {0x2C, false};
        case SDL_SCANCODE_U: return {0x3C, false};
        case SDL_SCANCODE_V: return {0x2A, false};
        case SDL_SCANCODE_W: return {0x1D, false};
        case SDL_SCANCODE_X: return {0x22, false};
        case SDL_SCANCODE_Y: return {0x35, false};
        case SDL_SCANCODE_Z: return {0x1A, false};

        case SDL_SCANCODE_0: return {0x45, false};
        case SDL_SCANCODE_1: return {0x16, false};
        case SDL_SCANCODE_2: return {0x1E, false};
        case SDL_SCANCODE_3: return {0x26, false};
        case SDL_SCANCODE_4: return {0x25, false};
        case SDL_SCANCODE_5: return {0x2E, false};
        case SDL_SCANCODE_6: return {0x36, false};
        case SDL_SCANCODE_7: return {0x3D, false};
        case SDL_SCANCODE_8: return {0x3E, false};
        case SDL_SCANCODE_9: return {0x46, false};

        case SDL_SCANCODE_RETURN:       return {0x5A, false};
        case SDL_SCANCODE_KP_ENTER:     return {0x5A, true};
        case SDL_SCANCODE_ESCAPE:       return {0x76, false};
        case SDL_SCANCODE_BACKSPACE:    return {0x66, false};
        case SDL_SCANCODE_TAB:          return {0x0D, false};
        case SDL_SCANCODE_SPACE:        return {0x29, false};
        case SDL_SCANCODE_MINUS:        return {0x4E, false};
        case SDL_SCANCODE_EQUALS:       return {0x55, false};
        case SDL_SCANCODE_LEFTBRACKET:  return {0x54, false};
        case SDL_SCANCODE_RIGHTBRACKET: return {0x5B, false};
        case SDL_SCANCODE_BACKSLASH:    return {0x5D, false};
        case SDL_SCANCODE_SEMICOLON:    return {0x4C, false};
        case SDL_SCANCODE_APOSTROPHE:   return {0x52, false};
        case SDL_SCANCODE_GRAVE:        return {0x0E, false};
        case SDL_SCANCODE_COMMA:        return {0x41, false};
        case SDL_SCANCODE_PERIOD:       return {0x49, false};
        case SDL_SCANCODE_SLASH:        return {0x4A, false};
        case SDL_SCANCODE_KP_DIVIDE:    return {0x4A, true};
        case SDL_SCANCODE_CAPSLOCK:     return {0x58, false};
        case SDL_SCANCODE_LSHIFT:       return {0x12, false};
        case SDL_SCANCODE_RSHIFT:       return {0x59, false};
        case SDL_SCANCODE_LCTRL:        return {0x14, false};
        case SDL_SCANCODE_RCTRL:        return {0x14, true};
        case SDL_SCANCODE_UP:           return {0x75, true};
        case SDL_SCANCODE_DOWN:         return {0x72, true};
        case SDL_SCANCODE_LEFT:         return {0x6B, true};
        case SDL_SCANCODE_RIGHT:        return {0x74, true};
        default:                        return {0x00, false};
    }
}

static bool ascii_to_ps2(char ch, uint8_t &code, bool &shift, bool &ctrl) {
    shift = false;
    ctrl  = false;
    if (ch >= 'a' && ch <= 'z') {
        static const uint8_t map[26] = {
            0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,
            0x31,0x44,0x4D,0x15,0x2D,0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A
        };
        code = map[ch - 'a'];
        return true;
    }
    if (ch >= 'A' && ch <= 'Z') {
        static const uint8_t map[26] = {
            0x1C,0x32,0x21,0x23,0x24,0x2B,0x34,0x33,0x43,0x3B,0x42,0x4B,0x3A,
            0x31,0x44,0x4D,0x15,0x2D,0x1B,0x2C,0x3C,0x2A,0x1D,0x22,0x35,0x1A
        };
        code  = map[ch - 'A'];
        shift = true;
        return true;
    }
    if (ch >= '0' && ch <= '9') {
        static const uint8_t map[10] = {0x45,0x16,0x1E,0x26,0x25,0x2E,0x36,0x3D,0x3E,0x46};
        code = map[ch - '0'];
        return true;
    }
    switch (ch) {
        case ' ':  code = 0x29; return true;
        case '\n': code = 0x5A; return true;
        case '\b': code = 0x66; return true;
        case '\t': code = 0x0D; return true;
        case 0x11: code = 0x15; ctrl = true; return true; /* Ctrl+Q */
        case 0x1B: code = 0x76; return true;              /* Esc */
        case '-':  code = 0x4E; return true;
        case '_':  code = 0x4E; shift = true; return true;
        case '=':  code = 0x55; return true;
        case '+':  code = 0x55; shift = true; return true;
        case '[':  code = 0x54; return true;
        case '{':  code = 0x54; shift = true; return true;
        case ']':  code = 0x5B; return true;
        case '}':  code = 0x5B; shift = true; return true;
        case '\\': code = 0x5D; return true;
        case '|':  code = 0x5D; shift = true; return true;
        case ';':  code = 0x4C; return true;
        case ':':  code = 0x4C; shift = true; return true;
        case '\'': code = 0x52; return true;
        case '"':  code = 0x52; shift = true; return true;
        case '`':  code = 0x0E; return true;
        case '~':  code = 0x0E; shift = true; return true;
        case ',':  code = 0x41; return true;
        case '<':  code = 0x41; shift = true; return true;
        case '.':  code = 0x49; return true;
        case '>':  code = 0x49; shift = true; return true;
        case '/':  code = 0x4A; return true;
        case '?':  code = 0x4A; shift = true; return true;
        case '!':  code = 0x16; shift = true; return true;
        case '@':  code = 0x1E; shift = true; return true;
        case '#':  code = 0x26; shift = true; return true;
        case '$':  code = 0x25; shift = true; return true;
        case '%':  code = 0x2E; shift = true; return true;
        case '^':  code = 0x36; shift = true; return true;
        case '&':  code = 0x3D; shift = true; return true;
        case '*':  code = 0x3E; shift = true; return true;
        case '(':  code = 0x46; shift = true; return true;
        case ')':  code = 0x45; shift = true; return true;
        default:   return false;
    }
}

static bool load_palette(uint32_t palette_argb[256], uint8_t palette_rgb[256][3]) {
    const char *candidates[] = {
        "doom_palette.hex",
        "sim/doom_palette.hex",
        "../pfinal_472-f26.group1/verilog/src/mmio/display/doom_palette.hex"
    };
    std::ifstream f;
    for (const char *p : candidates) {
        f.open(p);
        if (f.is_open()) break;
    }
    if (!f.is_open()) {
        for (int i = 0; i < 256; i++) {
            palette_rgb[i][0] = palette_rgb[i][1] = palette_rgb[i][2] = static_cast<uint8_t>(i);
            palette_argb[i] = 0xFF000000u | (i << 16) | (i << 8) | i;
        }
        return false;
    }
    std::string line;
    int idx = 0;
    while (idx < 256 && std::getline(f, line)) {
        if (line.empty()) continue;
        uint32_t rgb = static_cast<uint32_t>(std::strtoul(line.c_str(), nullptr, 16));
        uint8_t r = (rgb >> 16) & 0xFF;
        uint8_t g = (rgb >> 8)  & 0xFF;
        uint8_t b = rgb & 0xFF;
        palette_rgb[idx][0] = r;
        palette_rgb[idx][1] = g;
        palette_rgb[idx][2] = b;
        palette_argb[idx]   = 0xFF000000u | (r << 16) | (g << 8) | b;
        idx++;
    }
    return true;
}

static void read_fb_indices(Vsim_top *top, std::vector<uint8_t> &indices) {
    indices.resize(FB_W * FB_H);
    for (uint32_t w = 0; w < FB_WORDS; w++) {
        top->dbg_fb_word_addr = static_cast<uint16_t>(w);
        top->eval();
        uint32_t word = top->dbg_fb_word_data;
        indices[w * 4 + 0] = static_cast<uint8_t>(word & 0xFFu);
        indices[w * 4 + 1] = static_cast<uint8_t>((word >> 8) & 0xFFu);
        indices[w * 4 + 2] = static_cast<uint8_t>((word >> 16) & 0xFFu);
        indices[w * 4 + 3] = static_cast<uint8_t>((word >> 24) & 0xFFu);
    }
}

static bool write_ppm(const std::string &path, const std::vector<uint8_t> &indices,
                      const uint8_t palette_rgb[256][3]) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "P6\n" << FB_W << " " << FB_H << "\n255\n";
    for (uint32_t i = 0; i < FB_W * FB_H; i++) {
        uint8_t idx = indices[i];
        out.write(reinterpret_cast<const char *>(palette_rgb[idx]), 3);
    }
    return true;
}

static void print_usage(const char *prog) {
    std::fprintf(stderr,
        "Usage: %s <os.bin> [options]\n"
        "  --headless             Run without SDL2 GUI window\n"
        "  --keys <str>           Inject scripted ASCII keys (supports \\n, \\b, ^Q)\n"
        "  --boot-cycles <N>      Cycles to wait before injecting --keys (default 300000)\n"
        "  --max-cycles <N>       Max cycles in headless mode (default 5000000)\n"
        "  --mem-latency <N>      Memory latency in cycles (default 4)\n"
        "  --dump <file.ppm>      Save final framebuffer as PPM image\n", prog);
}

static std::string unescape_keys(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char nxt = s[++i];
            if (nxt == 'n') out.push_back('\n');
            else if (nxt == 'b') out.push_back('\b');
            else if (nxt == 't') out.push_back('\t');
            else if (nxt == '\\') out.push_back('\\');
            else out.push_back(nxt);
        } else if (s[i] == '^' && i + 1 < s.size() && (s[i + 1] == 'q' || s[i + 1] == 'Q')) {
            i++;
            out.push_back(0x11);
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

int main(int argc, char **argv) {
    Verilated::commandArgs(argc, argv);

    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    std::string bin_path = argv[1];
    bool headless = false;
    std::string script_keys;
    uint64_t boot_cycles = 300000;
    uint64_t max_cycles  = 5000000;
    uint32_t mem_latency = 4;
    std::string dump_path;

    for (int i = 2; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--headless") headless = true;
        else if (arg == "--keys" && i + 1 < argc) script_keys = unescape_keys(argv[++i]);
        else if (arg == "--boot-cycles" && i + 1 < argc) boot_cycles = std::strtoull(argv[++i], nullptr, 10);
        else if (arg == "--max-cycles" && i + 1 < argc) max_cycles = std::strtoull(argv[++i], nullptr, 10);
        else if (arg == "--mem-latency" && i + 1 < argc) mem_latency = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (arg == "--dump" && i + 1 < argc) dump_path = argv[++i];
        else {
            print_usage(argv[0]);
            return 1;
        }
    }

    MemModel mem;
    mem.latency = mem_latency;
    if (!mem.load_file(bin_path)) {
        std::fprintf(stderr, "Error: failed to load binary '%s'\n", bin_path.c_str());
        return 1;
    }

    uint32_t palette_argb[256];
    uint8_t  palette_rgb[256][3];
    load_palette(palette_argb, palette_rgb);

    Vsim_top *top = new Vsim_top;
    Ps2Tx ps2;

    top->clock                    = 0;
    top->pix_clk                  = 0;
    top->reset                    = 1;
    top->ps2_clk_i                = 1;
    top->ps2_data_i               = 1;
    top->rtc_i                    = 0;
    top->mem2proc_transaction_tag = 0;
    top->mem2proc_data            = 0;
    top->mem2proc_data_tag        = 0;
    top->dbg_fb_word_addr         = 0;
    top->eval();

    /* Reset sequence */
    for (int i = 0; i < 6; i++) {
        top->clock   = 1;
        top->pix_clk = 1;
        top->eval();
        top->clock   = 0;
        top->pix_clk = 0;
        top->eval();
    }
    top->reset = 0;
    top->eval();

    uint64_t cycle = 0;
    uint64_t instrs = 0;
    int exit_code = 0;
    bool halted_wfi = false;
    bool halted_illegal = false;

    size_t script_pos = 0;
    uint64_t key_cooldown = 0;

    auto step_cycle = [&]() -> bool {
        uint8_t pclk = 1, pdat = 1;
        ps2.tick(pclk, pdat);
        top->ps2_clk_i  = pclk;
        top->ps2_data_i = pdat;

        top->clock   = 1;
        top->pix_clk = 1;
        top->eval();

        instrs += top->retired_count;
        if (top->halted_illegal) halted_illegal = true;
        if (top->halted_wfi)     halted_wfi     = true;

        top->clock   = 0;
        top->pix_clk = 0;
        top->eval();
        mem.on_negedge(top);
        top->eval();

        cycle++;

        if (script_pos < script_keys.size() && cycle >= boot_cycles && !ps2.busy()) {
            if (key_cooldown > 0) {
                key_cooldown--;
            } else {
                char ch = script_keys[script_pos++];
                uint8_t code = 0;
                bool shift = false, ctrl = false;
                if (ascii_to_ps2(ch, code, shift, ctrl)) {
                    if (shift) ps2.push_key(0x12, false, false);
                    if (ctrl)  ps2.push_key(0x14, false, false);
                    ps2.push_key(code, false, false);
                    ps2.push_key(code, false, true);
                    if (ctrl)  ps2.push_key(0x14, false, true);
                    if (shift) ps2.push_key(0x12, false, true);
                }
                key_cooldown = (ch == '\n') ? 45000 : 3000;
            }
        }
        return !(halted_wfi || halted_illegal);
    };

    if (headless) {
        while (cycle < max_cycles) {
            if (!step_cycle()) break;
        }
        if (halted_illegal) {
            std::fprintf(stderr, "CPU halted on ILLEGAL_INST at cycle %llu (instrs %llu)\n",
                         (unsigned long long)cycle, (unsigned long long)instrs);
            exit_code = 2;
        } else if (halted_wfi) {
            std::printf("CPU halted cleanly on WFI at cycle %llu (instrs %llu, IPC %.3f)\n",
                        (unsigned long long)cycle, (unsigned long long)instrs,
                        cycle ? (double)instrs / (double)cycle : 0.0);
            exit_code = 0;
        } else {
            std::fprintf(stderr, "Reached max_cycles (%llu) without WFI (instrs %llu)\n",
                         (unsigned long long)max_cycles, (unsigned long long)instrs);
            exit_code = script_keys.empty() ? 0 : 3;
        }
    } else {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            delete top;
            return 1;
        }
        const char *drv = SDL_GetCurrentVideoDriver();
        if (!drv) drv = "unknown";
        std::printf("SDL2 video driver: %s (software renderer)\n", drv);
        if (std::strcmp(drv, "offscreen") == 0 && !std::getenv("SDL_VIDEODRIVER")) {
            std::fprintf(stderr,
                "Error: No X11 display (DISPLAY=%s); SDL2 fell back to 'offscreen'.\n"
                "  Reconnect with: ssh -Y nshreyas@caen (from XQuartz) or run inside CAEN VNC,\n"
                "  or use 'make verify' for headless simulation.\n",
                std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "(unset)");
            SDL_Quit();
            delete top;
            return 1;
        }
        SDL_Window *win = SDL_CreateWindow(
            "TestOS RISC-V (pfinal RV32IM)",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            FB_W * 2, FB_H * 2, SDL_WINDOW_RESIZABLE);
        if (!win) {
            std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            delete top;
            return 1;
        }
        SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) {
            std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
            SDL_DestroyWindow(win);
            SDL_Quit();
            delete top;
            return 1;
        }
        SDL_RenderSetLogicalSize(ren, FB_W, FB_H);
        SDL_Texture *tex = SDL_CreateTexture(
            ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, FB_W, FB_H);
        if (!tex) {
            std::fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
            SDL_DestroyRenderer(ren);
            SDL_DestroyWindow(win);
            SDL_Quit();
            delete top;
            return 1;
        }

        std::vector<uint8_t>  indices(FB_W * FB_H);
        std::vector<uint32_t> argb(FB_W * FB_H);

        bool running = true;
        bool rendered_halted = false;
        uint32_t last_frame_ticks = SDL_GetTicks();
        uint32_t last_fps_ticks   = last_frame_ticks;
        uint64_t last_cycle       = 0;

        while (running) {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) {
                    running = false;
                } else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
                    Ps2Map m = sdl_to_ps2(ev.key.keysym.scancode);
                    if (m.code != 0) {
                        ps2.push_key(m.code, m.extended, ev.type == SDL_KEYUP);
                    }
                }
            }

            if (!halted_wfi && !halted_illegal) {
                for (int b = 0; b < 10000; b++) {
                    if (!step_cycle()) break;
                }
            }

            uint32_t now = SDL_GetTicks();
            bool should_draw = (now - last_frame_ticks >= 50) ||
                               ((halted_wfi || halted_illegal) && !rendered_halted);
            if (should_draw) {
                read_fb_indices(top, indices);
                for (uint32_t i = 0; i < FB_W * FB_H; i++) {
                    argb[i] = palette_argb[indices[i]];
                }
                SDL_UpdateTexture(tex, nullptr, argb.data(), FB_W * sizeof(uint32_t));
                SDL_RenderClear(ren);
                SDL_RenderCopy(ren, tex, nullptr, nullptr);
                SDL_RenderPresent(ren);
                last_frame_ticks = now;
                if (halted_wfi || halted_illegal) rendered_halted = true;
            }

            if (now - last_fps_ticks >= 500) {
                double dt = (now - last_fps_ticks) / 1000.0;
                double khz = ((cycle - last_cycle) / dt) / 1000.0;
                char title[128];
                std::snprintf(title, sizeof(title),
                              "TestOS RISC-V | %.1f kHz | %llu cyc%s",
                              khz, (unsigned long long)cycle,
                              halted_wfi ? " [HALTED]" :
                              halted_illegal ? " [ILLEGAL]" : "");
                SDL_SetWindowTitle(win, title);
                last_fps_ticks = now;
                last_cycle = cycle;
            }

            if (halted_wfi || halted_illegal) {
                SDL_Delay(20);
            }
        }

        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
    }

    if (!dump_path.empty()) {
        std::vector<uint8_t> indices;
        read_fb_indices(top, indices);
        if (!write_ppm(dump_path, indices, palette_rgb)) {
            std::fprintf(stderr, "Warning: failed to write '%s'\n", dump_path.c_str());
        } else {
            std::printf("Saved framebuffer dump to %s\n", dump_path.c_str());
        }
    }

    delete top;
    return exit_code;
}
