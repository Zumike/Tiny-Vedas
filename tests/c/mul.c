extern void eot_sequence();

int main() {

    int a = 2;
    int b = 3;
    int c = a * b;

    // If the hardware is correct, 'acc' should now be 6.
    // The eot_sequence will allow you to inspect the register in the simulator.
    eot_sequence();
    return 0;
}