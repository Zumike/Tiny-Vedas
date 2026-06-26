// =============================================================================
//  exu_tb.cpp  –  Verilator testbench for exu_wrapper (MAC-only configuration)
//
//  DUT : Vexu_wrapper   (generated from exu_wrapper.sv)
//  Unit under test inside the wrapper: exu → exu_mac → exu_mul
//
//  Clock / timing convention  (identical to exu_mac_tb.cpp)
//  ─────────────────────────────────────────────────────────
//  Toggle every 2 time-units → period = 4 units.
//  clk starts at 0; first toggle (0→1) at t=0.
//    Rising  edges : t =  0,  4,  8, 12, 16, 20, ...
//    Falling edges : t =  2,  6, 10, 14, 18, 22, ...
//
//  rstn released (0→1) on the falling edge at t = RESET_RELEASE_TIME (10).
//  Inputs are driven on falling edges (setup before the next rising edge).
//  Outputs are sampled on rising edges when exu_wb_rd_wr_en == 1.
//
//  Pipeline latency
//  ────────────────
//  MAC_LAT = MUL_LAT + 1
//  MUL_LAT = 1 + AFTER_BOOTH(0) + CSA_LR1(0) + CSA_LR2(0)
//              + CSA_LR3(1)     + CSA_LR4(0)  + CPA(2)    + 1 = 5
//  MAC_LAT = 5 + 1 = 6
//
//  NOTE: Verify MAC_LAT against your mul_pd_config.svh.  The constant below
//        must match the RTL.  Change it and recompile if results arrive a
//        cycle early or late.
//
//  Test vector encoding
//  ────────────────────
//  Each TestVector drives one MAC operation:
//      result = (rs1 * rs2)_low32  +  rs3      (unsigned or signed)
//  rs1_sign / rs2_sign control the signedness of the multiplier inputs.
//  low = 1  → lower 32 bits of the 64-bit product are used.
// =============================================================================

#include <iostream>
#include <iomanip>
#include <memory>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>

#include "Vexu_wrapper.h"
#include "verilated.h"
#include "verilated_vcd_c.h"

// ---------------------------------------------------------------------------
// Pipeline depth – adjust to match your mul_pd_config.svh
// ---------------------------------------------------------------------------
static constexpr int MAC_LAT = 6;

// ---------------------------------------------------------------------------
// Timing constants
// ---------------------------------------------------------------------------
static constexpr vluint64_t RESET_RELEASE_TIME = 10;   // falling edge t=10
static constexpr vluint64_t FIRST_DRIVE_TIME   = 14;   // first falling edge after reset
static constexpr int        DRIVE_PERIOD       = 4;    // clock period in sim-time units
static constexpr vluint64_t SIM_END_TIME       = 500;  // generous margin

// ---------------------------------------------------------------------------
// Test vector definition
// ---------------------------------------------------------------------------
struct TestVector {
    const char* name;
    uint32_t    rs1;       // multiplier  A
    uint32_t    rs2;       // multiplier  B
    uint32_t    rs3;       // addend      C  (accumulate)
    bool        rs1_sign;  // treat rs1 as signed
    bool        rs2_sign;  // treat rs2 as signed
    uint8_t     rd_addr;   // destination register
    int32_t     expected;  // expected 32-bit result
};

// ---------------------------------------------------------------------------
// Reference model  (mirrors RTL: lower 32 bits of rs1*rs2 + rs3)
// ---------------------------------------------------------------------------
static int32_t mac_ref(const TestVector& v) {
    // Sign-extend operands when the sign flag is set
    int64_t a = v.rs1_sign ? (int64_t)(int32_t)v.rs1 : (int64_t)(uint32_t)v.rs1;
    int64_t b = v.rs2_sign ? (int64_t)(int32_t)v.rs2 : (int64_t)(uint32_t)v.rs2;
    int64_t c = (int64_t)(int32_t)v.rs3;   // rs3 is always sign-extended in the RTL add

    int64_t product = a * b;
    int32_t low32   = (int32_t)(product & 0xFFFFFFFF);
    return  (int32_t)((int64_t)low32 + c);
}

