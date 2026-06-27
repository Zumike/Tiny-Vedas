#define KERNEL_WIDTH 3
#define KERNEL_HEIGHT 3
#define INPUT_WIDTH 20
#define INPUT_HEIGHT 20

extern void eot_sequence();

void conv2d_mac(int *output, const int outputWidth, const int outputHeight,
                int *input,  const int inputWidth,  const int inputHeight,
                int *kernel, const int kernelWidth, const int kernelHeight) {

    for(int y = 0; y < inputHeight; y++) {

        for(int x = 0; x < inputWidth; x++) {

            // Initialize the accumulator for the current pixel
            int acc = 0;

            for(int ky = 0; ky < 3; ky++) {

                int inputY = ky + y - 1;

                for(int kx = 0; kx < 3; kx++) {

                    int inputX = kx + x - 1;

                    int inputCell = (inputX < 0 || inputX >= inputWidth ||
                                     inputY < 0 || inputY >= inputHeight)
                                      ? 0 : input[inputY * inputWidth + inputX];
                    
                    int kernelCell = kernel[ky * kernelWidth + kx];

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
            }

            // Write the final accumulated value back to memory
            output[y * outputWidth + x] = acc;
        }
    }
}

int main() {
    int output[INPUT_WIDTH * INPUT_HEIGHT];
    int input[INPUT_WIDTH * INPUT_HEIGHT];
    int kernel[KERNEL_WIDTH * KERNEL_HEIGHT] = {1, 1, 1,
                                                1, 1, 1,
                                                1, 1, 1};
    
    for(int i = 0; i < INPUT_WIDTH * INPUT_HEIGHT; i++) {
        input[i] = i;
    }
    
    conv2d_mac(output, INPUT_WIDTH, INPUT_HEIGHT, input, INPUT_WIDTH, INPUT_HEIGHT, kernel, KERNEL_WIDTH, KERNEL_HEIGHT);

    eot_sequence();
    return 0;
}