`ifndef GLOBAL_SVH
`include "global.svh"
`endif

`ifndef TYPES_SVH
`include "types.svh"
`endif

// The bridge that translates C++ pins into SystemVerilog structs.
// Instantiates exu with only HAS_MAC=1; all other function units disabled.

module exu_wrapper (
    input  logic        clk,
    input  logic        rstn,

    // Flat ports for the C++ Verilator testbench to drive (idu1_out_t fields)
    input  logic [31:0] rs1_data,
    input  logic [31:0] rs2_data,
    input  logic [31:0] rs3_data,
    input  logic        rs1_sign,
    input  logic        rs2_sign,
    input  logic        low,
    input  logic [4:0]  rd_addr,
    input  logic        rd,    // indicates the instruction writes back to a destination register, which is what gates out_rd_wr_en through the sideband shift registers in exu_mac
    input  logic        legal, // tells the pipeline this is a valid, non-flushed instruction. Without it the instruction is ignored even if all operands are present
    //input  logic        mul, // used inside the mac
    input  logic        mac,

    // EXU writeback outputs (driven exclusively by the MAC in this configuration)
    output logic [31:0] exu_wb_data,
    output logic [4:0]  exu_wb_rd_addr,
    output logic        exu_wb_rd_wr_en,
    output logic        exu_mac_busy
`ifndef SYNTHESIS
    ,
    output logic [XLEN-1:0] instr_tag_out,
    output logic [    31:0] instr_out
`endif
);

    // 1. Declare the struct
    idu1_out_t idu1_out;

    // 2. Pack the flat pins into the struct continuously
    always_comb begin
        idu1_out = '0; // Clear all fields to 0 by default to prevent X states

        idu1_out.rs1_data = rs1_data;
        idu1_out.rs2_data = rs2_data;
        idu1_out.rs3_data = rs3_data;
        idu1_out.rs1_sign = rs1_sign;
        idu1_out.rs2_sign = rs2_sign;
        idu1_out.low      = low;
        idu1_out.rd_addr  = rd_addr;
        idu1_out.rd       = rd;
        idu1_out.legal    = legal;
        //idu1_out.mul      = mul;
        idu1_out.mac      = mac;
    end

    // 3. Tie off unused exu outputs that are not driven when HAS_LSU/ALU/MUL/DIV=0
    logic        exu_mul_busy_nc;
    logic        exu_div_busy_nc;
    logic [31:0] pc_out_nc;
    logic        pc_load_nc;
    logic        lsu_req_valid_nc;
    idu1_out_t   lsu_req_ctrl_nc;

    // 4. Instantiate exu with MAC only; all other units disabled
    exu #(
        .HAS_MAC (1),
        .HAS_ALU (1),
        .HAS_MUL (1),
        .HAS_DIV (1),
        .HAS_LSU (1)
    ) exu_inst (
        .clk              (clk),
        .rstn             (rstn),
        .idu1_out         (idu1_out),
        .exu_wb_data      (exu_wb_data),
        .exu_wb_rd_addr   (exu_wb_rd_addr),
        .exu_wb_rd_wr_en  (exu_wb_rd_wr_en),
        .exu_mul_busy     (exu_mul_busy_nc),
        .exu_mac_busy     (exu_mac_busy),
        .exu_div_busy     (exu_div_busy_nc),
        .lsu_req_valid    (lsu_req_valid_nc),
        .lsu_req_ctrl     (lsu_req_ctrl_nc),
        .lsu_req_ready    (1'b0),
        .lsu_resp_valid   (1'b0),
        .lsu_resp_data    ('0),
        .lsu_resp_rd_addr ('0),
        .pc_out           (pc_out_nc),
        .pc_load          (pc_load_nc)
`ifndef SYNTHESIS
        ,
        .lsu_debug_store_dc2_valid      (1'b0),
        .lsu_debug_store_dc2_instr_tag  ('0),
        .lsu_debug_store_dc2_instr      ('0),
        .lsu_debug_store_dc2_addr       ('0),
        .lsu_debug_store_dc2_wdata      ('0),
        .lsu_debug_store_dc3_valid      (1'b0),
        .lsu_debug_store_dc3_instr_tag  ('0),
        .lsu_debug_store_dc3_instr      ('0),
        .lsu_debug_store_dc3_addr       ('0),
        .lsu_debug_store_dc3_wdata      ('0),
        .lsu_instr_tag_out              ('0),
        .lsu_instr_out                  ('0),
        .instr_tag_out                  (instr_tag_out),
        .instr_out                      (instr_out),
        .debug                          ()
`endif
    );

endmodule