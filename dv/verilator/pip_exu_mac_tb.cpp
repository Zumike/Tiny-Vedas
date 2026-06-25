#include <iostream>
#include <memory>
#include <iomanip>

#include "Vexu_mac_wrapper.h"
#include "verilated.h"
#include "verilated_vcd_c.h"

// ---------------------------------------------------------------------------
// Pipeline depth (must match RTL):
//   MUL_LAT = 1 + AFTER_BOOTH(0) + CSA_LR1(0) + CSA_LR2(0)
//             + CSA_LR3(1) + CSA_LR4(0) + CPA(2) + 1 = 5
//   MAC_LAT = MUL_LAT + 1 = 6
// Result appears MAC_LAT=6 rising edges after the cycle in which inputs
// are presented.
// ---------------------------------------------------------------------------
static constexpr int MAC_LAT = 6;

// Clock convention used throughout this file:
//   clk rises  at times: 1, 5, 9, 13, 17, ...  (odd multiples of 1, period=4)
//   clk falls  at times: 3, 7, 11, 15, 19, ...
//
// We drive inputs just before a rising edge (on the falling edge, or at
// time 0 for reset). We sample outputs just after a rising edge.
//
// Simpler implementation: half-period = 2 time units, period = 4.
//   clk = 1 at times 0,1 of each 4-unit period  → not convenient.
//
// INSTEAD we use the simplest correct pattern:
//   Toggle clock every 1 time unit.
//   clk starts at 0.
//   Rising edges at odd times: 1, 3, 5, ...  NO — this means period=2.
//
// Actually the original code's intent was period=4 (toggle every 2 units),
// but the toggle condition "sim_time % 2 == 0" fires at 0,2,4,... giving
// period=4 with edges at 0(→1), 2(→0), 4(→1), 6(→0), ...
// That means:
//   rising  edges at: 0, 4,  8, 12, 16, 20, ...
//   falling edges at: 2, 6, 10, 14, 18, 22, ...
//
// rstn goes high at time=10 (a falling edge).
// First falling edge with rstn=1: time=10 itself → we can drive at time=14
// (next falling edge after reset).
// ---------------------------------------------------------------------------

void clear_inputs(std::unique_ptr<Vexu_mac_wrapper>& top) {
    top->freeze   = 0;
    top->rs1_data = 0;
    top->rs2_data = 0;
    top->rs3_data = 0;
    top->rs1_sign = 0;
    top->rs2_sign = 0;
    top->low      = 1; // Request lower 32 bits
    top->rd_addr  = 0;
    top->rd       = 0;
    top->legal    = 0;
    top->mul      = 0;
}

// ---------------------------------------------------------------------------
// Test tracking
// ---------------------------------------------------------------------------
struct TestCase {
    const char* name;
    int32_t     expected;
    bool        printed;
};

static TestCase tests[] = {
    { "TEST1 (5*4+10=30, unsigned)"  ,  30, false },
    { "TEST2 (-2*3+(-5)=-11, signed)", -11, false },
    { "TEST3 (20*4+20=100, unsigned)", 100, false },
};
static int test_index = 0; // which test result we expect next

