#define KERNEL_WIDTH 3
#define IMG_WIDTH 20

extern void eot_sequence();

void conv_operation(int *output, const int outputWidth, 
                    int *img,    const int imgWidth, 
                    int *kernel, const int kernelWidth) {
    
    for(int i = 0; i < imgWidth; i++) {
        
        output[i] = 0;

        for(int j = 0; j < 3; j++) {
            
            int inputIdx = j + i - 1; 
            int input = (inputIdx < 0 || inputIdx >=imgWidth) ? 0 : img[inputIdx];
            
            output[i] += kernel[j] * input;
            
        }
        
    }

}

int main() {
    int ouput[IMG_WIDTH];
    int input[IMG_WIDTH];
    int kernel[KERNEL_WIDTH] = {1, 1, 1};
    for(int i = 0; i < IMG_WIDTH; i++) input[i] = i;
    conv_operation(ouput, IMG_WIDTH, input, IMG_WIDTH, kernel, KERNEL_WIDTH);

    eot_sequence();
    return 0;

}