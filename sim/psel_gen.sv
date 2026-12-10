`include "sys_defs.svh"

module psel_gen #(parameter int WIDTH = 4, parameter int REQS = 1) (
    input  logic [WIDTH-1:0]      req,
    output logic [WIDTH-1:0]      gnt,
    output logic [WIDTH*REQS-1:0] gnt_bus,
    output logic                  empty
);
    assign empty = ~(|req);

    always_comb begin
        logic [WIDTH-1:0] rem;
        logic [WIDTH-1:0] pick;
        rem     = req;
        gnt     = '0;
        gnt_bus = '0;

        for (int j = 0; j < REQS; j++) begin
            pick = '0;
            if ((j % 2) == 0) begin
                for (int i = WIDTH - 1; i >= 0; i--) begin
                    if (rem[i] && pick == '0) begin
                        pick[i] = 1'b1;
                    end
                end
            end else begin
                for (int i = 0; i < WIDTH; i++) begin
                    if (rem[i] && pick == '0) begin
                        pick[i] = 1'b1;
                    end
                end
            end
            gnt_bus[(j + 1) * WIDTH - 1 -: WIDTH] = pick;
            gnt = gnt | pick;
            rem = rem & ~pick;
        end
    end
endmodule

module wand_sel #(parameter int WIDTH = 64) (
    input  logic [WIDTH-1:0] req,
    output logic [WIDTH-1:0] gnt
);
    always_comb begin
        gnt = '0;
        for (int i = WIDTH - 1; i >= 0; i--) begin
            if (req[i] && gnt == '0) begin
                gnt[i] = 1'b1;
            end
        end
    end
endmodule