// ---------------------------------------------------------------------------
// Test vectors
// ---------------------------------------------------------------------------
static const TestVector TESTS[] = {
    //  name                          rs1        rs2        rs3   s1     s2   rd  expected
    // ── basic unsigned ──────────────────────────────────────────────────────────────────
    { "T01 unsigned  5*4+10=30",      5,         4,         10,   false, false, 1,  30          },
    { "T02 unsigned  0*999+0=0",      0,         999,       0,    false, false, 2,  0           },
    { "T03 unsigned  1*1+0=1",        1,         1,         0,    false, false, 3,  1           },
    { "T04 unsigned  0xFFFF*2+1",     0xFFFF,    2,         1,    false, false, 4,  0x1FFFF     },

    // ── signed ──────────────────────────────────────────────────────────────────────────
    { "T05 signed   -1*1+0=-1",       (uint32_t)(-1), 1,   0,    true,  false, 5,  -1          },
    { "T06 signed   -5*-4+0=20",      (uint32_t)(-5), (uint32_t)(-4), 0, true, true, 6, 20     },
    { "T07 signed   -3*7+100=79",     (uint32_t)(-3), 7,   100,  true,  false, 7,  79          },
    { "T08 signed   INT_MIN*-1",      0x80000000u, (uint32_t)(-1), 0, true, true,  8,
          mac_ref({"", 0x80000000u, (uint32_t)(-1), 0, true, true, 0, 0})            },

    // ── accumulator stress ───────────────────────────────────────────────────────────────
    { "T09 rs3=0xFFFFFFFF unsigned",  1,         1,         0xFFFFFFFF, false, false, 9,
          mac_ref({"", 1, 1, 0xFFFFFFFF, false, false, 0, 0})                        },
    { "T10 large product wrap",       0xFFFFFFFF, 0xFFFFFFFF, 0, false, false, 10,
          mac_ref({"", 0xFFFFFFFF, 0xFFFFFFFF, 0, false, false, 0, 0})               },
};
static constexpr int N_TESTS = (int)(sizeof(TESTS) / sizeof(TESTS[0]));

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static void clear_inputs(Vexu_wrapper* top) {
    top->rs1_data = 0;
    top->rs2_data = 0;
    top->rs3_data = 0;
    top->rs1_sign = 0;
    top->rs2_sign = 0;
    top->low      = 1;   // always request lower 32-bit result
    top->rd_addr  = 0;
    top->rd       = 0;
    top->legal    = 0;
    top->mac      = 0;
}

