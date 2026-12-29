/* ---------- body/city_all.c: cidade real a partir do OpenStreetMap e de um relevo (docs/studio/city.md) ----------
 * Entra depois de body/world_all.c (cena, pecas, fachada, materiais, plantas, GLB) e de vision/png.c (inflate). Incluido por
 * src/modules/studio_city.c e pelo teste isolado tools/citytest/main.c. Prefixos ci_/Ci/CI_. Metros, Y para cima, leste = +X, norte = -Z.
 * Nada e baixado: os arquivos sao os que o usuario tem. O que o mapa diz vale sempre mais que as regras daqui, e a resposta conta o que foi suposto. */
#pragma GCC push_options
#pragma GCC optimize("no-fast-math", "fp-contract=off")
#ifdef __clang__
#pragma float_control(precise, on, push)
#pragma clang fp contract(off)
#endif
#include "city_map.c"        /* leitura do .osm (XML) e do .osm.pbf: nos, vias, relacoes, etiquetas */
#include "city_dem.c"        /* projecao em metros; relevo .hgt e GeoTIFF */
#include "city_poly.c"       /* poligonos: aneis, triangulos, distancias, retangulos */
#include "city_net.c"        /* ruas: largura, eixo, cota, pontes; aguas; areas */
#include "city_region.c"     /* o que muda de pais para pais, em tabela */
#include "city_style.c"      /* altura medida do alto; idade do bairro pelos sinais dos dados */
#include "city_ground.c"     /* relevo moldado e o chao recortado em pista, guia, calcada, caminho, agua */
#include "city_build.c"      /* construcoes no contorno: altura, janelas, fachada */
#include "city_roof.c"       /* telhados por tipo */
#include "city_text.c"       /* letras das placas */
#include "city_street.c"     /* pintura, postes, fios, placas, muros, portoes, arvores */
#include "city_lots.c"       /* construcoes supostas onde a rua do mapa esta vazia; comercio em pontos; destinos com nome */
#include "city_foot.c"       /* contornos de um segundo arquivo; cores de fotos */
#include "city_tree.c"       /* arvores com galhos e folhas, em arquivos proprios */
#include "city_make.c"       /* pedido, detalhe dentro do teto, conferencia, creditos */
#ifdef __clang__
#pragma float_control(pop)
#endif
#pragma GCC pop_options