int main(int argc, char** argv) {

    // -----------------------------------------------------------------------
    // 1.  Verilator 5 context
    // -----------------------------------------------------------------------
    const std::unique_ptr<VerilatedContext> contextp{new VerilatedContext};
    contextp->commandArgs(argc, argv);
    contextp->traceEverOn(true);

    auto top = std::make_unique<Vexu_mac_wrapper>();

    auto tfp = std::make_unique<VerilatedVcdC>();
    top->trace(tfp.get(), 99);
    tfp->open("waveform.vcd");

    // Initial state
    top->clk  = 0;
    top->rstn = 0;
    clear_inputs(top);

    // -----------------------------------------------------------------------
    // Timing constants (all in simulation time units, period = 4 units)
    // Rising  edges: 0,  4,  8, 12, 16, 20, 24, 28, 32 ...
    // Falling edges: 2,  6, 10, 14, 18, 22, 26, 30, 34 ...
    //
    // Reset released (rstn→1) at sim_time == 10  (falling edge)
    // First usable falling edge after reset: 14
    // We inject Test1 at falling edge 14, Test2 at falling edge 18.
    //
    // Expected result timing:
    //   Test1 result rises at the rising edge 6 cycles after cycle of input:
    //     Input presented at rising edge 16 (first rising after falling-14 drive)
    //     → result valid at rising edge 16 + 6*4 = 40
    //   Test2 result at rising edge 20 + 6*4 = 44
    // -----------------------------------------------------------------------
    static constexpr vluint64_t RESET_RELEASE_TIME = 10; // falling edge
    static constexpr vluint64_t TEST1_DRIVE_TIME   = 14; // falling edge
    static constexpr vluint64_t TEST2_DRIVE_TIME   = 18; // falling edge
    static constexpr vluint64_t TEST3_DRIVE_TIME   = 22; // falling edge
    // Run well past when both results should appear (44+margin)
    static constexpr vluint64_t SIM_END_TIME       = 200;

    std::cout << "=== EXU_MAC Verilator Testbench ===" << std::endl;
    std::cout << "MAC_LAT=" << MAC_LAT
              << "  Expected Test1 result @ rising edge t=40"
              << "  Test2 @ t=44" << std::endl << std::endl;

    int pass = 0, fail = 0;

    // -----------------------------------------------------------------------
    // 2.  Main simulation loop
    // -----------------------------------------------------------------------
    while (contextp->time() < SIM_END_TIME && !contextp->gotFinish()) {

        vluint64_t t = contextp->time();

        // --- Release reset on the falling edge at time 10 ---
        if (t == RESET_RELEASE_TIME) {
            top->rstn = 1;
        }

        // --- Toggle clock every 2 time units ---
        if (t % 2 == 0) {
            top->clk = !top->clk;
        }

        // ---------------------------------------------------------------
        // Drive inputs on FALLING edge (clk just went 1→0)
        // Condition: clk is now 0, time is even, reset is active.
        // At t=2  : clk→0 (but rstn=0, skip)
        // At t=10 : clk→0, rstn just set to 1  → safe to start driving
        // ---------------------------------------------------------------
        bool falling_edge = (top->clk == 0) && (t % 2 == 0) && (top->rstn == 1);

        if (falling_edge) {
            // Default: de-assert valid signals every cycle (single-cycle pulse)
            top->rd    = 0;
            top->legal = 0;
            top->mul   = 0;

            // ----------------------------------------------------------
            // TEST 1: Unsigned MAC — 5 * 4 + 10 = 30
            // ----------------------------------------------------------
            if (t == TEST1_DRIVE_TIME) {
                top->rs1_data = 5;
                top->rs2_data = 4;
                top->rs3_data = 10;
                top->rs1_sign = 0;
                top->rs2_sign = 0;
                top->low      = 1;
                top->rd_addr  = 1;
                top->rd       = 1;
                top->legal    = 1;
                top->mul      = 1;

                std::cout << "[t=" << t << "] Driving TEST1: "
                          << "rs1=5 rs2=4 rs3=10 (unsigned) → expect 30"
                          << std::endl;
            }

            // ----------------------------------------------------------
            // TEST 2: Signed MAC — (-2) * 3 + (-5) = -11
            // ----------------------------------------------------------
            if (t == TEST2_DRIVE_TIME) {
                top->rs1_data = (uint32_t)(-2); // 0xFFFFFFFE
                top->rs2_data = 3;
                top->rs3_data = (uint32_t)(-5); // 0xFFFFFFFB
                top->rs1_sign = 1;
                top->rs2_sign = 1;
                top->low      = 1;
                top->rd_addr  = 2;
                top->rd       = 1;
                top->legal    = 1;
                top->mul      = 1;

                std::cout << "[t=" << t << "] Driving TEST2: "
                          << "rs1=-2 rs2=3 rs3=-5 (signed) → expect -11"
                          << std::endl;
            }

            // ----------------------------------------------------------
            // TEST 3: uNSI MAC — 20 * 4 + 20 = 100
            // ----------------------------------------------------------
            if(t == TEST3_DRIVE_TIME) {
                top->rs1_data = 20; 
                top->rs2_data = 4;
                top->rs3_data = 20; 
                top->rs1_sign = 0;
                top->rs2_sign = 0;
                top->low      = 1;
                top->rd_addr  = 3;
                top->rd       = 1;
                top->legal    = 1;
                top->mul      = 1;

                std::cout << "[t=" << t << "] Driving TEST3: "
                          << "rs1=20 rs2=4 rs3=20 (signed) → expect 30"
                          << std::endl;

            }
        }

        // --- Evaluate combinational logic ---
        top->eval();
        tfp->dump(t);

        // ---------------------------------------------------------------
        // Sample outputs on RISING edge (clk just went 0→1)
        // ---------------------------------------------------------------
        bool rising_edge = (top->clk == 1) && (t % 2 == 0) && (top->rstn == 1);

        if (rising_edge && top->out_rd_wr_en == 1) {
            int32_t result      = (int32_t)top->out;
            int     dest_reg    = (int)top->out_rd_addr;

            // Determine which test this result belongs to
            const char* tname    = (test_index < 3) ? tests[test_index].name : "EXTRA";
            int32_t     expected = (test_index < 3) ? tests[test_index].expected : 0;
            bool        ok       = (result == expected);

            std::cout << std::endl
                      << "[t=" << std::setw(3) << t << "] RESULT  "  << tname << std::endl
                      << "         Dest Reg : x" << dest_reg          << std::endl
                      << "         Got      : " << result
                      << "  (0x" << std::hex << (uint32_t)result << std::dec << ")" << std::endl
                      << "         Expected : " << expected            << std::endl
                      << "         Status   : " << (ok ? "PASS ✓" : "FAIL ✗") << std::endl;

            if (ok) ++pass; else ++fail;
            if (test_index < 2) tests[test_index].printed = true;
            ++test_index;
        }

        contextp->timeInc(1);
    }

    // -----------------------------------------------------------------------
    // 3.  Final summary
    // -----------------------------------------------------------------------
    tfp->close();

    std::cout << std::endl
              << "=============================" << std::endl
              << " SIMULATION COMPLETE"          << std::endl
              << " PASS: " << pass               << std::endl
              << " FAIL: " << fail               << std::endl;

    if (test_index < 3) {
        std::cout << " WARNING: Only " << test_index
                  << " of 3 results were observed. "
                  << "Check MAC_LAT or simulation end time." << std::endl;
    }

    std::cout << "=============================" << std::endl;

    return (fail == 0 && test_index == 3) ? 0 : 1;
}