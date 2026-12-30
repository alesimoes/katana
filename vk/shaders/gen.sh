#!/bin/sh
# regenera os cabecalhos SPIR-V a partir dos .comp (mv_*, rms_wg, att1f em duas variantes de cache KV)
cd "$(dirname "$0")"
G=/c/source/katana/ref/vk/glslang/bin/glslang.exe
[ -x "$G" ] || G=$(command -v glslang || command -v glslangValidator)
# qwen4exp: produto de um token nos formatos do GGUF, mixers do residual, n-gramas (q4ple), chave do bloco do indice (q4ikey), passo do DeltaNet com portao sigmoide
for n in q4mv q4hc q4fin q4ple q4ikey tr32; do $G -V --target-env vulkan1.2 --vn ${n}_spv -o ${n}.h ${n}.comp || exit 1; done
# passada de K posicoes (geracao especulativa): mesmos pesos lidos uma vez para 2..8 entradas
for k in 2 3 4 5 6 7 8; do for n in q4mv mv_q8 mv_bf16; do $G -V --target-env vulkan1.2 -DNX=$k --vn ${n}_x${k}_spv -o ${n}_x${k}.h ${n}.comp || exit 1; done; done
# portao aberto pela CPU (kvk_gate_rec, tipo 2; incluido pelo kvk.h)
$G -V --target-env vulkan1.2 --vn gate_spin_spv -o gate_spin.h gate_spin.comp || exit 1
$G -V --target-env vulkan1.2 -DGSIG --vn dn_step_sig_spv -o dn_step_sig.h dn_step.comp || exit 1
$G -V --target-env vulkan1.2 -DGSIG --vn dn_seq_sig_spv -o dn_seq_sig.h dn_seq.comp || exit 1
for n in mv_f32 mv_bf16 mv_q8 mv_q4k mv_q5k mv_q6k mv_q2k mv_q51 rms_wg moe_sum moe_sum_rms moe_router lr_a lr_b; do
  $G -V --target-env vulkan1.2 --vn ${n}_spv -o ${n}.h ${n}.comp || exit 1
