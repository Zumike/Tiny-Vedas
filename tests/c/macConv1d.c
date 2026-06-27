#define KERNEL_WIDTH 3
#define INPUT_WIDTH 20

extern void eot_sequence();

void conv1d_mac(int *output, const int outputWidth, 
                int *input,  const int inputWidth, 
                int *kernel, const int kernelWidth) {
    
    for(int i = 0; i < inputWidth; i++) {
        
        // Initialize the accumulator
        int acc = 0;

        for(int j = 0; j < 3; j++) {
            
            int inputIdx = j + i - 1; 
            int inputCell = (inputIdx < 0 || inputIdx >= inputWidth) ? 0 : input[inputIdx];
            int kernelCell = kernel[j];
            
            // Custom MAC Instruction: acc = acc + (kernelCell * inputCell)
            // Format: .insn r opcode, funct3, funct7, rd, rs1, rs2
            // Opcode: 0x33 (0110011) | funct3: 0 (000) | funct7: 3 (0000011)
            asm volatile (
                ".insn r 0x33, 0, 3, %0, %1, %2\n\t"
                : "+r" (acc)                // Output & Input: rd (also acts as rs3)
                : "r" (kernelCell),         // Input: rs1
                  "r" (inputCell)           // Input: rs2
            );
            
        }
        
        // Write the final accumulated value back to memory
        output[i] = acc;
    }
}

int main() {
    int output[INPUT_WIDTH];
    int input[INPUT_WIDTH];
    int kernel[KERNEL_WIDTH] = {1, 1, 1};
    
    for(int i = 0; i < INPUT_WIDTH; i++) {
        input[i] = i;
    }
    
    conv1d_mac(output, INPUT_WIDTH, input, INPUT_WIDTH, kernel, KERNEL_WIDTH);

    eot_sequence();
    return 0;
}