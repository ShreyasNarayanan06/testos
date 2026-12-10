`include "sys_defs.svh"

module sim_top (
    input  logic clock,
    input  logic reset,
    input  logic pix_clk,
    input  logic ps2_clk_i,
    input  logic ps2_data_i,
    input  logic rtc_i,

    input  MEM_TAG   mem2proc_transaction_tag,
    input  MEM_BLOCK mem2proc_data,
    input  MEM_TAG   mem2proc_data_tag,

    output MEM_COMMAND proc2mem_command,
    output ADDR        proc2mem_addr,
    output MEM_BLOCK   proc2mem_data,
    output MEM_SIZE    proc2mem_size,

    output logic       halted_wfi,
    output logic       halted_illegal,
    output logic [3:0] retired_count,

    input  logic [14:0] dbg_fb_word_addr,
    output logic [31:0] dbg_fb_word_data
);
    COMMIT_PACKET [`N-1:0] committed_insts;

    cpu dut (
        .clock(clock),
        .reset(reset),
        .mem2proc_transaction_tag(mem2proc_transaction_tag),
        .mem2proc_data(mem2proc_data),
        .mem2proc_data_tag(mem2proc_data_tag),
        .proc2mem_command(proc2mem_command),
        .proc2mem_addr(proc2mem_addr),
        .proc2mem_data(proc2mem_data),
        .proc2mem_size(proc2mem_size),
        .committed_insts(committed_insts),
        .debug_mem_addr('0),
        .debug_mem_backing('0),
        .debug_mem_data(),
        .ps2_clk_i(ps2_clk_i),
        .ps2_data_i(ps2_data_i),
        .rtc_i(rtc_i),
        .uart_rx_i(1'b1),
        .uart_tx_o(),
        .gpio_i('0),
        .gpio_o(),
        .gpio_oe_o(),
        .pix_clk(pix_clk),
        .vga_r(),
        .vga_g(),
        .vga_b(),
        .vga_clk(),
        .vga_blank_n(),
        .vga_sync_n(),
        .vga_hs(),
        .vga_vs()
    );

    always_comb begin
        halted_wfi     = 1'b0;
        halted_illegal = 1'b0;
        retired_count  = 4'd0;
        for (int i = 0; i < `N; i++) begin
            if (committed_insts[i].valid) begin
                retired_count = retired_count + 4'd1;
                if (committed_insts[i].halt)    halted_wfi     = 1'b1;
                if (committed_insts[i].illegal) halted_illegal = 1'b1;
            end
        end
    end

    assign dbg_fb_word_data = (dbg_fb_word_addr < 15'd19200)
        ? dut.peripherals.screen.fb.mem[dbg_fb_word_addr]
        : 32'h0;
endmodule
