#define KERNEL_WIDTH 3
#define KERNEL_HEIGHT 3
#define INPUT_WIDTH 20
#define INPUT_HEIGHT 20

extern void eot_sequence();

void conv2d(int *output, const int outputWidth, const int outputHeight,
            int *input,  const int inputWidth,  const int inputHeight,
            int *kernel, const int kernelWidth, const int kernelHeight) {

    for(int y = 0; y < inputHeight; y++) {

        for(int x = 0; x < inputWidth; x++) {

            output[y * outputWidth + x] = 0;

            for(int ky = 0; ky < 3; ky++) {

                int inputY = ky + y - 1;

                for(int kx = 0; kx < 3; kx++) {

                    int inputX = kx + x - 1;

                    int inputCell = (inputX < 0 || inputX >= inputWidth ||
                                     inputY < 0 || inputY >= inputHeight)
                                      ? 0 : input[inputY * inputWidth + inputX];

                    output[y * outputWidth + x] += kernel[ky * kernelWidth + kx] * inputCell;

                }

            }

        }

    }

}

int main() {
    int ouput[INPUT_WIDTH * INPUT_HEIGHT];
    int input[INPUT_WIDTH * INPUT_HEIGHT];
    int kernel[KERNEL_WIDTH * KERNEL_HEIGHT] = {1, 1, 1,
                                                 1, 1, 1,
                                                 1, 1, 1};
    for(int i = 0; i < INPUT_WIDTH * INPUT_HEIGHT; i++) input[i] = i;
    conv2d(ouput, INPUT_WIDTH, INPUT_HEIGHT, input, INPUT_WIDTH, INPUT_HEIGHT, kernel, KERNEL_WIDTH, KERNEL_HEIGHT);

    eot_sequence();
    return 0;

}