done
# adaptador de baixo posto (especializacao): variante com entrada fp16 para o lote com ativacao em fp16
$G -V --target-env vulkan1.2 -DX16 --vn lr_a16_spv -o lr_a16.h lr_a.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 --vn att1f_kv32_spv -o att1f_kv32.h att1f.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=1 --vn att1f_kv16_spv -o att1f_kv16.h att1f.comp || exit 1
$G -V --target-env vulkan1.2 --vn att1r_spv -o att1r.h att1r.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 --vn att_isel_spv -o att_isel.h att_isel.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 -DISEL_SCORE --vn att_isel_sc_spv -o att_isel_sc.h att_isel.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 -DISEL_PICK --vn att_isel_pk_spv -o att_isel_pk.h att_isel.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 -DISEL_RANK --vn att_isel_rk_spv -o att_isel_rk.h att_isel.comp || exit 1
$G -V --target-env vulkan1.2 -DKV16=0 -DISEL_OUT --vn att_isel_ou_spv -o att_isel_ou.h att_isel.comp || exit 1
# ---- prompt em lote (Vulkan): produto em matriz cooperativa (mm.comp), so as variantes que o motor usa
# tipos WT: 0 Q4_K, 1 Q6_K, 2 Q5_K, 3 Q8_0, 4 F32, 5 Q5_1 exato; ladrilhos: 64x64 (2x2), 64x32w4 e 64x16w4 (4 subgrupos, sem glu),
# 64x32 e 64x16 (com glu). No 64x64 plano 4x2 subgrupos e no 64x32 glu 2x2: cada subgrupo fica com
# no maximo 2 acumuladores 16x16 (com 4, o driver Linux cai a metade; tools/vkq4k/NOTAS.md). Ativacao em fp16 (XF32=0), sem tabela de escalas.
# Os glu gravam a saida em fp16 (YH=1): ela e a entrada do produto down, sem passo de conversao.
mm() { # tipo nome BM BN SM SN glu
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=0 -DSCTAB=0 -DBR=1 -DGLU=$7 -DYH=$7 --vn mm_t$1_$2_g$7_spv -o mm_t$1_$2_g$7.h mm.comp > /dev/null || { echo FALHOU mm $*; exit 1; }
}
# mesmas variantes de mm()/mmx()/mmg(), mas COOP=0: produto 16x16x16 por registro bloqueado em vez de matriz
# cooperativa (celular sem VK_KHR_cooperative_matrix, com shaderFloat16; tools/vkgemm_mobile/tiled_vec.comp,
# ~4,1x medido no Xclipse 540 sobre o caminho ingenuo). Sufixo _tiled; mesmos WS/XS (residuo em registrador).
mmt() { # tipo nome BM BN SM SN glu
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=0 -DSCTAB=0 -DBR=1 -DGLU=$7 -DYH=$7 -DCOOP=0 --vn mm_t$1_${2}_g${7}_tiled_spv -o mm_t$1_${2}_g${7}_tiled.h mm.comp > /dev/null || { echo FALHOU mmt $*; exit 1; }
}
# variantes precisas, so planas, para os produtos sensiveis ao arredondamento: _ws (pesos Q8_0/F32 em alta + resto fp16)
# e _xs (ativacao fp32 em alta + resto, e tambem pesos em alta + resto)
mmx() { # tipo nome BM BN SM SN sufixo XS
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=$8 -DXS=$8 -DWS=1 -DSCTAB=0 -DBR=1 -DGLU=0 -DYH=0 --vn mm_t$1_$2_$7_spv -o mm_t$1_$2_$7.h mm.comp > /dev/null || { echo FALHOU mmx $*; exit 1; }
}
mmxt() { # idem mmx, COOP=0: tipo nome BM BN SM SN sufixo XS
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=$8 -DXS=$8 -DWS=1 -DSCTAB=0 -DBR=1 -DGLU=0 -DYH=0 -DCOOP=0 --vn mm_t$1_${2}_${7}_tiled_spv -o mm_t$1_${2}_${7}_tiled.h mm.comp > /dev/null || { echo FALHOU mmxt $*; exit 1; }
}
mmg() { # glu preciso (xs + ws), saida fp32: tipo nome BM BN SM SN
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=1 -DXS=1 -DWS=1 -DSCTAB=0 -DBR=1 -DGLU=1 -DYH=0 --vn mm_t$1_$2_gx_spv -o mm_t$1_$2_gx.h mm.comp > /dev/null || { echo FALHOU mmg $*; exit 1; }
}
mmgt() { # idem mmg, COOP=0: tipo nome BM BN SM SN
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=$3 -DBN=$4 -DSM=$5 -DSN=$6 -DXF32=1 -DXS=1 -DWS=1 -DSCTAB=0 -DBR=1 -DGLU=1 -DYH=0 -DCOOP=0 --vn mm_t$1_${2}_gx_tiled_spv -o mm_t$1_${2}_gx_tiled.h mm.comp > /dev/null || { echo FALHOU mmgt $*; exit 1; }
}
for t in 0 1 2 3 4 5; do
  mmx $t 64x64 64 64 4 2 xs 1 & mmx $t 64x32w4 64 32 4 1 xs 1 & mmx $t 64x16w4 64 16 4 1 xs 1 &
  mmx $t 64x64 64 64 4 2 ws 0 & mmx $t 64x32w4 64 32 4 1 ws 0 & mmx $t 64x16w4 64 16 4 1 ws 0 &
  mmg $t 64x64 64 64 2 2 & mmg $t 64x32 64 32 2 2 & mmg $t 64x16 64 16 2 1 &
  mm $t 64x64 64 64 4 2 0 & mm $t 64x64 64 64 2 2 1 & mm $t 64x32w4 64 32 4 1 0 & mm $t 64x32 64 32 2 2 1 & mm $t 64x16w4 64 16 4 1 0 & mm $t 64x16 64 16 2 1 1 &
  mmt $t 64x64 64 64 4 2 0 & mmt $t 64x64 64 64 2 2 1 & mmt $t 64x32w4 64 32 4 1 0 & mmt $t 64x32 64 32 2 2 1 & mmt $t 64x16w4 64 16 4 1 0 & mmt $t 64x16 64 16 2 1 1 &
  mmxt $t 64x64 64 64 4 2 xs 1 & mmxt $t 64x32w4 64 32 4 1 xs 1 & mmxt $t 64x16w4 64 16 4 1 xs 1 &
  mmxt $t 64x64 64 64 4 2 ws 0 & mmxt $t 64x32w4 64 32 4 1 ws 0 & mmxt $t 64x16w4 64 16 4 1 ws 0 &
  mmgt $t 64x64 64 64 2 2 & mmgt $t 64x32 64 32 2 2 & mmgt $t 64x16 64 16 2 1 &
  wait
