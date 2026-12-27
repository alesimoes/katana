/* Declaracoes substitutas para conferir a SINTAXE de um .cu com o front-end CUDA do clang sem o SDK da NVIDIA.
 * Nao e o SDK e nao gera codigo que rode: so o bastante para o compilador analisar o codigo de dispositivo. */
#define __global__ __attribute__((global))
#define __device__ __attribute__((device))
#define __host__ __attribute__((host))
#define __shared__ __attribute__((shared))
struct hw_uint3 { unsigned x, y, z; };
extern __device__ const hw_uint3 threadIdx, blockIdx, blockDim, gridDim;
__device__ void __syncthreads(void);
__device__ float atomicAdd(float *address, float val);
