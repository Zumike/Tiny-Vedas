extern void eot_sequence();

int main() {
    int acc = 1;
    int kernel = 2;
    int input = 3;

    // Force register x15 to 0 before the operation
    //asm volatile ("mv x15, x0");

    // Perform one single MAC operation: x15 = 1 + (2 * 3) = 7
    asm volatile (
    ".insn r 0x33, 0, 3, %0, %1, %2\n\t"
    "nop\n\t"
    "nop\n\t"
    "nop\n\t"
    "nop\n\t"
    "nop\n\t"
    "nop\n\t"
    : "+r" (acc)
    : "r" (kernel), "r" (input)
);

    // If the hardware is correct, 'acc' should now be 6.
    // The eot_sequence will allow you to inspect the register in the simulator.
    eot_sequence();
    return 0;
}