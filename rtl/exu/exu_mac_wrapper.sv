`ifndef GLOBAL_SVH
`include "global.svh"
`endif

`ifndef TYPES_SVH
`include "types.svh"
`endif

//The bridge that translates C++ pins into SystemVerilog structs.

module exu_mac_wrapper (
    input  logic        clk,
    input  logic        rstn,
    input  logic        freeze,
    
    // Flat ports for the C++ Verilator testbench to drive
    input  logic [31:0] rs1_data,
    input  logic [31:0] rs2_data,
    input  logic [31:0] rs3_data,
    input  logic        rs1_sign,
    input  logic        rs2_sign,
    input  logic        low,
    input  logic [4:0]  rd_addr,
    input  logic        rd,
    input  logic        legal,
    input  logic        mac,

    // Standard Outputs from the MAC
    output logic [31:0] out,
    output logic [4:0]  out_rd_addr,
    output logic        out_rd_wr_en,
    output logic        mac_busy
`ifndef SYNTHESIS
    ,
    output logic [XLEN-1:0] instr_tag_out,
    output logic [    31:0] instr_out
`endif
);

    // 1. Declare the struct
    idu1_out_t mac_ctrl;
    
    // 2. Pack the flat pins into the struct continuously
    always_comb begin
        mac_ctrl = '0; // Clear all fields to 0 by default to prevent X states
        
        mac_ctrl.rs1_data = rs1_data;
        mac_ctrl.rs2_data = rs2_data;
        mac_ctrl.rs3_data = rs3_data;
        mac_ctrl.rs1_sign = rs1_sign;
        mac_ctrl.rs2_sign = rs2_sign;
        mac_ctrl.low      = low;
        mac_ctrl.rd_addr  = rd_addr;
        mac_ctrl.rd       = rd;
        mac_ctrl.legal    = legal;
        mac_ctrl.mac      = mac ;
    end

    // 3. Instantiate your actual MAC unit
    exu_mac u_mac (
        .clk          (clk),
        .rstn         (rstn),
        .freeze       (freeze),
        .mac_ctrl     (mac_ctrl),
        .out          (out),
        .out_rd_addr  (out_rd_addr),
        .out_rd_wr_en (out_rd_wr_en),
        .mac_busy     (mac_busy)
`ifndef SYNTHESIS
        ,
        .instr_tag_out(instr_tag_out),
        .instr_out    (instr_out)
`endif
    );

endmodule