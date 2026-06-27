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
    logic [               XLEN-1:0] mac_mul_wb_data;
    logic [REG_FILE_ADDR_WIDTH-1:0] mac_mul_wb_rd_addr;
    logic                           mac_mul_wb_rd_wr_en;
    logic                           mac_mul_busy;

    // These need to be declared:
    logic [XLEN-1:0] mac_mul_wb_data_ff;
    logic [4:0]      mac_mul_wb_rd_addr_ff;
    logic            mac_mul_wb_rd_wr_en_ff;

    logic [XLEN-1:0]           mul_ff;

    // ADD outsignals
    logic [XLEN-1:0] a;
    logic [XLEN-1:0] b;

    logic [XLEN-1:0] a_e            [MAC_LAT:0];
    // logic [4:0]      out_rd_addr_e  [MAC_LAT:0]; 
    // logic [MAC_LAT:0]            out_rd_wr_en_e;

    idu1_out_t mac_mul_ctrl;

always_comb begin
    mac_mul_ctrl       = mac_ctrl;           // copy everything
    mac_mul_ctrl.mul   = mac_ctrl.mac;       // override mul
    mac_mul_ctrl.legal = mac_ctrl.legal & mac_ctrl.mac; // override legal
end
     

`ifndef SYNTHESIS
    logic [               XLEN-1:0] mac_instr_tag_out;
    logic [          INSTR_LEN-1:0] mac_instr_out;

    logic [               XLEN-1:0] mac_instr_tag_out_ff;
    logic [          INSTR_LEN-1:0] mac_instr_out_ff;
`endif

    // --------------------------- Input flops - Sideband ----------------------------------
    genvar lat;
    generate

        assign            a_e[0] = mac_ctrl.rs3_data;
        // assign  out_rd_addr_e[0] = mac_ctrl.rd_addr;
        // assign out_rd_wr_en_e[0] = mac_ctrl.rd & mac_ctrl.mac;

        for(lat = 0; lat < MAC_LAT; lat++) begin : gen_sideband_ff

            // register_sync_rstn #(
            //     .WIDTH(5)
            // ) out_rd_addr_ff (
            //     .clk (clk),
            //     .rstn(rstn),
            //     .din (out_rd_addr_e[lat]),
            //     .dout(out_rd_addr_e[lat+1])
            // );

            register_sync_rstn #(
                .WIDTH(XLEN)
            ) a_ff (
                .clk (clk),
                .rstn(rstn),
                .din (a_e[lat]),
                .dout(a_e[lat+1])
            );

            // register_sync_rstn #(
            //     .WIDTH(1)
            // ) out_rd_wr_en_ff (
            //     .clk (clk),
            //     .rstn(rstn),
            //     .din (out_rd_wr_en_e[lat]),
            //     .dout(out_rd_wr_en_e[lat+1])
            // );

        end
    endgenerate


    // --------------------------- Multiplication takes MUL_LAT cycles  ----------------------------------
    exu_mul exu_mul_inst (
          .clk          (clk),
          .rstn         (rstn),
          .freeze       (1'b0), // stall signals from the pipeline will not propagate into the multiplie
          .mul_ctrl     (mac_mul_ctrl),
          .out          (mac_mul_wb_data),
          .out_rd_addr  (mac_mul_wb_rd_addr),
          .out_rd_wr_en (mac_mul_wb_rd_wr_en),
          .mul_busy     (mac_mul_busy)
`ifndef SYNTHESIS
          ,
          .instr_tag_out(mac_instr_tag_out),
          .instr_out    (mac_instr_out)
`endif
    );

    // Capture the data result 
    register_sync_rstn #(
        .WIDTH(XLEN)
    ) b_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_mul_wb_data),
        .dout(mac_mul_wb_data_ff)
    );

    // Capture the rd adress
    register_sync_rstn #(
        .WIDTH(REG_FILE_ADDR_WIDTH)
    ) address_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_mul_wb_rd_addr),
        .dout(mac_mul_wb_rd_addr_ff)
    );

    // Capture the rd flag read enable 
    register_sync_rstn #(
        .WIDTH(1)
    ) enable_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_mul_wb_rd_wr_en),
        .dout(mac_mul_wb_rd_wr_en_ff)
    );

`ifndef SYNTHESIS
    register_sync_rstn #(
        .WIDTH(XLEN)
    ) instr_tag_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_instr_tag_out),
        .dout(mac_instr_tag_out_ff)
    );

    register_sync_rstn #(
        .WIDTH(INSTR_LEN)
    ) instr_out_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_instr_out),
        .dout(mac_instr_out_ff)
    );
`endif

    // Combinational behavioru

    // assign mac_busy = |out_rd_wr_en_e[MAC_LAT:1]; 
    assign mac_busy = mac_mul_busy | mac_mul_wb_rd_wr_en;

    assign a = a_e[MAC_LAT];
    assign b = mac_mul_wb_data_ff;
    
    assign          out = a + b; // Combinational adder
    assign  out_rd_addr = mac_mul_wb_rd_addr_ff;
    assign out_rd_wr_en = mac_mul_wb_rd_wr_en_ff;

`ifndef SYNTHESIS
    assign instr_out = mac_instr_out_ff;
    assign instr_tag_out = mac_instr_tag_out_ff;
`endif

always @(posedge clk) begin
  if (mac_ctrl.mac) begin
    $display("DEBUG: MAC Result: %d, rd_wr_en: %b", out, out_rd_wr_en);
  end
end

always @(posedge clk) begin
  if (mac_ctrl.mac) begin
    $display("DEBUG: MAC Operands - rs1:%d, rs2:%d, rs3:%d", mac_ctrl.rs1_data, mac_ctrl.rs2_data, mac_ctrl.rs3_data);
  end
end


endmodule