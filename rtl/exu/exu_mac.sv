`ifndef GLOBAL_SVH
`include "global.svh"
`endif

`ifndef TYPES_SVH
`include "types.svh"
`endif

`ifndef MUL_PD_CONFIG_SVH
`include "mul_pd_config.svh"
`endif

// =============================================================================
// Module      : exu_mac
// Description : Multiply-Accumulate (MAC) execution unit.
//
//               Computes:  rd = rs3 + (rs1 * rs2)
//
//               The operation is split into two sequential stages:
//
//                 Stage 1 – Multiply (MUL_LAT cycles)
//                   Instantiates exu_mul, which performs a pipelined
//                   Booth-encoded multiplication of rs1 and rs2 through a
//                   configurable chain of CSA and CPA stages.
//
//                 Stage 2 – Accumulate (1 cycle)
//                   One additional pipeline register captures the MUL result,
//                   then a combinational adder sums it with rs3.
//                   rs3 is kept synchronised with the multiply pipeline by
//                   an equal-depth chain of flops (a_e[]).
//
//               Total latency  :  MAC_LAT = MUL_LAT + 1  cycles
//               Write-back     :  out / out_rd_addr / out_rd_wr_en
//               Back-pressure  :  mac_busy is asserted while either the
//                                 multiplier is running or the accumulate
//                                 stage holds a valid result.
// =============================================================================


module exu_mac (

    input  logic                 clk,            // System clock
    input  logic                 rstn,           // Synchronous active-lowreset  
    input  logic                 freeze,         //  When asserted, stalls the entire pipeline

    input  idu1_out_t            mac_ctrl,       // Decoded instruction packet (rs1/rs2/rs3 data + control)

    // Write-back interface
    output logic      [XLEN-1:0] out,            // Accumulate result: rs3 + (rs1 * rs2)
    output logic      [     4:0] out_rd_addr,    // Destination register address
    output logic                 out_rd_wr_en,   // Register-file write enable

    // Hazard 
    output logic                 mac_busy        // Asserted while the MAC pipeline is occupied

`ifndef SYNTHESIS
    // Simulation sideband – tracks the instruction through the pipeline
    ,
    output logic [XLEN-1:0] instr_tag_out,
    output logic [    31:0] instr_out
`endif

);
    // Number of cycles from rs1/rs2 input to the exu_mul output
    localparam int MUL_LAT = 1 
                           + `MUL_PIPE_STAGE_AFTER_BOOTH 
                           + `MUL_PIPE_STAGE_CSA_LR1 
                           + `MUL_PIPE_STAGE_CSA_LR2 
                           + `MUL_PIPE_STAGE_CSA_LR3 
                           + `MUL_PIPE_STAGE_CSA_LR4 
                           + `MUL_PIPE_STAGES_CPA 
                           + 1;

    //Total MAC latency
    localparam int MAC_LAT = MUL_LAT + 1; // The extra +1 accounts for the capture register 
                                          // that holds the MUL result before the adder. 

    // exu_mul output signals (MUL_LAT cycles after input)
    logic [               XLEN-1:0] mac_mul_wb_data;       // Multiplication result
    logic [REG_FILE_ADDR_WIDTH-1:0] mac_mul_wb_rd_addr;    // Destination register address from MUL
    logic                           mac_mul_wb_rd_wr_en;   // MUL write-enable 
    logic                           mac_mul_busy;          // MUL pipeline occupancy flag
    
    // exu_mul input signals
    logic      mac_mul_freeze;
    idu1_out_t mac_mul_ctrl;

    // Accumulate-stage capture registers
    logic [XLEN-1:0] mac_mul_wb_data_ff;     // Captured MUL result (b in the adder)
    logic [4:0]      mac_mul_wb_rd_addr_ff;  // Captured destination register address
    logic            mac_mul_wb_rd_wr_en_ff; // Captured write-enable

    // Adder operands: rs3 = rs3 + (rs1 * rs2)
    logic [XLEN-1:0] a; //  = rs3
    logic [XLEN-1:0] b; //  = rs1 * rs2

    // rs3 delay pipeline
    logic [XLEN-1:0] a_e [MAC_LAT:0];

`ifndef SYNTHESIS
     // Simulation sideband signals from exu_mul
    logic [               XLEN-1:0] mac_instr_tag_out;  
    logic [          INSTR_LEN-1:0] mac_instr_out;
 
    // Capture registers (delay by one cycle to align with accumulate stage)
    logic [               XLEN-1:0] mac_instr_tag_out_ff;
    logic [          INSTR_LEN-1:0] mac_instr_out_ff;
`endif

    //Control packet patching
    always_comb begin
        mac_mul_ctrl       = mac_ctrl;           // copy everything
        mac_mul_ctrl.mul   = mac_ctrl.mac;       // override mul
        mac_mul_ctrl.legal = mac_ctrl.legal & mac_ctrl.mac; // override legal
    end

    // Freeze is forwarded unmodified to exu_mul
    assign mac_mul_freeze = freeze;
     

    // ================================ RS3 delay pipeline - Sideband ==========================================
    genvar lat;
    generate

        assign a_e[0] = mac_ctrl.rs3_data;

        for(lat = 0; lat < MAC_LAT; lat++) begin : gen_sideband_ff

            register_sync_rstn #(
                .WIDTH(XLEN)
            ) a_ff (
                .clk (clk),
                .rstn(rstn),
                .din (a_e[lat]),
                .dout(a_e[lat+1])
            );

        end
    endgenerate


    // ============================= STAGE 1: Multiplier (MUL_LAT cycles) =====================================
    exu_mul exu_mul_inst (
          .clk          (clk),
          .rstn         (rstn),
          .freeze       (mac_mul_freeze), 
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

    // ============================= STAGE 2:  Accumulate capture registers (+1 cycle) =========================

    // Capture the MUL data result 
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

    //  Capture the register-file write-enable flag
    register_sync_rstn #(
        .WIDTH(1)
    ) enable_ff (
        .clk (clk),
        .rstn(rstn),
        .din (mac_mul_wb_rd_wr_en),
        .dout(mac_mul_wb_rd_wr_en_ff)
    );

`ifndef SYNTHESIS
    // Simulation sideband capture registers (same +1 cycle delay)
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
    
    //  ===========================FINAL COMBINATIONAL ADDER ========================

    // Busy flag: high whenever the mul pipeline is still performing an instruction or
    //            the MUL has finished but the result has not been registered yet 
    assign mac_busy = mac_mul_busy | mac_mul_wb_rd_wr_en;

    assign a = a_e[MAC_LAT];
    assign b = mac_mul_wb_data_ff;
    
    assign          out = a + b;                    // Combinational accumulate
    assign  out_rd_addr = mac_mul_wb_rd_addr_ff;    // Pass through destination register
    assign out_rd_wr_en = mac_mul_wb_rd_wr_en_ff;   // Pass through write-enable

`ifndef SYNTHESIS
    assign instr_out = mac_instr_out_ff;
    assign instr_tag_out = mac_instr_tag_out_ff;
`endif

endmodule