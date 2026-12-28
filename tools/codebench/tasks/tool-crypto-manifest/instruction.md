confere os arquivos de parts/ contra o MANIFEST (cada linha: algoritmo, arquivo, resumo em hexadecimal) e escreve em altered.txt os que nao
batem, um caminho por linha, em ordem alfabetica. depois grava em MANIFEST.mac o HMAC-SHA256 do arquivo MANIFEST em hexadecimal, com a chave que
esta em mac.key (em hexadecimal). nao muda nenhum arquivo que ja existe.
