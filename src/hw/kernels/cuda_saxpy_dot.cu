/* CUDA C++: saxpy (um elemento por thread) e produto interno com reducao por bloco em memoria compartilhada.
 * Para: GPUs NVIDIA. Compilar: nvcc -O2 cuda_saxpy_dot.cu (o SDK da NVIDIA e necessario para compilar; para rodar basta o driver).
 * Ideias: o kernel roda uma vez por thread; indice global = blockIdx * blockDim + threadIdx. Threads vizinhas leem
 * enderecos vizinhos (acesso coalescido). Na reducao, cada bloco soma seus produtos numa arvore em memoria __shared__
 * (rapida, por bloco) com __syncthreads() entre os niveis, e so a thread 0 escreve na memoria global (um atomicAdd por
 * bloco em vez de um por elemento).
 * Armadilhas: constantes float com sufixo f (1.0 sem f vira conta em double); bloco com numero de threads multiplo de 32
 * (o warp); o teste `i < n` e obrigatorio porque a grade e arredondada para cima; ramos diferentes dentro do mesmo warp
 * rodam um de cada vez.
 * Fonte: CUDA C++ Programming Guide, https://docs.nvidia.com/cuda/cuda-programming-guide ; CUDA C++ Best Practices Guide,
 * https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/
 * Conferido: NAO compilado com nvcc nem executado (esta maquina nao tem o SDK da NVIDIA e a placa nao foi usada). So a
 * sintaxe do codigo de dispositivo foi conferida pelo front-end CUDA do clang com declaracoes substitutas (tools/hwtest/run.sh). */
#define BLOCK 256      /* threads por bloco: multiplo de 32 e potencia de 2 (a arvore de reducao exige) */

__global__ void saxpy(int n, float a, const float *x, float *y) {
    const int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) y[i] = a * x[i] + y[i];
}

/* *out precisa comecar em 0; chamado com blockDim.x == BLOCK */
__global__ void dot_blocks(int n, const float *x, const float *y, float *out) {
    __shared__ float part[BLOCK];
    const int t = threadIdx.x, i = blockIdx.x * blockDim.x + t;
    part[t] = i < n ? x[i] * y[i] : 0.0f;
    __syncthreads();
    for (int s = blockDim.x / 2; s > 0; s >>= 1) {
        if (t < s) part[t] += part[t + s];
        __syncthreads();
    }
    if (t == 0) atomicAdd(out, part[0]);
}

#ifdef HW_HOST      /* lado do host (precisa do SDK): aloca na placa, copia, dispara, copia de volta */
#include <cuda_runtime.h>
float run_dot(const float *hx, const float *hy, int n) {
    float *x, *y, *out, r = 0.0f;
    cudaMalloc(&x, n * sizeof(float)); cudaMalloc(&y, n * sizeof(float)); cudaMalloc(&out, sizeof(float));
    cudaMemcpy(x, hx, n * sizeof(float), cudaMemcpyHostToDevice);
    cudaMemcpy(y, hy, n * sizeof(float), cudaMemcpyHostToDevice);
    cudaMemcpy(out, &r, sizeof(float), cudaMemcpyHostToDevice);
    dot_blocks<<<(n + BLOCK - 1) / BLOCK, BLOCK>>>(n, x, y, out);
    cudaMemcpy(&r, out, sizeof(float), cudaMemcpyDeviceToHost);      /* a copia espera o kernel terminar */
    cudaFree(x); cudaFree(y); cudaFree(out);
    return r;
}
#endif