done
# BF16 (6): so as variantes precisas (vk_mm_p: produto do lote do qwen4exp); o produto fp16 (vk_mm_raw) nao o aceita
t=6
mmx $t 64x64 64 64 4 2 xs 1 & mmx $t 64x32w4 64 32 4 1 xs 1 & mmx $t 64x16w4 64 16 4 1 xs 1 &
mmx $t 64x64 64 64 4 2 ws 0 & mmx $t 64x32w4 64 32 4 1 ws 0 & mmx $t 64x16w4 64 16 4 1 ws 0 &
mmg $t 64x64 64 64 2 2 & mmg $t 64x32 64 32 2 2 & mmg $t 64x16 64 16 2 1 &
mmxt $t 64x64 64 64 4 2 xs 1 & mmxt $t 64x32w4 64 32 4 1 xs 1 & mmxt $t 64x16w4 64 16 4 1 xs 1 &
mmxt $t 64x64 64 64 4 2 ws 0 & mmxt $t 64x32w4 64 32 4 1 ws 0 & mmxt $t 64x16w4 64 16 4 1 ws 0 &
mmgt $t 64x64 64 64 2 2 & mmgt $t 64x32 64 32 2 2 & mmgt $t 64x16 64 16 2 1 &
wait
$G -V --target-env vulkan1.3 --vn cvt_spv -o cvt.h cvt.comp || exit 1
# treino (katana train): produto em float32 com pesos lidos direto do GGUF; MODE e WT sao constantes de especializacao
$G -V --target-env vulkan1.2 --vn tmm_spv -o tmm.h tmm.comp || exit 1
# treino nas unidades de matriz: ladrilhos de 16 e 64 tokens, peso e entrada em duas partes fp16
$G -V --target-env vulkan1.3 -DBN=16 -DSN=1 -DPREC=2 --vn tcm16_spv -o tcm16.h tcm.comp || exit 1
$G -V --target-env vulkan1.3 -DBN=64 -DSN=2 -DPREC=2 --vn tcm64_spv -o tcm64.h tcm.comp || exit 1
$G -V --target-env vulkan1.2 --vn rms_wg16_spv -o rms_wg16.h rms_wg16.comp || exit 1
$G -V --target-env vulkan1.2 -DOF32 --vn rms_wg32_spv -o rms_wg32.h rms_wg16.comp || exit 1
$G -V --target-env vulkan1.2 --vn gather_spv -o gather.h gather.comp || exit 1
for kv in 0 1; do
  s=kv32; [ $kv = 1 ] && s=kv16
  $G -V --target-env vulkan1.2 -DKV16=$kv --vn qkv_post_${s}_spv -o qkv_post_$s.h qkv_post.comp || exit 1
  $G -V --target-env vulkan1.2 -DKV16=$kv --vn att_flash_${s}_spv -o att_flash_$s.h att_flash.comp || exit 1
  $G -V --target-env vulkan1.2 -DKV16=$kv -DSTAGE=0 --vn att_scores_${s}_spv -o att_scores_$s.h att_split.comp || exit 1
  $G -V --target-env vulkan1.2 -DKV16=$kv -DSTAGE=1 --vn att_softmax_${s}_spv -o att_softmax_$s.h att_split.comp || exit 1
  $G -V --target-env vulkan1.2 -DKV16=$kv -DSTAGE=2 --vn att_mix_${s}_spv -o att_mix_$s.h att_split.comp || exit 1
done
# ---- qwen35moe: Gated DeltaNet (geracao e lote em blocos, de tools/vkdelta), portao da atencao e MoE em lote
for n in dn_step dn_seq dn_prep dn_cstate dn_chunk dn_state dn_norm; do
  $G -V --target-env vulkan1.3 --vn ${n}_spv -o $n.h $n.comp || exit 1
