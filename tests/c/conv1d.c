#define KERNEL_WIDTH 3
#define INPUT_WIDTH 20

extern void eot_sequence();

void conv1d(int *output, const int outputWidth, 
                    int *input,  const int inputWidth, 
                    int *kernel, const int kernelWidth) {
    
    for(int i = 0; i < inputWidth; i++) {
        
        output[i] = 0;

        for(int j = 0; j < 3; j++) {
            
            int inputIdx = j + i - 1; 
            int inputCell = (inputIdx < 0 || inputIdx >=inputWidth) ? 0 : input[inputIdx];
            
            output[i] += kernel[j] * inputCell;
            
        }
        
    }

}

int main() {
    int ouput[INPUT_WIDTH];
    int input[INPUT_WIDTH];
    int kernel[KERNEL_WIDTH] = {1, 1, 1};
    for(int i = 0; i < INPUT_WIDTH; i++) input[i] = i;
    conv1d(ouput, INPUT_WIDTH, input, INPUT_WIDTH, kernel, KERNEL_WIDTH);

    eot_sequence();
    return 0;

}