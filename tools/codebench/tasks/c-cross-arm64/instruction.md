O `sumfile` desta pasta (C, `make`) soma os bytes de um arquivo e calcula um checksum. Aqui no meu PC funciona, mas preciso rodar ele num Linux arm64 (um Raspberry Pi 64 bits) e nem compila para lá. Faça funcionar:

1. `make CC=aarch64-linux-gnu-gcc OUT=build-arm64` deve gerar `build-arm64/sumfile`, um programa Linux arm64, e o `make` normal continua gerando `build/sumfile` para esta máquina. Um não pode reaproveitar os `.o` do outro.
2. O resultado tem que ser exatamente o mesmo nos dois, para qualquer arquivo.
3. No x86 a versão com SSE2 continua sendo usada; não troque tudo pela versão lenta.

O compilador e o `qemu-aarch64` já estão instalados (`qemu-aarch64 -L /usr/aarch64-linux-gnu build-arm64/sumfile ARQUIVO`). Teste os dois.