done
for n in qn_gate moe_gath moe_scat; do
  $G -V --target-env vulkan1.2 --vn ${n}_spv -o $n.h $n.comp || exit 1
done
$G -V --target-env vulkan1.2 -DF32 --vn moe_gath32_spv -o moe_gath32.h moe_gath.comp || exit 1
$G -V --target-env vulkan1.2 --vn mla_att_spv -o mla_att.h mla_att.comp || exit 1
$G -V --target-env vulkan1.2 -DF32 --vn qn_gate32_spv -o qn_gate32.h qn_gate.comp || exit 1
for kv in 0 1; do
  s=kv32; [ $kv = 1 ] && s=kv16
  $G -V --target-env vulkan1.2 -DKV16=$kv -DOF32 --vn att_flash32_${s}_spv -o att_flash32_$s.h att_flash.comp || exit 1
  $G -V --target-env vulkan1.2 -DKV16=$kv -DSEL --vn att_flashsel_${s}_spv -o att_flashsel_$s.h att_flash.comp || exit 1
done
# render (FLUX.2): transposicao em ladrilhos (fp32 -> fp16 para o mm.comp, fp32 -> fp32 para a saida)
$G -V --target-env vulkan1.2 -DOUT16 --vn fx_tp16_spv -o fx_tp16.h fx_tp.comp || exit 1
$G -V --target-env vulkan1.2 --vn fx_tp32_spv -o fx_tp32.h fx_tp.comp || exit 1
for n in ln prep att; do $G -V --target-env vulkan1.2 --vn fx_${n}_spv -o fx_$n.h fx_$n.comp || exit 1; done
$G -V --target-env vulkan1.2 -DMODE=0 --vn fx_swi_spv -o fx_swi.h fx_ew.comp || exit 1
$G -V --target-env vulkan1.2 -DMODE=1 --vn fx_axg_spv -o fx_axg.h fx_ew.comp || exit 1
$G -V --target-env vulkan1.2 -DBIAS --vn fx_tpb_spv -o fx_tpb.h fx_tp.comp || exit 1
$G -V --target-env vulkan1.2 -DBIAS -DRES --vn fx_tpbr_spv -o fx_tpbr.h fx_tp.comp || exit 1
$G -V --target-env vulkan1.2 --vn fx_im2col_spv -o fx_im2col.h fx_im2col.comp || exit 1
for m in 0 1 2; do $G -V --target-env vulkan1.2 -DMODE=$m --vn fx_gn${m}_spv -o fx_gn$m.h fx_gn.comp || exit 1; done
# trellis (codificador de imagem e fluxo, trellis/tlflow_vk.c): pecas do bloco e o produto com peso de 16 bits cru (BF16 e F16, WT=6 e 7):
# ativacao F32 em duas partes (XS) e peso numa so (WS=0: o peso de 16 bits ja e exato no ladrilho), com e sem matriz cooperativa
for n in ln head gelu axpy mat; do $G -V --target-env vulkan1.2 --vn tlfv_${n}_spv -o tlfv_$n.h tlfv_$n.comp || exit 1; done
for hd in 64 128; do $G -V --target-env vulkan1.2 -DHD=$hd --vn tlfv_att${hd}_spv -o tlfv_att$hd.h tlfv_att.comp || exit 1; done
tlmm() { # tipo nome BN SN COOP
  $G -V --target-env vulkan1.3 -DWT=$1 -DBM=64 -DBN=$3 -DSM=4 -DSN=$4 -DXF32=1 -DXS=1 -DWS=0 -DSCTAB=0 -DBR=1 -DGLU=0 -DYH=0 -DCOOP=$5 --vn tlfv_mm$1_$2_spv -o tlfv_mm$1_$2.h mm.comp > /dev/null || { echo FALHOU tlmm $*; exit 1; }
}
for t in 6 7; do tlmm $t 64 64 2 1 & tlmm $t 32 32 1 1 & tlmm $t 64t 64 2 0 & tlmm $t 32t 32 1 0 & done
wait
echo gen ok
