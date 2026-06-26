`ifndef GLOBAL_SVH
`include "global.svh"
`endif

`ifndef TYPES_SVH
`include "types.svh"
`endif

`ifndef MUL_PD_CONFIG_SVH
`include "mul_pd_config.svh"
`endif

module exu_mac (

    input  logic                 clk,
    input  logic                 rstn,
    input  logic                 freeze,
    input  idu1_out_t            mac_ctrl,
    output logic      [XLEN-1:0] out,
    output logic      [     4:0] out_rd_addr,
    output logic                 out_rd_wr_en,
    output logic                 mac_busy
`ifndef SYNTHESIS
    ,
    output logic [XLEN-1:0] instr_tag_out,
    output logic [    31:0] instr_out
`endif

);

    localparam int MUL_LAT = 1 + `MUL_PIPE_STAGE_AFTER_BOOTH + `MUL_PIPE_STAGE_CSA_LR1 + `MUL_PIPE_STAGE_CSA_LR2 + `MUL_PIPE_STAGE_CSA_LR3 + `MUL_PIPE_STAGE_CSA_LR4 + `MUL_PIPE_STAGES_CPA + 1;
    localparam int MAC_LAT = MUL_LAT + 1; 

    // MUL outsignals 
    logic [               XLEN-1:0] mul_wb_data;
    logic [REG_FILE_ADDR_WIDTH-1:0] mul_wb_rd_addr;
    logic                           mul_wb_rd_wr_en;
    logic                           mul_busy;

    logic [XLEN-1:0]           mul_ff;

    // ADD outsignals
    logic [XLEN-1:0] a;
    logic [XLEN-1:0] b;

    logic [XLEN-1:0] a_e            [MAC_LAT:0];
    logic [4:0]      out_rd_addr_e  [MAC_LAT:0]; 
    logic [MAC_LAT:0]            out_rd_wr_en_e;

`ifndef SYNTHESIS
    logic [               XLEN-1:0] mul_instr_tag_out;
    logic [          INSTR_LEN-1:0] mul_instr_out;
`endif

    // --------------------------- Input flops - Sideband ----------------------------------
    genvar lat;
    generate

        assign            a_e[0] = mac_ctrl.rs3_data;
        assign  out_rd_addr_e[0] = mac_ctrl.rd_addr;
        assign out_rd_wr_en_e[0] = mac_ctrl.rd & mac_ctrl.mac;

        for(lat = 0; lat < MAC_LAT; lat++) begin : gen_sideband_ff

            register_sync_rstn #(
                .WIDTH(5)
            ) out_rd_addr_ff (
                .clk (clk),
                .rstn(rstn),
                .din (out_rd_addr_e[lat]),
                .dout(out_rd_addr_e[lat+1])
            );

            register_sync_rstn #(
                .WIDTH(XLEN)
            ) a_ff (
                .clk (clk),
                .rstn(rstn),
                .din (a_e[lat]),
                .dout(a_e[lat+1])
            );

            register_sync_rstn #(
                .WIDTH(1)
            ) out_rd_wr_en_ff (
                .clk (clk),
                .rstn(rstn),
                .din (out_rd_wr_en_e[lat]),
                .dout(out_rd_wr_en_e[lat+1])
            );

        end
    endgenerate


    // --------------------------- Multiplication takes MUL_LAT cycles  ----------------------------------
    exu_mul exu_mul_inst (
          .clk          (clk),
          .rstn         (rstn),
          .freeze       (1'b0), // stall signals from the pipeline will not propagate into the multiplie
          .mul_ctrl     (mac_ctrl),
          .out          (mul_wb_data),
          .out_rd_addr  (mul_wb_rd_addr),
          .out_rd_wr_en (mul_wb_rd_wr_en),
          .mul_busy     (mul_busy)
`ifndef SYNTHESIS
          ,
          .instr_tag_out(mul_instr_tag_out),
          .instr_out    (mul_instr_out)
`endif
    );

    // Capture the result of the multiplication
    register_sync_rstn #(
        .WIDTH(XLEN)
    ) b_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mul_wb_data),
        .dout(mul_ff)
    );

    // Combinational behavioru

    assign mac_busy = |out_rd_wr_en_e[MAC_LAT-1:1]; 
    
    assign a = a_e[MAC_LAT];
    assign b = mul_ff;
    
    assign          out = a + b; // Combinational adder
    assign  out_rd_addr = out_rd_addr_e [MAC_LAT];
    assign out_rd_wr_en = out_rd_wr_en_e[MAC_LAT];

`ifndef SYNTHESIS
    assign instr_out = mul_instr_out;
    assign instr_tag_out = mul_instr_tag_out;
`endif


endmodule