static void drive_vector(Vexu_wrapper* top, const TestVector& v) {
    top->rs1_data = v.rs1;
    top->rs2_data = v.rs2;
    top->rs3_data = v.rs3;
    top->rs1_sign = v.rs1_sign ? 1 : 0;
    top->rs2_sign = v.rs2_sign ? 1 : 0;
    top->low      = 1;
    top->rd_addr  = v.rd_addr;
    top->rd       = 1;
    top->legal    = 1;
    top->mac      = 1;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {

    // ── Verilator 5 context ────────────────────────────────────────────────
    const std::unique_ptr<VerilatedContext> contextp{new VerilatedContext};
    contextp->commandArgs(argc, argv);
    contextp->traceEverOn(true);

    auto top = std::make_unique<Vexu_wrapper>();

    auto tfp = std::make_unique<VerilatedVcdC>();
    top->trace(tfp.get(), 99);
    tfp->open("exu_waveform.vcd");

    // ── Initial state ──────────────────────────────────────────────────────
    top->clk  = 0;
    top->rstn = 0;
    clear_inputs(top.get());

    // ── Pre-compute expected drive times for each test vector ──────────────
    // Tests are injected on consecutive falling edges starting at
    // FIRST_DRIVE_TIME, one per clock cycle.
    std::vector<vluint64_t> drive_times(N_TESTS);
    for (int i = 0; i < N_TESTS; ++i)
        drive_times[i] = FIRST_DRIVE_TIME + (vluint64_t)i * DRIVE_PERIOD;

    // Compute expected result times: result appears MAC_LAT rising edges after
    // the rising edge that immediately follows the falling-edge drive.
    // The rising edge after a falling edge at time F is F+2.
    // Each subsequent rising edge is +4.
    // → result_rising = (F+2) + MAC_LAT*4
    std::vector<vluint64_t> result_times(N_TESTS);
    for (int i = 0; i < N_TESTS; ++i)
        result_times[i] = (drive_times[i] + 2) + (vluint64_t)MAC_LAT * DRIVE_PERIOD;

    vluint64_t sim_end = result_times[N_TESTS - 1] + 40; // safety margin
    if (sim_end < SIM_END_TIME) sim_end = SIM_END_TIME;

    // ── Banner ────────────────────────────────────────────────────────────
    std::cout << "╔══════════════════════════════════════════════════════╗\n"
              << "║      EXU Wrapper (MAC-only) Verilator Testbench      ║\n"
              << "╚══════════════════════════════════════════════════════╝\n"
              << "  MAC_LAT   = " << MAC_LAT  << " cycles\n"
              << "  N_TESTS   = " << N_TESTS  << "\n"
              << "  SIM END   = t=" << sim_end << "\n\n"
              << std::left
              << std::setw(30) << "Test"
              << std::setw(12) << "Drive@t"
              << std::setw(12) << "Expect@t"
              << std::setw(12) << "Expected"
              << "\n"
              << std::string(66, '-') << "\n";

    for (int i = 0; i < N_TESTS; ++i)
        std::cout << std::setw(30) << TESTS[i].name
                  << std::setw(12) << drive_times[i]
                  << std::setw(12) << result_times[i]
                  << std::setw(12) << TESTS[i].expected
                  << "\n";
    std::cout << std::string(66, '-') << "\n\n";

    // ── Simulation state ───────────────────────────────────────────────────
    int drive_idx  = 0;   // next test to inject
    int result_idx = 0;   // next result we expect
    int pass = 0, fail = 0;

    // ── Main loop ──────────────────────────────────────────────────────────
    while (contextp->time() < sim_end && !contextp->gotFinish()) {

        vluint64_t t = contextp->time();

        // ── Release reset on falling edge at t=RESET_RELEASE_TIME ──────────
        if (t == RESET_RELEASE_TIME)
            top->rstn = 1;

        // ── Toggle clock every 2 time units ────────────────────────────────
        if (t % 2 == 0)
            top->clk = !top->clk;

        // ── Falling edge: drive inputs ──────────────────────────────────────
        bool falling = (top->clk == 0) && (t % 2 == 0) && (top->rstn == 1);

        if (falling) {
            // De-assert valid signals by default (single-cycle pulse)
            top->rd    = 0;
            top->legal = 0;
            top->mac   = 0;

            if (drive_idx < N_TESTS && t == drive_times[drive_idx]) {
                drive_vector(top.get(), TESTS[drive_idx]);
                std::cout << "[t=" << std::setw(4) << t << "] ► DRIVE  "
                          << TESTS[drive_idx].name << "\n"
                          << "           rs1=0x" << std::hex << std::setw(8) << std::setfill('0')
                          << TESTS[drive_idx].rs1
                          << "  rs2=0x" << std::setw(8) << TESTS[drive_idx].rs2
                          << "  rs3=0x" << std::setw(8) << TESTS[drive_idx].rs3
                          << std::dec << std::setfill(' ')
                          << "  s1=" << (int)TESTS[drive_idx].rs1_sign
                          << "  s2=" << (int)TESTS[drive_idx].rs2_sign
                          << "  rd=x" << (int)TESTS[drive_idx].rd_addr
                          << "\n";
                ++drive_idx;
            }
        }

        // ── Evaluate combinational logic ────────────────────────────────────
        top->eval();
        tfp->dump(t);

        // ── Rising edge: sample outputs ─────────────────────────────────────
        bool rising = (top->clk == 1) && (t % 2 == 0) && (top->rstn == 1);

        if (rising && top->exu_wb_rd_wr_en == 1) {
            int32_t  got      = (int32_t)top->exu_wb_data;
            uint8_t  dest     = (uint8_t)top->exu_wb_rd_addr;
            bool     busy     = (bool)top->exu_mac_busy;

            if (result_idx < N_TESTS) {
                int32_t  expected = TESTS[result_idx].expected;
                bool     ok       = (got == expected);

                std::cout << "\n[t=" << std::setw(4) << t << "] ◄ RESULT "
                          << TESTS[result_idx].name << "\n"
                          << "           Dest Reg  : x" << (int)dest        << "\n"
                          << "           Got       : " << std::setw(12) << got
                          << "   (0x" << std::hex << std::setw(8) << std::setfill('0')
                          << (uint32_t)got << std::dec << std::setfill(' ') << ")\n"
                          << "           Expected  : " << std::setw(12) << expected
                          << "   (0x" << std::hex << std::setw(8) << std::setfill('0')
                          << (uint32_t)expected << std::dec << std::setfill(' ') << ")\n"
                          << "           mac_busy  : " << busy               << "\n"
                          << "           Status    : " << (ok ? "PASS ✓" : "FAIL ✗") << "\n";

                if (ok) ++pass; else ++fail;
                ++result_idx;
            } else {
                // Spurious assertion – flag it
                std::cout << "\n[t=" << std::setw(4) << t
                          << "] WARNING: unexpected exu_wb_rd_wr_en assertion "
                          << "(data=0x" << std::hex << (uint32_t)got << std::dec << ")\n";
                ++fail;
            }
        }

        contextp->timeInc(1);
    }

    // ── Wrap up ────────────────────────────────────────────────────────────
    top->eval();
    tfp->close();

    std::cout << "\n"
              << "╔══════════════════════════════════════╗\n"
              << "║         SIMULATION COMPLETE          ║\n"
              << "╠══════════════════════════════════════╣\n"
              << "║  Results observed : " << std::setw(3) << result_idx
              << " / " << N_TESTS << "              ║\n"
              << "║  PASS             : " << std::setw(3) << pass   << "                  ║\n"
              << "║  FAIL             : " << std::setw(3) << fail   << "                  ║\n"
              << "╚══════════════════════════════════════╝\n";

    if (result_idx < N_TESTS) {
        std::cout << "\nWARNING: only " << result_idx << "/" << N_TESTS
                  << " results were observed.\n"
                  << "  → Check MAC_LAT constant (currently " << MAC_LAT
                  << ") or increase SIM_END_TIME.\n";
    }

    return (fail == 0 && result_idx == N_TESTS) ? 0 : 1;
}