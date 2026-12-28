/* ---------- forensic/x86.c: desmontador x86 (16, 32 e 64 bits), sintaxe Intel ----------
 * bx_x86_one desmonta uma instrucao a partir de bytes: sem estado global, sem alocar, sem sair por longjmp. As instrucoes estao em
 * tabelas de texto "mnemonico operandos"; cada operando e uma letra de origem e uma de tamanho:
 *   E rm geral  G reg geral  M so memoria  Z registrador no opcode  I imediato  J desvio  O endereco absoluto  S C D segmento, controle, depuracao
 *   V reg vetorial  W rm vetorial  U rm so registrador  H vvvv (so VEX/EVEX)  h vvvv se o rm for registrador  L registrador no imediato
 *   P Q N mascaras MMX  K k (reg)  k k (rm)  B vvvv geral  T vvvv k
 *   tamanhos: b w d q bytes 1 2 4 8, v 16/32/64, z 16/32, y 32/64, x vetor inteiro, o xmm, Y ymm, i meio vetor, j quarto, l oitavo
 * '|' separa as formas sem prefixo, 66, F3 e F2. '!' antes do nome: nao tem forma VEX. Conferido contra um desmontador de referencia
 * (tools/forensictest/discheck.py). Fora: AMX, APX, 3DNow e XOP. */
typedef struct {
    const uint8_t *p; size_t n, i; uint64_t addr; int bits, bad;
    int rex, os, as, seg, rep, lock, vex, vvvv, L, W, pp, map, z, b, aaa, Rx, Vx, X4;      /* vex: 0 nao, 1 VEX, 2 EVEX */
    int rnd, hm, mod, reg, rm, seen; char mem[96]; uint64_t rip; int hasrip; int64_t d8n, d8at; int dim; uint64_t tgt; int hastgt;
    char *o; size_t c, k;
} BxX86;
static const char *const BXX_CC[16] = {"o","no","b","ae","e","ne","be","a","s","ns","p","np","l","ge","le","g"};
static const char *const BXX_G1[8] = {"add","or","adc","sbb","and","sub","xor","cmp"};
static const char *const BXX_G2[8] = {"rol","ror","rcl","rcr","shl","shr","shl","sar"};
static const char *const BXX_R64[8] = {"rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi"};
static const char *const BXX_R8L[8] = {"al","cl","dl","bl","ah","ch","dh","bh"};
static const char *const BXX_SEG[8] = {"es","cs","ss","ds","fs","gs","?","?"};

/* 0F xx, a partir de 0x10 as SIMD com variantes */
static const char *const BXX_0F[256] = {
[0x02]="lar Gv,Ew",[0x03]="lsl Gv,Ew",[0x05]="syscall",[0x06]="clts",[0x07]="sysret",[0x08]="invd",[0x09]="wbinvd||wbnoinvd|",[0x0B]="ud2",[0x0D]="#prefetch Mb",
[0x10]="movups Vx,Wx|movupd Vx,Wx|movss Vo,ho,Wd|movsd Vo,ho,Wq",[0x11]="movups Wx,Vx|movupd Wx,Vx|movss Wd,ho,Vo|movsd Wq,ho,Vo",[0x12]="#movlps Vo,Ho,Mq|movlpd Vo,Ho,Mq|movsldup Vx,Wx|movddup Vx,Wm",[0x13]="movlps Mq,Vo|movlpd Mq,Vo",
[0x14]="unpcklps Vx,Hx,Wx|unpcklpd Vx,Hx,Wx",[0x15]="unpckhps Vx,Hx,Wx|unpckhpd Vx,Hx,Wx",[0x16]="#movhps Vo,Ho,Mq|movhpd Vo,Ho,Mq|movshdup Vx,Wx",[0x17]="movhps Mq,Vo|movhpd Mq,Vo",
[0x18]="#pfgroup Mb",[0x1E]="#endbr Ev",[0x1F]="nop Ev",[0x19]="nop Ev",[0x1A]="nop Ev",[0x1B]="nop Ev",[0x1C]="nop Ev",[0x1D]="nop Ev",[0x20]="!mov Rq,Cq",[0x21]="!mov Rq,Dq",[0x22]="!mov Cq,Rq",[0x23]="!mov Dq,Rq",
[0x28]="movaps Vx,Wx|movapd Vx,Wx",[0x29]="movaps Wx,Vx|movapd Wx,Vx",[0x2A]="!cvtpi2ps Vo,Qq|!cvtpi2pd Vo,Qq|cvtsi2ss Vo,Ho,Ey|cvtsi2sd Vo,Ho,Ey",[0x2B]="movntps Mx,Vx|movntpd Mx,Vx",[0x2C]="!cvttps2pi Pq,Wq|!cvttpd2pi Pq,Wo|cvttss2si Gy,Wd|cvttsd2si Gy,Wq",[0x2D]="!cvtps2pi Pq,Wq|!cvtpd2pi Pq,Wo|cvtss2si Gy,Wd|cvtsd2si Gy,Wq",[0x2E]="ucomiss Vo,Wd|ucomisd Vo,Wq",[0x2F]="comiss Vo,Wd|comisd Vo,Wq",
[0x30]="wrmsr",[0x31]="rdtsc",[0x32]="rdmsr",[0x33]="rdpmc",[0x34]="sysenter",[0x35]="sysexit",[0x37]="getsec",
[0x50]="movmskps Gd,Ux|movmskpd Gd,Ux",[0x51]="sqrtps Vx,Wx|sqrtpd Vx,Wx|sqrtss Vo,Ho,Wd|sqrtsd Vo,Ho,Wq",[0x52]="rsqrtps Vx,Wx||rsqrtss Vo,Ho,Wd",[0x53]="rcpps Vx,Wx||rcpss Vo,Ho,Wd",[0x54]="andps Vx,Hx,Wx|andpd Vx,Hx,Wx",[0x55]="andnps Vx,Hx,Wx|andnpd Vx,Hx,Wx",[0x56]="orps Vx,Hx,Wx|orpd Vx,Hx,Wx",[0x57]="xorps Vx,Hx,Wx|xorpd Vx,Hx,Wx",
[0x58]="addps Vx,Hx,Wx|addpd Vx,Hx,Wx|addss Vo,Ho,Wd|addsd Vo,Ho,Wq",[0x59]="mulps Vx,Hx,Wx|mulpd Vx,Hx,Wx|mulss Vo,Ho,Wd|mulsd Vo,Ho,Wq",[0x5A]="cvtps2pd Vx,Wi|cvtpd2ps Vi,Wx|cvtss2sd Vo,Ho,Wd|cvtsd2ss Vo,Ho,Wq",[0x5B]="cvtdq2ps Vx,Wx|cvtps2dq Vx,Wx|cvttps2dq Vx,Wx",[0x5C]="subps Vx,Hx,Wx|subpd Vx,Hx,Wx|subss Vo,Ho,Wd|subsd Vo,Ho,Wq",[0x5D]="minps Vx,Hx,Wx|minpd Vx,Hx,Wx|minss Vo,Ho,Wd|minsd Vo,Ho,Wq",[0x5E]="divps Vx,Hx,Wx|divpd Vx,Hx,Wx|divss Vo,Ho,Wd|divsd Vo,Ho,Wq",[0x5F]="maxps Vx,Hx,Wx|maxpd Vx,Hx,Wx|maxss Vo,Ho,Wd|maxsd Vo,Ho,Wq",
[0x60]="punpcklbw Pq,Qd|punpcklbw Vx,Hx,Wx",[0x61]="punpcklwd Pq,Qd|punpcklwd Vx,Hx,Wx",[0x62]="punpckldq Pq,Qd|punpckldq Vx,Hx,Wx",[0x63]="packsswb Pq,Qq|packsswb Vx,Hx,Wx",[0x64]="pcmpgtb Pq,Qq|pcmpgtb Vx,Hx,Wx",[0x65]="pcmpgtw Pq,Qq|pcmpgtw Vx,Hx,Wx",[0x66]="pcmpgtd Pq,Qq|pcmpgtd Vx,Hx,Wx",[0x67]="packuswb Pq,Qq|packuswb Vx,Hx,Wx",[0x68]="punpckhbw Pq,Qq|punpckhbw Vx,Hx,Wx",[0x69]="punpckhwd Pq,Qq|punpckhwd Vx,Hx,Wx",[0x6A]="punpckhdq Pq,Qq|punpckhdq Vx,Hx,Wx",[0x6B]="packssdw Pq,Qq|packssdw Vx,Hx,Wx",[0x6C]="|punpcklqdq Vx,Hx,Wx",[0x6D]="|punpckhqdq Vx,Hx,Wx",[0x6E]="mov% Pq,Ey|mov% Vo,Ey",[0x6F]="movq Pq,Qq|movdqa Vx,Wx|movdqu Vx,Wx",
[0x70]="pshufw Pq,Qq,Ib|pshufd Vx,Wx,Ib|pshufhw Vx,Wx,Ib|pshuflw Vx,Wx,Ib",[0x74]="pcmpeqb Pq,Qq|pcmpeqb Vx,Hx,Wx",[0x75]="pcmpeqw Pq,Qq|pcmpeqw Vx,Hx,Wx",[0x76]="pcmpeqd Pq,Qq|pcmpeqd Vx,Hx,Wx",[0x77]="emms",[0x78]="!vmread Eq,Gq",[0x79]="!vmwrite Gq,Eq",[0x7C]="|haddpd Vx,Hx,Wx||haddps Vx,Hx,Wx",[0x7D]="|hsubpd Vx,Hx,Wx||hsubps Vx,Hx,Wx",[0x7E]="mov% Ey,Pq|mov% Ey,Vo|movq Vo,Wq",[0x7F]="movq Qq,Pq|movdqa Wx,Vx|movdqu Wx,Vx",
[0xA0]="push fs",[0xA1]="pop fs",[0xA2]="cpuid",[0xA3]="bt Ev,Gv",[0xA4]="shld Ev,Gv,Ib",[0xA5]="shld Ev,Gv,cl",[0xA8]="push gs",[0xA9]="pop gs",[0xAA]="rsm",[0xAB]="bts Ev,Gv",[0xAC]="shrd Ev,Gv,Ib",[0xAD]="shrd Ev,Gv,cl",[0xAF]="imul Gv,Ev",
[0xB0]="cmpxchg Eb,Gb",[0xB1]="cmpxchg Ev,Gv",[0xB2]="lss Gv,Mp",[0xB3]="btr Ev,Gv",[0xB4]="lfs Gv,Mp",[0xB5]="lgs Gv,Mp",[0xB6]="movzx Gv,Eb",[0xB7]="movzx Gv,Ew",[0xB8]="||popcnt Gv,Ev|",[0xB9]="ud1 Gv,Ev",[0xBA]="#bt Ev,Ib",[0xBB]="btc Ev,Gv",[0xBC]="bsf Gv,Ev|bsf Gv,Ev|tzcnt Gv,Ev|bsf Gv,Ev",[0xBD]="bsr Gv,Ev|bsr Gv,Ev|lzcnt Gv,Ev|bsr Gv,Ev",[0xBE]="movsx Gv,Eb",[0xBF]="movsx Gv,Ew",
[0xC0]="xadd Eb,Gb",[0xC1]="xadd Ev,Gv",[0xC2]="cmp@ps Vx,Hx,Wx,Ib|cmp@pd Vx,Hx,Wx,Ib|cmp@ss Vo,Ho,Wd,Ib|cmp@sd Vo,Ho,Wq,Ib",[0xC3]="movnti My,Gy",[0xC4]="pinsrw Pq,Ew,Ib|pinsrw Vo,Ho,Ew,Ib",[0xC5]="pextrw Gd,Nq,Ib|pextrw Gd,Uo,Ib",[0xC6]="shufps Vx,Hx,Wx,Ib|shufpd Vx,Hx,Wx,Ib",
[0xD0]="|addsubpd Vx,Hx,Wx||addsubps Vx,Hx,Wx",[0xD1]="psrlw Pq,Qq|psrlw Vx,Hx,Wo",[0xD2]="psrld Pq,Qq|psrld Vx,Hx,Wo",[0xD3]="psrlq Pq,Qq|psrlq Vx,Hx,Wo",[0xD4]="paddq Pq,Qq|paddq Vx,Hx,Wx",[0xD5]="pmullw Pq,Qq|pmullw Vx,Hx,Wx",[0xD6]="|movq Wq,Vo|!movq2dq Vo,Nq|!movdq2q Pq,Uo",[0xD7]="pmovmskb Gd,Nq|pmovmskb Gd,Ux",[0xD8]="psubusb Pq,Qq|psubusb Vx,Hx,Wx",[0xD9]="psubusw Pq,Qq|psubusw Vx,Hx,Wx",[0xDA]="pminub Pq,Qq|pminub Vx,Hx,Wx",[0xDB]="pand Pq,Qq|pand Vx,Hx,Wx",[0xDC]="paddusb Pq,Qq|paddusb Vx,Hx,Wx",[0xDD]="paddusw Pq,Qq|paddusw Vx,Hx,Wx",[0xDE]="pmaxub Pq,Qq|pmaxub Vx,Hx,Wx",[0xDF]="pandn Pq,Qq|pandn Vx,Hx,Wx",
[0xE0]="pavgb Pq,Qq|pavgb Vx,Hx,Wx",[0xE1]="psraw Pq,Qq|psraw Vx,Hx,Wo",[0xE2]="psrad Pq,Qq|psrad Vx,Hx,Wo",[0xE3]="pavgw Pq,Qq|pavgw Vx,Hx,Wx",[0xE4]="pmulhuw Pq,Qq|pmulhuw Vx,Hx,Wx",[0xE5]="pmulhw Pq,Qq|pmulhw Vx,Hx,Wx",[0xE6]="|cvttpd2dq Vi,Wx|cvtdq2pd Vx,Wi|cvtpd2dq Vi,Wx",[0xE7]="movntq Mq,Pq|movntdq Mx,Vx",[0xE8]="psubsb Pq,Qq|psubsb Vx,Hx,Wx",[0xE9]="psubsw Pq,Qq|psubsw Vx,Hx,Wx",[0xEA]="pminsw Pq,Qq|pminsw Vx,Hx,Wx",[0xEB]="por Pq,Qq|por Vx,Hx,Wx",[0xEC]="paddsb Pq,Qq|paddsb Vx,Hx,Wx",[0xED]="paddsw Pq,Qq|paddsw Vx,Hx,Wx",[0xEE]="pmaxsw Pq,Qq|pmaxsw Vx,Hx,Wx",[0xEF]="pxor Pq,Qq|pxor Vx,Hx,Wx",
[0xF0]="|||lddqu Vx,Mx",[0xF1]="psllw Pq,Qq|psllw Vx,Hx,Wo",[0xF2]="pslld Pq,Qq|pslld Vx,Hx,Wo",[0xF3]="psllq Pq,Qq|psllq Vx,Hx,Wo",[0xF4]="pmuludq Pq,Qq|pmuludq Vx,Hx,Wx",[0xF5]="pmaddwd Pq,Qq|pmaddwd Vx,Hx,Wx",[0xF6]="psadbw Pq,Qq|psadbw Vx,Hx,Wx",[0xF7]="maskmovq Pq,Nq|maskmovdqu Vo,Uo",[0xF8]="psubb Pq,Qq|psubb Vx,Hx,Wx",[0xF9]="psubw Pq,Qq|psubw Vx,Hx,Wx",[0xFA]="psubd Pq,Qq|psubd Vx,Hx,Wx",[0xFB]="psubq Pq,Qq|psubq Vx,Hx,Wx",[0xFC]="paddb Pq,Qq|paddb Vx,Hx,Wx",[0xFD]="paddw Pq,Qq|paddw Vx,Hx,Wx",[0xFE]="paddd Pq,Qq|paddd Vx,Hx,Wx",[0xFF]="ud0 Gv,Ev",
};
static const char *const BXX_38[256] = {
[0x00]="pshufb Pq,Qq|pshufb Vx,Hx,Wx",[0x01]="phaddw Pq,Qq|phaddw Vx,Hx,Wx",[0x02]="phaddd Pq,Qq|phaddd Vx,Hx,Wx",[0x03]="phaddsw Pq,Qq|phaddsw Vx,Hx,Wx",[0x04]="pmaddubsw Pq,Qq|pmaddubsw Vx,Hx,Wx",[0x05]="phsubw Pq,Qq|phsubw Vx,Hx,Wx",[0x06]="phsubd Pq,Qq|phsubd Vx,Hx,Wx",[0x07]="phsubsw Pq,Qq|phsubsw Vx,Hx,Wx",[0x08]="psignb Pq,Qq|psignb Vx,Hx,Wx",[0x09]="psignw Pq,Qq|psignw Vx,Hx,Wx",[0x0A]="psignd Pq,Qq|psignd Vx,Hx,Wx",[0x0B]="pmulhrsw Pq,Qq|pmulhrsw Vx,Hx,Wx",
[0x10]="|!pblendvb Vo,Wo,xmm0",[0x14]="|!blendvps Vo,Wo,xmm0",[0x15]="|!blendvpd Vo,Wo,xmm0",[0x17]="|ptest Vx,Wx",[0x1C]="pabsb Pq,Qq|pabsb Vx,Wx",[0x1D]="pabsw Pq,Qq|pabsw Vx,Wx",[0x1E]="pabsd Pq,Qq|pabsd Vx,Wx",
[0x20]="|pmovsxbw Vx,Wi",[0x21]="|pmovsxbd Vx,Wj",[0x22]="|pmovsxbq Vx,Wl",[0x23]="|pmovsxwd Vx,Wi",[0x24]="|pmovsxwq Vx,Wj",[0x25]="|pmovsxdq Vx,Wi",[0x28]="|pmuldq Vx,Hx,Wx",[0x29]="|pcmpeqq Vx,Hx,Wx",[0x2A]="|movntdqa Vx,Mx",[0x2B]="|packusdw Vx,Hx,Wx",
[0x30]="|pmovzxbw Vx,Wi",[0x31]="|pmovzxbd Vx,Wj",[0x32]="|pmovzxbq Vx,Wl",[0x33]="|pmovzxwd Vx,Wi",[0x34]="|pmovzxwq Vx,Wj",[0x35]="|pmovzxdq Vx,Wi",[0x37]="|pcmpgtq Vx,Hx,Wx",[0x38]="|pminsb Vx,Hx,Wx",[0x39]="|pminsd Vx,Hx,Wx",[0x3A]="|pminuw Vx,Hx,Wx",[0x3B]="|pminud Vx,Hx,Wx",[0x3C]="|pmaxsb Vx,Hx,Wx",[0x3D]="|pmaxsd Vx,Hx,Wx",[0x3E]="|pmaxuw Vx,Hx,Wx",[0x3F]="|pmaxud Vx,Hx,Wx",[0x40]="|pmulld Vx,Hx,Wx",[0x41]="|phminposuw Vo,Wo",
[0x80]="|!invept Gq,Mo",[0x81]="|!invvpid Gq,Mo",[0x82]="|!invpcid Gq,Mo",[0xC8]="!sha1nexte Vo,Wo",[0xC9]="!sha1msg1 Vo,Wo",[0xCA]="!sha1msg2 Vo,Wo",[0xCB]="!sha256rnds2 Vo,Wo,xmm0",[0xCC]="!sha256msg1 Vo,Wo",[0xCD]="!sha256msg2 Vo,Wo",[0xCF]="|gf2p8mulb Vx,Hx,Wx",
[0xDB]="|aesimc Vo,Wo",[0xDC]="|aesenc Vx,Hx,Wx",[0xDD]="|aesenclast Vx,Hx,Wx",[0xDE]="|aesdec Vx,Hx,Wx",[0xDF]="|aesdeclast Vx,Hx,Wx",[0xF0]="!movbe Gv,Mv|!movbe Gv,Mv||!crc32 Gy,Eb",[0xF1]="!movbe Mv,Gv|!movbe Mv,Gv||!crc32 Gy,Ev",[0xF5]="|!wrussd My,Gy",[0xF6]="!wrssd My,Gy|!adcx Gy,Ey|!adox Gy,Ey",[0xF8]="|!movdir64b Gq,Mz",[0xF9]="!movdiri My,Gy",
};
static const char *const BXX_3A[256] = {
[0x08]="|roundps Vx,Wx,Ib",[0x09]="|roundpd Vx,Wx,Ib",[0x0A]="|roundss Vo,Ho,Wd,Ib",[0x0B]="|roundsd Vo,Ho,Wq,Ib",[0x0C]="|blendps Vx,Hx,Wx,Ib",[0x0D]="|blendpd Vx,Hx,Wx,Ib",[0x0E]="|pblendw Vx,Hx,Wx,Ib",[0x0F]="palignr Pq,Qq,Ib|palignr Vx,Hx,Wx,Ib",[0x14]="|pextrb Eb,Vo,Ib",[0x15]="|pextrw Ew,Vo,Ib",[0x16]="|pextr% Ey,Vo,Ib",[0x17]="|extractps Ed,Vo,Ib",[0x20]="|pinsrb Vo,Ho,Eb,Ib",[0x21]="|insertps Vo,Ho,Wd,Ib",[0x22]="|pinsr% Vo,Ho,Ey,Ib",
[0x40]="|dpps Vx,Hx,Wx,Ib",[0x41]="|dppd Vo,Ho,Wo,Ib",[0x42]="|mpsadbw Vx,Hx,Wx,Ib",[0x44]="|pclmul@qdq Vx,Hx,Wx,Ib",[0x60]="|pcmpestrm Vo,Wo,Ib",[0x61]="|pcmpestri Vo,Wo,Ib",[0x62]="|pcmpistrm Vo,Wo,Ib",[0x63]="|pcmpistri Vo,Wo,Ib",[0xCC]="!sha1rnds4 Vo,Wo,Ib",[0xCE]="|gf2p8affineqb Vx,Hx,Wx,Ib",[0xCF]="|gf2p8affineinvqb Vx,Hx,Wx,Ib",[0xDF]="|aeskeygenassist Vo,Wo,Ib",
};
/* so VEX (ou VEX e EVEX): mapa, prefixo, opcode, W (2 qualquer), L (2 qualquer) */
typedef struct { uint8_t m, pp, op, w, l; const char *s; } XV;
static const XV BXX_VEX[] = {
{1,0,0x41,0,1,"kandw Kx,Tx,kr"},{1,0,0x41,1,1,"kandq Kx,Tx,kr"},{1,1,0x41,0,1,"kandb Kx,Tx,kr"},{1,1,0x41,1,1,"kandd Kx,Tx,kr"},{1,0,0x42,0,1,"kandnw Kx,Tx,kr"},{1,0,0x42,1,1,"kandnq Kx,Tx,kr"},{1,1,0x42,0,1,"kandnb Kx,Tx,kr"},{1,1,0x42,1,1,"kandnd Kx,Tx,kr"},{1,0,0x45,0,1,"korw Kx,Tx,kr"},{1,0,0x45,1,1,"korq Kx,Tx,kr"},{1,1,0x45,0,1,"korb Kx,Tx,kr"},{1,1,0x45,1,1,"kord Kx,Tx,kr"},{1,0,0x46,0,1,"kxnorw Kx,Tx,kr"},{1,0,0x46,1,1,"kxnorq Kx,Tx,kr"},{1,1,0x46,0,1,"kxnorb Kx,Tx,kr"},{1,1,0x46,1,1,"kxnord Kx,Tx,kr"},{1,0,0x47,0,1,"kxorw Kx,Tx,kr"},{1,0,0x47,1,1,"kxorq Kx,Tx,kr"},{1,1,0x47,0,1,"kxorb Kx,Tx,kr"},{1,1,0x47,1,1,"kxord Kx,Tx,kr"},{1,0,0x4A,0,1,"kaddw Kx,Tx,kr"},{1,0,0x4A,1,1,"kaddq Kx,Tx,kr"},{1,1,0x4A,0,1,"kaddb Kx,Tx,kr"},{1,1,0x4A,1,1,"kaddd Kx,Tx,kr"},{1,0,0x4B,0,1,"kunpckwd Kx,Tx,kr"},{1,0,0x4B,1,1,"kunpckdq Kx,Tx,kr"},{1,1,0x4B,0,1,"kunpckbw Kx,Tx,kr"},
{1,0,0x44,0,0,"knotw Kx,kr"},{1,0,0x44,1,0,"knotq Kx,kr"},{1,1,0x44,0,0,"knotb Kx,kr"},{1,1,0x44,1,0,"knotd Kx,kr"},{1,0,0x90,0,0,"kmovw Kx,kw"},{1,0,0x90,1,0,"kmovq Kx,kq"},{1,1,0x90,0,0,"kmovb Kx,kb"},{1,1,0x90,1,0,"kmovd Kx,kd"},{1,0,0x91,0,0,"kmovw Mw,Kx"},{1,0,0x91,1,0,"kmovq Mq,Kx"},{1,1,0x91,0,0,"kmovb Mb,Kx"},{1,1,0x91,1,0,"kmovd Md,Kx"},{1,0,0x92,0,0,"kmovw Kx,Rd"},{1,1,0x92,0,0,"kmovb Kx,Rd"},{1,3,0x92,0,0,"kmovd Kx,Rd"},{1,3,0x92,1,0,"kmovq Kx,Rq"},{1,0,0x93,0,0,"kmovw Gd,kr"},{1,1,0x93,0,0,"kmovb Gd,kr"},{1,3,0x93,0,0,"kmovd Gd,kr"},{1,3,0x93,1,0,"kmovq Gq,kr"},{1,0,0x98,0,0,"kortestw Kx,kr"},{1,0,0x98,1,0,"kortestq Kx,kr"},{1,1,0x98,0,0,"kortestb Kx,kr"},{1,1,0x98,1,0,"kortestd Kx,kr"},{1,0,0x99,0,0,"ktestw Kx,kr"},{1,0,0x99,1,0,"ktestq Kx,kr"},{1,1,0x99,0,0,"ktestb Kx,kr"},{1,1,0x99,1,0,"ktestd Kx,kr"},
{3,1,0x30,0,0,"kshiftrb Kx,kr,Ib"},{3,1,0x30,1,0,"kshiftrw Kx,kr,Ib"},{3,1,0x31,0,0,"kshiftrd Kx,kr,Ib"},{3,1,0x31,1,0,"kshiftrq Kx,kr,Ib"},{3,1,0x32,0,0,"kshiftlb Kx,kr,Ib"},{3,1,0x32,1,0,"kshiftlw Kx,kr,Ib"},{3,1,0x33,0,0,"kshiftld Kx,kr,Ib"},{3,1,0x33,1,0,"kshiftlq Kx,kr,Ib"},{1,0,0x77,2,0,"vzeroupper"},{1,0,0x77,2,1,"vzeroall"},
{2,1,0x0C,0,2,"vpermilps Vx,Hx,Wx"},{2,1,0x0D,2,2,"vpermilpd Vx,Hx,Wx"},{2,1,0x0E,0,2,"vtestps Vx,Wx"},{2,1,0x0F,0,2,"vtestpd Vx,Wx"},{2,1,0x13,0,2,"vcvtph2ps Vx,Wi"},{2,1,0x16,0,1,"vpermps Vx,Hx,Wx"},{2,1,0x18,0,2,"vbroadcastss Vx,Wd"},{2,1,0x19,0,1,"vbroadcastsd Vx,Wq"},{2,1,0x1A,0,1,"vbroadcastf128 Vx,Mo"},{2,1,0x2C,0,2,"vmaskmovps Vx,Hx,Mx"},{2,1,0x2D,0,2,"vmaskmovpd Vx,Hx,Mx"},{2,1,0x2E,0,2,"vmaskmovps Mx,Hx,Vx"},{2,1,0x2F,0,2,"vmaskmovpd Mx,Hx,Vx"},{2,1,0x36,0,1,"vpermd Vx,Hx,Wx"},{2,1,0x45,0,2,"vpsrlvd Vx,Hx,Wx"},{2,1,0x45,1,2,"vpsrlvq Vx,Hx,Wx"},{2,1,0x46,0,2,"vpsravd Vx,Hx,Wx"},{2,1,0x47,0,2,"vpsllvd Vx,Hx,Wx"},{2,1,0x47,1,2,"vpsllvq Vx,Hx,Wx"},
{2,0,0x50,0,2,"vpdpbuud Vx,Hx,Wx"},{2,1,0x50,0,2,"{vex} vpdpbusd Vx,Hx,Wx"},{2,2,0x50,0,2,"vpdpbsud Vx,Hx,Wx"},{2,3,0x50,0,2,"vpdpbssd Vx,Hx,Wx"},{2,0,0x51,0,2,"vpdpbuuds Vx,Hx,Wx"},{2,1,0x51,0,2,"{vex} vpdpbusds Vx,Hx,Wx"},{2,2,0x51,0,2,"vpdpbsuds Vx,Hx,Wx"},{2,3,0x51,0,2,"vpdpbssds Vx,Hx,Wx"},{2,1,0x52,0,2,"{vex} vpdpwssd Vx,Hx,Wx"},{2,1,0x53,0,2,"{vex} vpdpwssds Vx,Hx,Wx"},{2,1,0x58,0,2,"vpbroadcastd Vx,Wd"},{2,1,0x59,0,2,"vpbroadcastq Vx,Wq"},{2,1,0x5A,0,1,"vbroadcasti128 Vx,Mo"},{2,1,0x78,0,2,"vpbroadcastb Vx,Wb"},{2,1,0x79,0,2,"vpbroadcastw Vx,Ww"},{2,1,0x8C,0,2,"vpmaskmovd Vx,Hx,Mx"},{2,1,0x8C,1,2,"vpmaskmovq Vx,Hx,Mx"},{2,1,0x8E,0,2,"vpmaskmovd Mx,Hx,Vx"},{2,1,0x8E,1,2,"vpmaskmovq Mx,Hx,Vx"},
{2,1,0x90,0,2,"vpgatherdd Vx,Xx,Hx"},{2,1,0x90,1,2,"vpgatherdq Vx,Xi,Hx"},{2,1,0x91,0,2,"vpgatherqd Vi,Xx,Hi"},{2,1,0x91,1,2,"vpgatherqq Vx,Xx,Hx"},{2,1,0x92,0,2,"vgatherdps Vx,Xx,Hx"},{2,1,0x92,1,2,"vgatherdpd Vx,Xi,Hx"},{2,1,0x93,0,2,"vgatherqps Vi,Xx,Hi"},{2,1,0x93,1,2,"vgatherqpd Vx,Xx,Hx"},{2,1,0xB4,1,2,"{vex} vpmadd52luq Vx,Hx,Wx"},{2,1,0xB5,1,2,"{vex} vpmadd52huq Vx,Hx,Wx"},
{2,0,0xF2,2,0,"andn Gy,By,Ey"},{2,0,0xF5,2,0,"bzhi Gy,Ey,By"},{2,2,0xF5,2,0,"pext Gy,By,Ey"},{2,3,0xF5,2,0,"pdep Gy,By,Ey"},{2,3,0xF6,2,0,"mulx Gy,By,Ey"},{2,0,0xF7,2,0,"bextr Gy,Ey,By"},{2,1,0xF7,2,0,"shlx Gy,Ey,By"},{2,2,0xF7,2,0,"sarx Gy,Ey,By"},{2,3,0xF7,2,0,"shrx Gy,Ey,By"},{3,3,0xF0,2,0,"rorx Gy,Ey,Ib"},
{3,1,0x00,1,1,"vpermq Vx,Wx,Ib"},{3,1,0x01,1,1,"vpermpd Vx,Wx,Ib"},{3,1,0x02,0,2,"vpblendd Vx,Hx,Wx,Ib"},{3,1,0x04,0,2,"vpermilps Vx,Wx,Ib"},{3,1,0x05,2,2,"vpermilpd Vx,Wx,Ib"},{3,1,0x06,0,1,"vperm2f128 Vx,Hx,Wx,Ib"},{3,1,0x18,0,1,"vinsertf128 Vx,Hx,Wo,Ib"},{3,1,0x19,0,1,"vextractf128 Wo,Vx,Ib"},{3,1,0x1D,0,2,"vcvtps2ph Wi,Vx,Ib"},{3,1,0x38,0,1,"vinserti128 Vx,Hx,Wo,Ib"},{3,1,0x39,0,1,"vextracti128 Wo,Vx,Ib"},{3,1,0x46,0,1,"vperm2i128 Vx,Hx,Wx,Ib"},{3,1,0x4A,0,2,"vblendvps Vx,Hx,Wx,Lx"},{3,1,0x4B,0,2,"vblendvpd Vx,Hx,Wx,Lx"},{3,1,0x4C,0,2,"vpblendvb Vx,Hx,Wx,Lx"},
{0,0,0,0,0,NULL}};
/* EVEX que mudam de nome ou nao existem em VEX: mapa, prefixo, opcode, W, L (3 = qualquer) */
static const XV BXX_EVEX[] = {
{1,1,0x6F,0,3,"vmovdqa32 Vx,Wx"},{1,1,0x6F,1,3,"vmovdqa64 Vx,Wx"},{1,2,0x6F,0,3,"vmovdqu32 Vx,Wx"},{1,2,0x6F,1,3,"vmovdqu64 Vx,Wx"},{1,3,0x6F,0,3,"vmovdqu8 Vx,Wx"},{1,3,0x6F,1,3,"vmovdqu16 Vx,Wx"},{1,1,0x7F,0,3,"vmovdqa32 Wx,Vx"},{1,1,0x7F,1,3,"vmovdqa64 Wx,Vx"},{1,2,0x7F,0,3,"vmovdqu32 Wx,Vx"},{1,2,0x7F,1,3,"vmovdqu64 Wx,Vx"},{1,3,0x7F,0,3,"vmovdqu8 Wx,Vx"},{1,3,0x7F,1,3,"vmovdqu16 Wx,Vx"},
{1,1,0xDB,0,3,"vpandd Vx,Hx,Wx"},{1,1,0xDB,1,3,"vpandq Vx,Hx,Wx"},{1,1,0xDF,0,3,"vpandnd Vx,Hx,Wx"},{1,1,0xDF,1,3,"vpandnq Vx,Hx,Wx"},{1,1,0xEB,0,3,"vpord Vx,Hx,Wx"},{1,1,0xEB,1,3,"vporq Vx,Hx,Wx"},{1,1,0xEF,0,3,"vpxord Vx,Hx,Wx"},{1,1,0xEF,1,3,"vpxorq Vx,Hx,Wx"},{1,1,0xE2,1,3,"vpsraq Vx,Hx,Wo"},{1,1,0xE2,0,3,"vpsrad Vx,Hx,Wo"},
{1,1,0x64,2,3,"vpcmpgtb Kx,Hx,Wx"},{1,1,0x65,2,3,"vpcmpgtw Kx,Hx,Wx"},{1,1,0x66,0,3,"vpcmpgtd Kx,Hx,Wx"},{1,1,0x74,2,3,"vpcmpeqb Kx,Hx,Wx"},{1,1,0x75,2,3,"vpcmpeqw Kx,Hx,Wx"},{1,1,0x76,0,3,"vpcmpeqd Kx,Hx,Wx"},{2,1,0x29,1,3,"vpcmpeqq Kx,Hx,Wx"},{2,1,0x37,1,3,"vpcmpgtq Kx,Hx,Wx"},{1,0,0xC2,0,3,"vcmp@ps Kx,Hx,Wx,Ib"},{1,1,0xC2,1,3,"vcmp@pd Kx,Hx,Wx,Ib"},{1,2,0xC2,0,3,"vcmp@ss Kx,Ho,Wd,Ib"},{1,3,0xC2,1,3,"vcmp@sd Kx,Ho,Wq,Ib"},
{1,0,0x78,0,3,"vcvttps2udq Vx,Wx"},{1,0,0x78,1,3,"vcvttpd2udq Vi,Wx"},{1,1,0x78,0,3,"vcvttps2uqq Vx,Wi"},{1,1,0x78,1,3,"vcvttpd2uqq Vx,Wx"},{1,2,0x78,2,3,"vcvttss2usi Gy,Wd"},{1,3,0x78,2,3,"vcvttsd2usi Gy,Wq"},{1,0,0x79,0,3,"vcvtps2udq Vx,Wx"},{1,0,0x79,1,3,"vcvtpd2udq Vi,Wx"},{1,1,0x79,0,3,"vcvtps2uqq Vx,Wi"},{1,1,0x79,1,3,"vcvtpd2uqq Vx,Wx"},{1,2,0x79,2,3,"vcvtss2usi Gy,Wd"},{1,3,0x79,2,3,"vcvtsd2usi Gy,Wq"},{1,1,0x7A,0,3,"vcvttps2qq Vx,Wi"},{1,1,0x7A,1,3,"vcvttpd2qq Vx,Wx"},{1,2,0x7A,0,3,"vcvtudq2pd Vx,Wi"},{1,2,0x7A,1,3,"vcvtuqq2pd Vx,Wx"},{1,3,0x7A,0,3,"vcvtudq2ps Vx,Wx"},{1,3,0x7A,1,3,"vcvtuqq2ps Vi,Wx"},{1,1,0x7B,0,3,"vcvtps2qq Vx,Wi"},{1,1,0x7B,1,3,"vcvtpd2qq Vx,Wx"},{1,2,0x7B,2,3,"vcvtusi2ss Vo,Ho,Ey"},{1,3,0x7B,2,3,"vcvtusi2sd Vo,Ho,Ey"},{1,0,0x5B,1,3,"vcvtqq2ps Vi,Wx"},{1,2,0xE6,1,3,"vcvtqq2pd Vx,Wx"},
{2,1,0x0C,0,3,"vpermilps Vx,Hx,Wx"},{2,1,0x0D,1,3,"vpermilpd Vx,Hx,Wx"},{2,1,0x10,1,3,"vpsrlvw Vx,Hx,Wx"},{2,1,0x11,1,3,"vpsravw Vx,Hx,Wx"},{2,1,0x12,1,3,"vpsllvw Vx,Hx,Wx"},{2,1,0x13,0,3,"vcvtph2ps Vx,Wi"},{2,1,0x14,0,3,"vprorvd Vx,Hx,Wx"},{2,1,0x14,1,3,"vprorvq Vx,Hx,Wx"},{2,1,0x15,0,3,"vprolvd Vx,Hx,Wx"},{2,1,0x15,1,3,"vprolvq Vx,Hx,Wx"},{2,1,0x16,0,3,"vpermps Vx,Hx,Wx"},{2,1,0x16,1,3,"vpermpd Vx,Hx,Wx"},{2,1,0x18,0,3,"vbroadcastss Vx,Wd"},{2,1,0x19,0,3,"vbroadcastf32x2 Vx,Wq"},{2,1,0x19,1,3,"vbroadcastsd Vx,Wq"},{2,1,0x1A,0,3,"vbroadcastf32x4 Vx,Mo"},{2,1,0x1A,1,3,"vbroadcastf64x2 Vx,Mo"},{2,1,0x1B,0,3,"vbroadcastf32x8 Vx,MY"},{2,1,0x1B,1,3,"vbroadcastf64x4 Vx,MY"},{2,1,0x1F,1,3,"vpabsq Vx,Wx"},
{2,2,0x10,0,3,"vpmovuswb Wi,Vx"},{2,2,0x11,0,3,"vpmovusdb Wj,Vx"},{2,2,0x12,0,3,"vpmovusqb Wl,Vx"},{2,2,0x13,0,3,"vpmovusdw Wi,Vx"},{2,2,0x14,0,3,"vpmovusqw Wj,Vx"},{2,2,0x15,0,3,"vpmovusqd Wi,Vx"},{2,2,0x20,0,3,"vpmovswb Wi,Vx"},{2,2,0x21,0,3,"vpmovsdb Wj,Vx"},{2,2,0x22,0,3,"vpmovsqb Wl,Vx"},{2,2,0x23,0,3,"vpmovsdw Wi,Vx"},{2,2,0x24,0,3,"vpmovsqw Wj,Vx"},{2,2,0x25,0,3,"vpmovsqd Wi,Vx"},{2,2,0x30,0,3,"vpmovwb Wi,Vx"},{2,2,0x31,0,3,"vpmovdb Wj,Vx"},{2,2,0x32,0,3,"vpmovqb Wl,Vx"},{2,2,0x33,0,3,"vpmovdw Wi,Vx"},{2,2,0x34,0,3,"vpmovqw Wj,Vx"},{2,2,0x35,0,3,"vpmovqd Wi,Vx"},
{2,1,0x26,0,3,"vptestmb Kx,Hx,Wx"},{2,1,0x26,1,3,"vptestmw Kx,Hx,Wx"},{2,2,0x26,0,3,"vptestnmb Kx,Hx,Wx"},{2,2,0x26,1,3,"vptestnmw Kx,Hx,Wx"},{2,1,0x27,0,3,"vptestmd Kx,Hx,Wx"},{2,1,0x27,1,3,"vptestmq Kx,Hx,Wx"},{2,2,0x27,0,3,"vptestnmd Kx,Hx,Wx"},{2,2,0x27,1,3,"vptestnmq Kx,Hx,Wx"},{2,2,0x28,0,3,"vpmovm2b Vx,kr"},{2,2,0x28,1,3,"vpmovm2w Vx,kr"},{2,2,0x29,0,3,"vpmovb2m Kx,Ux"},{2,2,0x29,1,3,"vpmovw2m Kx,Ux"},{2,2,0x38,0,3,"vpmovm2d Vx,kr"},{2,2,0x38,1,3,"vpmovm2q Vx,kr"},{2,2,0x39,0,3,"vpmovd2m Kx,Ux"},{2,2,0x39,1,3,"vpmovq2m Kx,Ux"},{2,2,0x2A,1,3,"vpbroadcastmb2q Vx,kr"},{2,2,0x3A,0,3,"vpbroadcastmw2d Vx,kr"},
{2,1,0x2C,0,3,"vscalefps Vx,Hx,Wx"},{2,1,0x2C,1,3,"vscalefpd Vx,Hx,Wx"},{2,1,0x2D,0,3,"vscalefss Vo,Ho,Wd"},{2,1,0x2D,1,3,"vscalefsd Vo,Ho,Wq"},{2,1,0x36,0,3,"vpermd Vx,Hx,Wx"},{2,1,0x36,1,3,"vpermq Vx,Hx,Wx"},{2,1,0x39,1,3,"vpminsq Vx,Hx,Wx"},{2,1,0x3B,1,3,"vpminuq Vx,Hx,Wx"},{2,1,0x3D,1,3,"vpmaxsq Vx,Hx,Wx"},{2,1,0x3F,1,3,"vpmaxuq Vx,Hx,Wx"},{2,1,0x40,1,3,"vpmullq Vx,Hx,Wx"},{2,1,0x42,0,3,"vgetexpps Vx,Wx"},{2,1,0x42,1,3,"vgetexppd Vx,Wx"},{2,1,0x43,0,3,"vgetexpss Vo,Ho,Wd"},{2,1,0x43,1,3,"vgetexpsd Vo,Ho,Wq"},{2,1,0x44,0,3,"vplzcntd Vx,Wx"},{2,1,0x44,1,3,"vplzcntq Vx,Wx"},{2,1,0x46,1,3,"vpsravq Vx,Hx,Wx"},{2,1,0x4C,0,3,"vrcp14ps Vx,Wx"},{2,1,0x4C,1,3,"vrcp14pd Vx,Wx"},{2,1,0x4D,0,3,"vrcp14ss Vo,Ho,Wd"},{2,1,0x4D,1,3,"vrcp14sd Vo,Ho,Wq"},{2,1,0x4E,0,3,"vrsqrt14ps Vx,Wx"},{2,1,0x4E,1,3,"vrsqrt14pd Vx,Wx"},{2,1,0x4F,0,3,"vrsqrt14ss Vo,Ho,Wd"},{2,1,0x4F,1,3,"vrsqrt14sd Vo,Ho,Wq"},
{2,1,0x50,0,3,"vpdpbusd Vx,Hx,Wx"},{2,1,0x51,0,3,"vpdpbusds Vx,Hx,Wx"},{2,1,0x52,0,3,"vpdpwssd Vx,Hx,Wx"},{2,1,0x53,0,3,"vpdpwssds Vx,Hx,Wx"},{2,2,0x52,0,3,"vdpbf16ps Vx,Hx,Wx"},{2,2,0x72,0,3,"vcvtneps2bf16 Vi,Wx"},{2,3,0x72,0,3,"vcvtne2ps2bf16 Vx,Hx,Wx"},{2,1,0x54,0,3,"vpopcntb Vx,Wx"},{2,1,0x54,1,3,"vpopcntw Vx,Wx"},{2,1,0x55,0,3,"vpopcntd Vx,Wx"},{2,1,0x55,1,3,"vpopcntq Vx,Wx"},{2,1,0x59,0,3,"vbroadcasti32x2 Vx,Wq"},{2,1,0x59,1,3,"vpbroadcastq Vx,Wq"},{2,1,0x5A,0,3,"vbroadcasti32x4 Vx,Mo"},{2,1,0x5A,1,3,"vbroadcasti64x2 Vx,Mo"},{2,1,0x5B,0,3,"vbroadcasti32x8 Vx,MY"},{2,1,0x5B,1,3,"vbroadcasti64x4 Vx,MY"},
{2,1,0x62,0,3,"vpexpandb Vx,Wx*b"},{2,1,0x62,1,3,"vpexpandw Vx,Wx*w"},{2,1,0x63,0,3,"vpcompressb Wx*b,Vx"},{2,1,0x63,1,3,"vpcompressw Wx*w,Vx"},{2,1,0x64,0,3,"vpblendmd Vx,Hx,Wx"},{2,1,0x64,1,3,"vpblendmq Vx,Hx,Wx"},{2,1,0x65,0,3,"vblendmps Vx,Hx,Wx"},{2,1,0x65,1,3,"vblendmpd Vx,Hx,Wx"},{2,1,0x66,0,3,"vpblendmb Vx,Hx,Wx"},{2,1,0x66,1,3,"vpblendmw Vx,Hx,Wx"},{2,1,0x70,1,3,"vpshldvw Vx,Hx,Wx"},{2,1,0x71,0,3,"vpshldvd Vx,Hx,Wx"},{2,1,0x71,1,3,"vpshldvq Vx,Hx,Wx"},{2,1,0x72,1,3,"vpshrdvw Vx,Hx,Wx"},{2,1,0x73,0,3,"vpshrdvd Vx,Hx,Wx"},{2,1,0x73,1,3,"vpshrdvq Vx,Hx,Wx"},{2,1,0x75,0,3,"vpermi2b Vx,Hx,Wx"},{2,1,0x75,1,3,"vpermi2w Vx,Hx,Wx"},{2,1,0x76,0,3,"vpermi2d Vx,Hx,Wx"},{2,1,0x76,1,3,"vpermi2q Vx,Hx,Wx"},{2,1,0x77,0,3,"vpermi2ps Vx,Hx,Wx"},{2,1,0x77,1,3,"vpermi2pd Vx,Hx,Wx"},{2,1,0x7A,0,3,"vpbroadcastb Vx,Rd"},{2,1,0x7B,0,3,"vpbroadcastw Vx,Rd"},{2,1,0x7C,0,3,"vpbroadcastd Vx,Rd"},{2,1,0x7C,1,3,"vpbroadcastq Vx,Rq"},{2,1,0x7D,0,3,"vpermt2b Vx,Hx,Wx"},{2,1,0x7D,1,3,"vpermt2w Vx,Hx,Wx"},{2,1,0x7E,0,3,"vpermt2d Vx,Hx,Wx"},{2,1,0x7E,1,3,"vpermt2q Vx,Hx,Wx"},{2,1,0x7F,0,3,"vpermt2ps Vx,Hx,Wx"},{2,1,0x7F,1,3,"vpermt2pd Vx,Hx,Wx"},{2,1,0x83,1,3,"vpmultishiftqb Vx,Hx,Wx"},
{2,1,0x88,0,3,"vexpandps Vx,Wx*d"},{2,1,0x88,1,3,"vexpandpd Vx,Wx*q"},{2,1,0x89,0,3,"vpexpandd Vx,Wx*d"},{2,1,0x89,1,3,"vpexpandq Vx,Wx*q"},{2,1,0x8A,0,3,"vcompressps Wx*d,Vx"},{2,1,0x8A,1,3,"vcompresspd Wx*q,Vx"},{2,1,0x8B,0,3,"vpcompressd Wx*d,Vx"},{2,1,0x8B,1,3,"vpcompressq Wx*q,Vx"},{2,1,0x8D,0,3,"vpermb Vx,Hx,Wx"},{2,1,0x8D,1,3,"vpermw Vx,Hx,Wx"},{2,1,0x8F,0,3,"vpshufbitqmb Kx,Hx,Wx"},{2,1,0x90,0,3,"vpgatherdd Vx,Xx"},{2,1,0x90,1,3,"vpgatherdq Vx,Xi"},{2,1,0x91,0,3,"vpgatherqd Vi,Xx"},{2,1,0x91,1,3,"vpgatherqq Vx,Xx"},{2,1,0x92,0,3,"vgatherdps Vx,Xx"},{2,1,0x92,1,3,"vgatherdpd Vx,Xi"},{2,1,0x93,0,3,"vgatherqps Vi,Xx"},{2,1,0x93,1,3,"vgatherqpd Vx,Xx"},{2,1,0xA0,0,3,"vpscatterdd Xx,Vx"},{2,1,0xA0,1,3,"vpscatterdq Xi,Vx"},{2,1,0xA1,0,3,"vpscatterqd Xx,Vi"},{2,1,0xA1,1,3,"vpscatterqq Xx,Vx"},{2,1,0xA2,0,3,"vscatterdps Xx,Vx"},{2,1,0xA2,1,3,"vscatterdpd Xi,Vx"},{2,1,0xA3,0,3,"vscatterqps Xx,Vi"},{2,1,0xA3,1,3,"vscatterqpd Xx,Vx"},{2,1,0xB4,1,3,"vpmadd52luq Vx,Hx,Wx"},{2,1,0xB5,1,3,"vpmadd52huq Vx,Hx,Wx"},{2,1,0xC4,0,3,"vpconflictd Vx,Wx"},{2,1,0xC4,1,3,"vpconflictq Vx,Wx"},
{3,1,0x00,1,3,"vpermq Vx,Wx,Ib"},{3,1,0x01,1,3,"vpermpd Vx,Wx,Ib"},{3,1,0x03,0,3,"valignd Vx,Hx,Wx,Ib"},{3,1,0x03,1,3,"valignq Vx,Hx,Wx,Ib"},{3,1,0x04,0,3,"vpermilps Vx,Wx,Ib"},{3,1,0x05,1,3,"vpermilpd Vx,Wx,Ib"},{3,1,0x08,0,3,"vrndscaleps Vx,Wx,Ib"},{3,1,0x09,1,3,"vrndscalepd Vx,Wx,Ib"},{3,1,0x0A,0,3,"vrndscaless Vo,Ho,Wd,Ib"},{3,1,0x0B,1,3,"vrndscalesd Vo,Ho,Wq,Ib"},{3,1,0x18,0,3,"vinsertf32x4 Vx,Hx,Wo,Ib"},{3,1,0x18,1,3,"vinsertf64x2 Vx,Hx,Wo,Ib"},{3,1,0x19,0,3,"vextractf32x4 Wo,Vx,Ib"},{3,1,0x19,1,3,"vextractf64x2 Wo,Vx,Ib"},{3,1,0x1A,0,3,"vinsertf32x8 Vx,Hx,WY,Ib"},{3,1,0x1A,1,3,"vinsertf64x4 Vx,Hx,WY,Ib"},{3,1,0x1B,0,3,"vextractf32x8 WY,Vx,Ib"},{3,1,0x1B,1,3,"vextractf64x4 WY,Vx,Ib"},{3,1,0x1D,0,3,"vcvtps2ph Wi,Vx,Ib"},{3,1,0x1E,0,3,"vpcmp@ud Kx,Hx,Wx,Ib"},{3,1,0x1E,1,3,"vpcmp@uq Kx,Hx,Wx,Ib"},{3,1,0x1F,0,3,"vpcmp@d Kx,Hx,Wx,Ib"},{3,1,0x1F,1,3,"vpcmp@q Kx,Hx,Wx,Ib"},{3,1,0x3E,0,3,"vpcmp@ub Kx,Hx,Wx,Ib"},{3,1,0x3E,1,3,"vpcmp@uw Kx,Hx,Wx,Ib"},{3,1,0x3F,0,3,"vpcmp@b Kx,Hx,Wx,Ib"},{3,1,0x3F,1,3,"vpcmp@w Kx,Hx,Wx,Ib"},{3,1,0x23,0,3,"vshuff32x4 Vx,Hx,Wx,Ib"},{3,1,0x23,1,3,"vshuff64x2 Vx,Hx,Wx,Ib"},{3,1,0x43,0,3,"vshufi32x4 Vx,Hx,Wx,Ib"},{3,1,0x43,1,3,"vshufi64x2 Vx,Hx,Wx,Ib"},{3,1,0x25,0,3,"vpternlogd Vx,Hx,Wx,Ib"},{3,1,0x25,1,3,"vpternlogq Vx,Hx,Wx,Ib"},{3,1,0x26,0,3,"vgetmantps Vx,Wx,Ib"},{3,1,0x26,1,3,"vgetmantpd Vx,Wx,Ib"},{3,1,0x27,0,3,"vgetmantss Vo,Ho,Wd,Ib"},{3,1,0x27,1,3,"vgetmantsd Vo,Ho,Wq,Ib"},{3,1,0x38,0,3,"vinserti32x4 Vx,Hx,Wo,Ib"},{3,1,0x38,1,3,"vinserti64x2 Vx,Hx,Wo,Ib"},{3,1,0x39,0,3,"vextracti32x4 Wo,Vx,Ib"},{3,1,0x39,1,3,"vextracti64x2 Wo,Vx,Ib"},{3,1,0x3A,0,3,"vinserti32x8 Vx,Hx,WY,Ib"},{3,1,0x3A,1,3,"vinserti64x4 Vx,Hx,WY,Ib"},{3,1,0x3B,0,3,"vextracti32x8 WY,Vx,Ib"},{3,1,0x3B,1,3,"vextracti64x4 WY,Vx,Ib"},{3,1,0x42,0,3,"vdbpsadbw Vx,Hx,Wx,Ib"},{3,1,0x50,0,3,"vrangeps Vx,Hx,Wx,Ib"},{3,1,0x50,1,3,"vrangepd Vx,Hx,Wx,Ib"},{3,1,0x51,0,3,"vrangess Vo,Ho,Wd,Ib"},{3,1,0x51,1,3,"vrangesd Vo,Ho,Wq,Ib"},{3,1,0x54,0,3,"vfixupimmps Vx,Hx,Wx,Ib"},{3,1,0x54,1,3,"vfixupimmpd Vx,Hx,Wx,Ib"},{3,1,0x55,0,3,"vfixupimmss Vo,Ho,Wd,Ib"},{3,1,0x55,1,3,"vfixupimmsd Vo,Ho,Wq,Ib"},{3,1,0x56,0,3,"vreduceps Vx,Wx,Ib"},{3,1,0x56,1,3,"vreducepd Vx,Wx,Ib"},{3,1,0x57,0,3,"vreducess Vo,Ho,Wd,Ib"},{3,1,0x57,1,3,"vreducesd Vo,Ho,Wq,Ib"},{3,1,0x66,0,3,"vfpclassps Kx,Wx,Ib"},{3,1,0x66,1,3,"vfpclasspd Kx,Wx,Ib"},{3,1,0x67,0,3,"vfpclassss Kx,Wd,Ib"},{3,1,0x67,1,3,"vfpclasssd Kx,Wq,Ib"},{3,1,0x70,1,3,"vpshldw Vx,Hx,Wx,Ib"},{3,1,0x71,0,3,"vpshldd Vx,Hx,Wx,Ib"},{3,1,0x71,1,3,"vpshldq Vx,Hx,Wx,Ib"},{3,1,0x72,1,3,"vpshrdw Vx,Hx,Wx,Ib"},{3,1,0x73,0,3,"vpshrdd Vx,Hx,Wx,Ib"},{3,1,0x73,1,3,"vpshrdq Vx,Hx,Wx,Ib"},
{0,0,0,0,0,NULL}};

static void bxx_c(BxX86 *x, const char *s) { while (*s && x->k + 1 < x->c) x->o[x->k++] = *s++; x->o[x->k] = 0; }
static void bxx_f(BxX86 *x, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void bxx_f(BxX86 *x, const char *fmt, ...) { char t[160]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap); bxx_c(x, t); }
static unsigned bxx_b(BxX86 *x) { if (x->i >= x->n || x->i >= 15) { x->bad = 2; return 0; } return x->p[x->i++]; }
static uint64_t bxx_imm(BxX86 *x, int w) { uint64_t v = 0; for (int i = 0; i < w; i++) v |= (uint64_t)bxx_b(x) << (8 * i); return v; }
static int64_t bxx_sx(uint64_t v, int w) { const int s = 64 - 8 * w; return s <= 0 ? (int64_t)v : (int64_t)(v << s) >> s; }
static void bxx_reg(BxX86 *x, int r, int w) {
    char t[12]; r &= 15; if (r >= 8) snprintf(t, sizeof t, "r%d%s", r, w == 1 ? "b" : w == 2 ? "w" : w == 4 ? "d" : ""); else if (w == 8) snprintf(t, sizeof t, "%s", BXX_R64[r]); else if (w == 4) snprintf(t, sizeof t, "e%s", BXX_R64[r] + 1); else if (w == 2) snprintf(t, sizeof t, "%s", BXX_R64[r] + 1);
    else if (x->rex || x->vex) { static const char *const l[8] = {"al","cl","dl","bl","spl","bpl","sil","dil"}; snprintf(t, sizeof t, "%s", l[r]); } else snprintf(t, sizeof t, "%s", BXX_R8L[r]);
    bxx_c(x, t);
}
static int bxx_opw(const BxX86 *x) { return x->W ? 8 : (x->os ? 1 : 0) != (x->bits == 16) ? 2 : 4; }
static int bxx_adw(const BxX86 *x) { return x->bits == 64 ? (x->as ? 4 : 8) : (x->bits == 32) != (x->as != 0) ? 4 : 2; }
static void bxx_disp(char *o, size_t c, int64_t d, int first) { if (first) snprintf(o, c, "0x%llx", (unsigned long long)d); else if (d < 0) snprintf(o, c, "-0x%llx", (unsigned long long)(0 - (uint64_t)d)); else snprintf(o, c, "+0x%llx", (unsigned long long)d); }
/* le ModRM, SIB e deslocamento; o texto do endereco fica em x->mem com a marca do deslocamento de 8 bits ja multiplicada (EVEX) */
static void bxx_modrm(BxX86 *x, int d8n, char vidx) {
    if (x->hm) return;
    x->hm = 1; const unsigned m = bxx_b(x); x->mod = (int)(m >> 6); x->reg = (int)(m >> 3 & 7) | (x->rex & 4 ? 8 : 0); x->rm = (int)(m & 7); if (x->mod == 3) { x->rm |= x->rex & 1 ? 8 : 0; return; }
    const int aw = bxx_adw(x); char b[100] = ""; const char *sg = x->seg >= 0 ? BXX_SEG[x->seg] : NULL; size_t k = 0;
    if (aw == 2) { static const char *const r16[8] = {"bx+si","bx+di","bp+si","bp+di","si","di","bp","bx"}; int64_t d = 0; char ds[24] = ""; if (x->mod == 0 && x->rm == 6) { d = (int64_t)bxx_imm(x, 2); snprintf(x->mem, sizeof x->mem, "%s:0x%llx", sg ? sg : "ds", (unsigned long long)d); return; } if (x->mod == 1) d = bxx_sx(bxx_imm(x, 1), 1); if (x->mod == 2) d = bxx_sx(bxx_imm(x, 2), 2); if (x->mod) bxx_disp(ds, sizeof ds, d, 0); snprintf(x->mem, sizeof x->mem, "%s%s[%s%s]", sg ? sg : "", sg ? ":" : "", r16[x->rm], ds); return; }
    int base = x->rm, idx = -1, sc = 0, nob = 0, sib = 0; if (base == 4) { const unsigned s = bxx_b(x); sib = 1; sc = (int)(s >> 6); idx = (int)(s >> 3 & 7) | (x->rex & 2 ? 8 : 0); if (vidx) idx |= x->Vx << 4; else if (idx == 4) idx = -1; base = (int)(s & 7); if (base == 5 && !x->mod) nob = 1; }
    int rip = 0; if (!sib && x->mod == 0 && x->rm == 5) { nob = 1; rip = x->bits == 64; } const int fb = base | (x->rex & 1 ? 8 : 0); int64_t d = 0; int hd = 0; if (x->mod == 1) { d = bxx_sx(bxx_imm(x, 1), 1) * d8n; hd = 1; } else if (x->mod == 2 || nob) { d = bxx_sx(bxx_imm(x, 4), 4); hd = 1; }
    const char *pf = aw == 8 ? "r" : "e"; if (sg && (x->bits != 64 || x->seg >= 4)) k += (size_t)snprintf(b + k, sizeof b - k, "%s:", sg);
    if (rip) { char ds[24]; bxx_disp(ds, sizeof ds, d, 0); snprintf(x->mem, sizeof x->mem, "%s[%sip%s]", b, pf, ds); x->hasrip = 1; x->rip = (uint64_t)d; return; }
    if (nob && idx < 0) { if (!(sg && k)) k = (size_t)snprintf(b, sizeof b, "ds:"); snprintf(x->mem, sizeof x->mem, "%s0x%llx", b, (unsigned long long)(aw == 4 ? (uint32_t)d : (uint64_t)d)); return; }
    char rb[12] = "", ri[16] = ""; BxX86 t = *x; if (!nob) { t.o = rb; t.c = sizeof rb; t.k = 0; bxx_reg(&t, fb, aw); } if (idx >= 0) { if (vidx) snprintf(ri, sizeof ri, "%s%d", vidx == 'o' ? "xmm" : vidx == 'y' ? "ymm" : "zmm", idx); else { t.o = ri; t.c = sizeof ri; t.k = 0; bxx_reg(&t, idx, aw); } }
    char ds[24] = ""; if (hd) bxx_disp(ds, sizeof ds, d, 0); if (idx >= 0) snprintf(x->mem, sizeof x->mem, "%s[%s%s%s*%d%s]", b, rb, nob ? "" : "+", ri, 1 << sc, ds); else if (sib && !nob && (base != 4) && !vidx) snprintf(x->mem, sizeof x->mem, "%s[%s+%s*%d%s]", b, rb, aw == 8 ? "riz" : "eiz", 1 << sc, ds); else if (sib && sc && !nob) snprintf(x->mem, sizeof x->mem, "%s[%s+%s*%d%s]", b, rb, aw == 8 ? "riz" : "eiz", 1 << sc, ds); else snprintf(x->mem, sizeof x->mem, "%s[%s%s]", b, rb, ds);
}
static const char *bxx_ptr(int w) { switch (w) { case 1: return "BYTE PTR "; case 2: return "WORD PTR "; case 4: return "DWORD PTR "; case 6: return "FWORD PTR "; case 8: return "QWORD PTR "; case 10: return "TBYTE PTR "; case 16: return "XMMWORD PTR "; case 32: return "YMMWORD PTR "; case 64: return "ZMMWORD PTR "; default: return ""; } }
/* bytes de memoria de um operando pelo tamanho da tabela */
static int bxx_sz(const BxX86 *x, char c) { const int vl = x->vex ? 16 << x->L : 16; switch (c) { case 'b': return 1; case 'w': return 2; case 'd': return 4; case 'q': return 8; case 'v': return bxx_opw(x); case 'z': { const int w = bxx_opw(x); return w == 8 ? 4 : w; } case 'y': return x->W && x->bits == 64 ? 8 : 4; case 'x': return vl; case 'o': return 16; case 'Y': return 32; case 'i': return vl / 2; case 'j': return vl / 4; case 'l': return vl / 8; case 'm': return vl == 16 ? 8 : vl; case 't': return 10; case 'f': return x->bits == 64 ? (x->os ? 2 : 8) : bxx_opw(x); case 'p': { const int w = bxx_opw(x); return w == 2 ? 4 : w == 8 ? 10 : 6; } default: return 0; } }
static void bxx_vreg(BxX86 *x, int r, int bytes) { bxx_f(x, "%s%d", bytes > 32 ? "zmm" : bytes > 16 ? "ymm" : "xmm", r & (x->vex == 2 ? 31 : 15)); }
static void bxx_mask(BxX86 *x) { if (x->vex == 2) { if (x->aaa) bxx_f(x, "{k%d}", x->aaa); if (x->z) bxx_c(x, "{z}"); } }
static int bxx_usesmodrm(const char *s) { for (; *s; s++) if (strchr("EGMRVWUPQNKkSCDX", *s) && (s[1] && strchr("bwdqvzyxoYijlmprf0t", s[1]))) return 1; return 0; }
static const char *const BXX_CMP[32] = {"eq","lt","le","unord","neq","nlt","nle","ord","eq_uq","nge","ngt","false","neq_oq","ge","gt","true","eq_os","lt_oq","le_oq","unord_s","neq_us","nlt_uq","nle_uq","ord_s","eq_us","nge_uq","ngt_uq","false_os","neq_os","ge_oq","gt_oq","true_us"};
static const char *const BXX_ICMP[8] = {"eq","lt","le","","neq","nlt","nle",""};
/* escreve "mnemonico operandos" a partir da linha da tabela */
static void bxx_emit(BxX86 *x, const char *s, const char *pre) {
    if (*s == '!') s++;
    char mn[64]; size_t m = 0; const char *ops = s; if (!strncmp(s, "{vex} ", 6)) { bxx_c(x, "{vex} "); s += 6; ops = s; } while (*ops && *ops != ' ') { if (m + 1 < sizeof mn) mn[m++] = *ops; ops++; } mn[m] = 0; if (*ops) ops++; if (strchr(mn, '%')) { char *q = strchr(mn, '%'); *q = x->W && x->bits == 64 ? 'q' : 'd'; }
    int d8 = 1; char vi = 0; if (x->vex == 2) for (const char *q = ops; *q; q++) if (q[1] && strchr("WMEXkQ", *q) && (q == ops || q[-1] == ',')) { const int esz = x->W ? 8 : 4; d8 = *q == 'X' ? esz : bxx_sz(x, q[1]); if (q[2] == '*') d8 = bxx_sz(x, q[3]); if (x->b && *q == 'W' && (q[1] == 'x' || q[1] == 'i')) d8 = q[1] == 'i' ? 4 : esz; }
    for (const char *q = ops; *q; q++) if (*q == 'X' && (q == ops || q[-1] == ',') && x->vex) { int w = bxx_sz(x, q[1]); if (q[1] == 'i' && w < 16) w = 16; vi = w > 32 ? 'z' : w > 16 ? 'y' : 'o'; }
    if (bxx_usesmodrm(ops)) bxx_modrm(x, d8, vi);
    if (x->bad) return;
    /* comparacoes: o predicado do imediato entra no nome */
    char *at = strchr(mn, '@'); int noimm = 0; size_t isave = x->i; if (at) { const unsigned ib = bxx_b(x); char t[60]; const char *pn = NULL; if (!strncmp(mn, "pclmul", 6)) { pn = ib == 0 ? "lqlq" : ib == 1 ? "hqlq" : ib == 0x10 ? "lqhq" : ib == 0x11 ? "hqhq" : NULL; } else if (!strncmp(mn, "vpcmp", 5)) pn = ib < 8 && BXX_ICMP[ib][0] ? BXX_ICMP[ib] : NULL; else pn = ib < (x->vex ? 32u : 8u) ? BXX_CMP[ib] : NULL; snprintf(t, sizeof t, "%.*s%s%s", (int)(at - mn), mn, pn ? pn : !strncmp(mn, "pclmul", 6) ? "" : "", at + 1); snprintf(mn, sizeof mn, "%s", t); noimm = pn != NULL; if (!noimm) x->i = isave; if (!pn && !strncmp(mn, "pclmul", 6)) snprintf(mn, sizeof mn, "pclmulqdq"); }
    bxx_f(x, *ops ? "%s%-6s " : "%s%s", pre, mn); int n = 0;
    while (*ops) {
        char a[20]; size_t l = 0; while (*ops && *ops != ',') { if (l + 1 < sizeof a) a[l++] = *ops; ops++; } a[l] = 0; if (*ops) ops++;
        if ((a[0] == 'H' || a[0] == 'T' || a[0] == 'B') && !x->vex) continue; if (a[0] == 'h' && (!x->vex || x->mod != 3)) continue; if (noimm && !strcmp(a, "Ib")) continue;
        if (n++) bxx_c(x, ","); const char c = a[0], z = a[1]; const int w = bxx_sz(x, z); if (islower((unsigned char)c) && c != 'h' && c != 'k') { bxx_c(x, a); continue; } if (l > 2 && a[2] != '*') { bxx_c(x, a); continue; }
        switch (c) {
            case 'A': bxx_reg(x, 0, w); break; case 'G': bxx_reg(x, x->reg, w); break; case 'R': if (x->mod != 3 && x->vex) x->bad = 1; bxx_reg(x, x->rm | (x->rex & 1 ? 8 : 0), z == 'q' ? (x->bits == 64 ? 8 : 4) : w); break; case 'B': bxx_reg(x, x->vvvv, w); break;
            case 'E': case 'M': case 'W': case 'Q': case 'k': case 'U': case 'N': case 'X':
                if (x->mod == 3) { if (c == 'M' || c == 'X') { x->bad = 1; return; } if (c == 'E') bxx_reg(x, x->rm, (z == 'b' || z == 'w') && (mn[0] == 'p' || (mn[0] == 'v' && mn[1] == 'p')) ? 4 : w); else if (c == 'Q' || c == 'N') bxx_f(x, "mm%d", x->rm & 7); else if (c == 'k') bxx_f(x, "k%d", x->rm & 7); else { bxx_vreg(x, x->rm | (x->vex == 2 && (x->rex & 2) ? 16 : 0), w); } }
                else { if (c == 'U' || c == 'N') { x->bad = 1; return; } if (x->vex == 2 && x->b && c == 'W') { const int el = z == 'i' ? 4 : x->W ? 8 : 4; bxx_f(x, "%s BCST %s", el == 8 ? "QWORD" : "DWORD", x->mem); } else { int pw = w; if (c == 'X') { pw = x->W ? 8 : 4; } if (z == 'z' && c == 'M') pw = 64; if (l > 2) pw = w; bxx_f(x, "%s%s", bxx_ptr(pw), x->mem); } }
                if (n == 1) bxx_mask(x); break;
            case 'V': bxx_vreg(x, x->reg | (x->Rx << 4), w); if (n == 1) bxx_mask(x); break; case 'H': case 'h': bxx_vreg(x, x->vvvv | (x->vex == 2 ? x->Vx << 4 : 0), w); if (n == 1) bxx_mask(x); break; case 'L': { const unsigned ib = bxx_b(x); bxx_vreg(x, (int)(ib >> 4), w); break; }
            case 'P': bxx_f(x, "mm%d", x->reg & 7); break; case 'K': bxx_f(x, "k%d", x->reg & 7); if (n == 1 && x->vex == 2) bxx_mask(x); break; case 'T': bxx_f(x, "k%d", x->vvvv & 7); break; case 'Z': bxx_reg(x, x->rm | (x->rex & 1 ? 8 : 0), w); break;
            case 'S': if ((x->reg & 7) > 5) x->bad = 1; bxx_c(x, BXX_SEG[x->reg & 7]); break; case 'C': bxx_f(x, "cr%d", x->reg | (x->lock ? 8 : 0)); break; case 'D': bxx_f(x, x->bits == 64 ? "dr%d" : "db%d", x->reg); break;
            case 'I': { const int ow = bxx_opw(x); uint64_t v; if (z == 'b') v = bxx_imm(x, 1); else if (z == 'w') v = bxx_imm(x, 2); else if (z == 's' || z == 'S') { v = (uint64_t)bxx_sx(bxx_imm(x, 1), 1); const int k = z == 'S' && x->bits == 64 && !x->os ? 8 : ow; if (k < 8) v &= (1ull << (8 * k)) - 1; } else if (z == 'v') v = bxx_imm(x, ow); else { v = (uint64_t)bxx_sx(bxx_imm(x, ow == 8 ? 4 : ow), ow == 8 ? 4 : ow); const int k = z == 'Z' && x->bits == 64 && !x->os ? 8 : ow; if (k < 8) v &= (1ull << (8 * k)) - 1; } bxx_f(x, "0x%llx", (unsigned long long)v); break; }
            case 'J': { const int ow = x->bits == 64 ? 4 : bxx_opw(x); const int64_t d = z == 'b' ? bxx_sx(bxx_imm(x, 1), 1) : bxx_sx(bxx_imm(x, ow), ow); uint64_t t = x->addr + x->i + (uint64_t)d; if (x->bits == 32) t &= 0xFFFFFFFFu; if (x->bits == 16) t &= 0xFFFF; x->tgt = t; x->hastgt = 1; bxx_f(x, "0x%llx", (unsigned long long)t); break; }
            case 'O': { const uint64_t v = bxx_imm(x, bxx_adw(x)); bxx_f(x, "%s:0x%llx", x->seg >= 0 ? BXX_SEG[x->seg] : "ds", (unsigned long long)v); break; }
            default: bxx_c(x, a); } }
    if (x->vex == 2 && x->b && x->mod == 3 && x->hm) { static const char *const r[4] = {"{rn-sae}","{rd-sae}","{ru-sae}","{rz-sae}"}; bxx_c(x, strstr(mn, "cmp") || strstr(mn, "comi") || strstr(mn, "max") || strstr(mn, "min") || strstr(mn, "cvtt") || strstr(mn, "getexp") || strstr(mn, "getmant") || strstr(mn, "rndscale") || strstr(mn, "range") || strstr(mn, "reduce") || strstr(mn, "fixup") || strstr(mn, "ps2pd") || strstr(mn, "ss2sd") || strstr(mn, "ph2ps") || strstr(mn, "ps2ph") ? ",{sae}" : ","); if (x->o[x->k - 1] == ',') bxx_c(x, r[x->rnd]); }
}

/* escolhe a variante pelo prefixo obrigatorio: v = 0 nenhum, 1 66, 2 F3, 3 F2. Linha sem '|' vale para todos */
static int bxx_pick(const char *t, int v, char *o, size_t c) {
    o[0] = 0; if (!t) return 0;
    if (*t == '#') t++;
    if (!strchr(t, '|')) { snprintf(o, c, "%s", t); return 1; }
    while (v-- > 0) { t = strchr(t, '|'); if (!t) return 0; t++; }
    const size_t n = strcspn(t, "|"); snprintf(o, c, "%.*s", (int)n, t); return n ? 2 : 0;
}
static int bxx_fma(int op, int w, char *o, size_t c) {
    static const char *const f[10] = {"fmaddsub","fmsubadd","fmadd","fmadd","fmsub","fmsub","fnmadd","fnmadd","fnmsub","fnmsub"}; const int h = op >> 4, l = op & 15;
    if (h < 9 || h > 11 || l < 6) return 0;
    const int sc = l >= 8 && (l & 1); snprintf(o, c, "v%s%s%s %s", f[l - 6], h == 9 ? "132" : h == 10 ? "213" : "231", sc ? (w ? "sd" : "ss") : w ? "pd" : "ps", sc ? (w ? "Vo,Ho,Wq" : "Vo,Ho,Wd") : "Vx,Hx,Wx"); return 1;
}
static unsigned bxx_peek(const BxX86 *x) { return x->i < x->n && x->i < 15 ? x->p[x->i] : 0; }
/* deslocamento de MMX/SSE por imediato, 0F 71 a 73 */
static int bxx_shimm(BxX86 *x, int op, char *o, size_t c) {
    const int r = (int)(bxx_peek(x) >> 3 & 7); const char *m = NULL;
    if (op == 0x71) m = r == 2 ? "psrlw" : r == 4 ? "psraw" : r == 6 ? "psllw" : NULL;
    if (op == 0x72) m = r == 2 ? "psrld" : r == 4 ? (x->vex == 2 && x->W ? "psraq" : "psrad") : r == 6 ? "pslld" : x->vex == 2 && r == 0 ? (x->W ? "prorq" : "prord") : x->vex == 2 && r == 1 ? (x->W ? "prolq" : "prold") : NULL;
    if (op == 0x73) m = r == 2 ? "psrlq" : r == 3 && x->pp ? "psrldq" : r == 6 ? "psllq" : r == 7 && x->pp ? "pslldq" : NULL;
    if (!m || x->pp > 1 || (x->vex && !x->pp)) return 0;
    snprintf(o, c, "%s%s %s", x->vex ? "v" : "", m, x->vex == 2 ? "Hx,Wx,Ib" : x->vex ? "Hx,Ux,Ib" : x->pp ? "Uo,Ib" : "Nq,Ib"); return 1;
}
/* instrucao com VEX ou EVEX ja lida ate o opcode */
static void bxx_vexop(BxX86 *x, int op) {
    char t[96] = "", u[100]; const int m = x->map;
    if (x->vex == 2 && x->b && (bxx_peek(x) >> 6) == 3) { x->rnd = x->L; x->L = 2; }
    if (x->L > 2) { x->bad = 1; return; }
    if (m == 1 && op >= 0x71 && op <= 0x73) { if (!bxx_shimm(x, op, t, sizeof t)) x->bad = 1; else bxx_emit(x, t, ""); return; }
    if (m == 2 && x->pp == 1 && bxx_fma(op, x->W, t, sizeof t)) { bxx_emit(x, t, ""); return; }
    if (x->vex == 1 && m == 2 && op == 0xF3 && !x->pp && !x->L) { const int r = (int)(bxx_peek(x) >> 3 & 7); if (r < 1 || r > 3) { x->bad = 1; return; } bxx_emit(x, r == 1 ? "blsr By,Ey" : r == 2 ? "blsmsk By,Ey" : "blsi By,Ey", ""); return; }
    for (const XV *e = x->vex == 2 ? BXX_EVEX : BXX_VEX; e->s; e++) if (e->m == m && e->pp == x->pp && e->op == op && (e->w == 2 || e->w == x->W) && (e->l >= 2 || e->l == x->L)) { bxx_emit(x, e->s, ""); return; }
    const char *l = m == 1 ? BXX_0F[op] : m == 2 ? BXX_38[op] : m == 3 ? BXX_3A[op] : NULL;
    if (x->vex == 2) {
        static const uint8_t no1[] = {0x50,0x52,0x53,0x6F,0x7F,0x7C,0x7D,0xC2,0xD0,0xD7,0xDB,0xDF,0xEB,0xEF,0xF0,0xF7,0x64,0x65,0x66,0x74,0x75,0x76}, no2[] = {0x01,0x02,0x03,0x05,0x06,0x07,0x08,0x09,0x0A,0x17,0x29,0x37,0x41,0xDB}, no3[] = {0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x40,0x41,0x42,0x60,0x61,0x62,0x63,0xDF};
        const uint8_t *q = m == 1 ? no1 : m == 2 ? no2 : no3; const size_t n = m == 1 ? sizeof no1 : m == 2 ? sizeof no2 : sizeof no3; for (size_t i = 0; i < n; i++) if (q[i] == op) l = NULL;
    }
    const char *ops; if (!l || !bxx_pick(l, x->pp, t, sizeof t) || t[0] == '!' || !(ops = strchr(t, ' ')) || !strpbrk(ops, "VUW") || strpbrk(ops, "PQN")) { x->bad = 1; return; }
    /* registrador e memoria das formas altas e baixas trocam de nome */
    if (m == 1 && !x->pp && (op == 0x12 || op == 0x16) && bxx_peek(x) >= 0xC0) snprintf(t, sizeof t, "%s", op == 0x12 ? "movhlps Vo,Ho,Uo" : "movlhps Vo,Ho,Uo");
    snprintf(u, sizeof u, "v%s", t); bxx_emit(x, u, "");
}
static void bxx_x87(BxX86 *x, int op, const char *pre) {
    static const char *const ar[8] = {"fadd","fmul","fcom","fcomp","fsub","fsubr","fdiv","fdivr"};
    static const char *const mem[8][8] = { {0}, {"fld Md",0,"fst Md","fstp Md","fldenv M0","fldcw Mw","fnstenv M0","fnstcw Mw"}, {0}, {"fild Md","fisttp Md","fist Md","fistp Md",0,"fld Mt",0,"fstp Mt"}, {0}, {"fld Mq","fisttp Mq","fst Mq","fstp Mq","frstor M0",0,"fnsave M0","fnstsw Mw"}, {0}, {"fild Mw","fisttp Mw","fist Mw","fistp Mw","fbld Mt","fild Mq","fbstp Mt","fistp Mq"} };
    static const char *const d9[32] = {"fchs","fabs",0,0,"ftst","fxam",0,0,"fld1","fldl2t","fldl2e","fldpi","fldlg2","fldln2","fldz",0,"f2xm1","fyl2x","fptan","fpatan","fxtract","fprem1","fdecstp","fincstp","fprem","fyl2xp1","fsqrt","fsincos","frndint","fscale","fsin","fcos"};
    const unsigned m = bxx_peek(x); const int e = op & 7, r = (int)(m >> 3 & 7), i = (int)(m & 7); char t[40];
    if (x->i >= x->n) { x->bad = 2; return; }
    if (m < 0xC0) { if (e & 1) { if (!mem[e][r]) { x->bad = 1; return; } bxx_emit(x, mem[e][r], pre); } else { snprintf(t, sizeof t, "%s%s %s", e == 2 || e == 6 ? "fi" : "f", ar[r] + 1, e == 0 || e == 2 ? "Md" : e == 4 ? "Mq" : "Mw"); bxx_emit(x, t, pre); } return; }
    bxx_b(x); t[0] = 0; static const char *const cm[8] = {"b","e","be","u","nb","ne","nbe","nu"};
    switch (e) {
        case 0: snprintf(t, sizeof t, "%-6s st,st(%d)", ar[r], i); break;
        case 1: if (r == 0) snprintf(t, sizeof t, "fld    st(%d)", i); else if (r == 1) snprintf(t, sizeof t, "fxch   st(%d)", i); else if (m == 0xD0) snprintf(t, sizeof t, "fnop"); else if (m >= 0xE0 && d9[m - 0xE0]) snprintf(t, sizeof t, "%s", d9[m - 0xE0]); break;
        case 2: if (r < 4) snprintf(t, sizeof t, "fcmov%s st,st(%d)", cm[r], i); else if (m == 0xE9) snprintf(t, sizeof t, "fucompp"); break;
        case 3: if (r < 4) snprintf(t, sizeof t, "fcmov%s st,st(%d)", cm[r + 4], i); else if (m == 0xE2) snprintf(t, sizeof t, "fnclex"); else if (m == 0xE3) snprintf(t, sizeof t, "fninit"); else if (r == 5) snprintf(t, sizeof t, "fucomi st,st(%d)", i); else if (r == 6) snprintf(t, sizeof t, "fcomi  st,st(%d)", i); break;
        case 4: if (r < 2 || r > 3) snprintf(t, sizeof t, "%-6s st(%d),st", r < 2 ? ar[r] : ar[r ^ 1], i); break;
        case 5: if (r != 1 && r < 6) snprintf(t, sizeof t, "%-6s st(%d)", r == 0 ? "ffree" : r == 2 ? "fst" : r == 3 ? "fstp" : r == 4 ? "fucom" : "fucomp", i); break;
        case 6: if (m == 0xD9) snprintf(t, sizeof t, "fcompp"); else if (r < 2 || r > 3) { char q[12]; snprintf(q, sizeof q, "%sp", r < 2 ? ar[r] : ar[r ^ 1]); snprintf(t, sizeof t, "%-6s st(%d),st", q, i); } break;
        default: if (m == 0xE0) snprintf(t, sizeof t, "fnstsw ax"); else if (r == 5) snprintf(t, sizeof t, "fucomip st,st(%d)", i); else if (r == 6) snprintf(t, sizeof t, "fcomip st,st(%d)", i);
    }
    if (!t[0]) x->bad = 1; else { bxx_c(x, pre); bxx_c(x, t); }
}
/* 0F xx fora do VEX. used recebe 1 quando o prefixo F2/F3/66 faz parte da instrucao */
static const char *bxx_two(BxX86 *x, int op, char *t, size_t c, int *used) {
    const unsigned m = bxx_peek(x); const int r = (int)(m >> 3 & 7), mem = m < 0xC0, v = x->rep == 0xF3 ? 2 : x->rep == 0xF2 ? 3 : x->os ? 1 : 0; const char *s = NULL; x->pp = v;
    if (op >= 0x80 && op < 0x90) { snprintf(t, c, "j%s Jz", BXX_CC[op & 15]); return t; }
    if (op >= 0x90 && op < 0xA0) { snprintf(t, c, "set%s Eb", BXX_CC[op & 15]); return t; }
    if (op >= 0x40 && op < 0x50) { snprintf(t, c, "cmov%s Gv,Ev", BXX_CC[op & 15]); return t; }
    if (op >= 0xC8 && op < 0xD0) { x->rm = op & 7; return bxx_opw(x) == 2 ? NULL : "bswap Zv"; }
    switch (op) {
        case 0x00: { static const char *const g[8] = {"sldt","str","lldt","ltr","verr","verw",0,0}; if (!g[r]) return NULL; snprintf(t, c, "%s %s", g[r], mem ? "Mw" : r < 2 ? "Ev" : "Ew"); return t; }
        case 0x01: if (mem) { static const char *const g[8] = {"sgdt M0","sidt M0","lgdt M0","lidt M0","smsw Mw",0,"lmsw Mw","invlpg Mb"}; if (r == 5 && v == 2) { *used = 1; return "rstorssp Mq"; } return g[r]; }
            if (r == 4) return "smsw Ev";
            if (r == 6) return "lmsw Ew";
            if (v == 2) { *used = 1; s = m == 0xE8 ? "setssbsy" : m == 0xEA ? "saveprevssp" : m == 0xEC ? "uiret" : m == 0xED ? "testui" : m == 0xEE ? "clui" : m == 0xEF ? "stui" : m == 0xFA ? "mcommit" : NULL; if (s) return s; *used = 0; }
            switch (m) { case 0xC0: return "enclv"; case 0xC1: return "vmcall"; case 0xC2: return "vmlaunch"; case 0xC3: return "vmresume"; case 0xC4: return "vmxoff"; case 0xC5: return "pconfig"; case 0xC8: return "monitor rax,ecx,edx"; case 0xC9: return "mwait eax,ecx"; case 0xCA: return "clac"; case 0xCB: return "stac"; case 0xCF: return "encls"; case 0xD0: return "xgetbv"; case 0xD1: return "xsetbv"; case 0xD4: return "vmfunc"; case 0xD5: return "xend"; case 0xD6: return "xtest"; case 0xD7: return "enclu"; case 0xD8: return "vmrun"; case 0xD9: return "vmmcall"; case 0xDA: return "vmload"; case 0xDB: return "vmsave"; case 0xDC: return "stgi"; case 0xDD: return "clgi"; case 0xDE: return "skinit"; case 0xDF: return "invlpga"; case 0xE8: return "serialize"; case 0xEE: return "rdpkru"; case 0xEF: return "wrpkru"; case 0xF8: return x->bits == 64 ? "swapgs" : NULL; case 0xF9: return "rdtscp"; case 0xFA: return "monitorx rax,ecx,edx"; case 0xFB: return "mwaitx eax,ecx,ebx"; case 0xFC: return "clzero"; case 0xFD: return "rdpru"; default: return NULL; }
        case 0x0D: return !mem ? "nop Ev" : r == 1 ? "prefetchw Mb" : r == 2 ? "prefetchwt1 Mb" : "prefetch Mb";
        case 0x18: if (mem && r < 4) return r == 0 ? "prefetchnta Mb" : r == 1 ? "prefetcht0 Mb" : r == 2 ? "prefetcht1 Mb" : "prefetcht2 Mb"; return "nop Ev";
        case 0x1E: if (v == 2 && m == 0xFA) { *used = 1; return "endbr64"; } if (v == 2 && m == 0xFB) { *used = 1; return "endbr32"; } if (v == 2 && !mem && r == 1) { *used = 1; return x->W ? "rdsspq Rq" : "rdsspd Rd"; } return "nop Ev";
        case 0x12: if (!mem && v == 0) return "movhlps Vo,Uo"; break;
        case 0x16: if (!mem && v == 0) return "movlhps Vo,Uo"; break;
        case 0x71: case 0x72: case 0x73: if (mem || !bxx_shimm(x, op, t, c)) return NULL; *used = v == 1; return t;
        case 0xAE: *used = 1;
            if (mem) { if (v == 0) { static const char *const a[8] = {"fxsave M0","fxrstor M0","ldmxcsr Md","stmxcsr Md","xsave M0","xrstor M0","xsaveopt M0","clflush Mb"}, *const b[8] = {"fxsave64 M0","fxrstor64 M0","ldmxcsr Md","stmxcsr Md","xsave64 M0","xrstor64 M0","xsaveopt64 M0","clflush Mb"}; return x->W ? b[r] : a[r]; } if (v == 1) return r == 6 ? "clwb Mb" : r == 7 ? "clflushopt Mb" : NULL; if (v == 2) return r == 4 ? "ptwrite My" : r == 6 ? "clrssbsy Mq" : NULL; return NULL; }
            if (v == 0) return r == 5 ? "lfence" : r == 6 ? "mfence" : r == 7 ? "sfence" : NULL;
            if (v == 2) return r == 0 ? "rdfsbase Ry" : r == 1 ? "rdgsbase Ry" : r == 2 ? "wrfsbase Ry" : r == 3 ? "wrgsbase Ry" : r == 4 ? "ptwrite Ry" : r == 5 ? (x->W ? "incsspq Rq" : "incsspd Rd") : r == 6 ? "umonitor Rq" : NULL;
            return r == 6 ? (v == 1 ? "tpause Rd" : "umwait Rd") : NULL;
        case 0xBA: { static const char *const g[4] = {"bt Ev,Ib","bts Ev,Ib","btr Ev,Ib","btc Ev,Ib"}; return r < 4 ? NULL : g[r - 4]; }
        case 0xC7: if (mem) { if (r == 1) return x->W ? "cmpxchg16b Mo" : "cmpxchg8b Mq"; if (r == 3) return x->W ? "xrstors64 M0" : "xrstors M0"; if (r == 4) return x->W ? "xsavec64 M0" : "xsavec M0"; if (r == 5) return x->W ? "xsaves64 M0" : "xsaves M0"; if (r == 6) { *used = v != 0; return v == 1 ? "vmclear Mq" : v == 2 ? "vmxon Mq" : v == 0 ? "vmptrld Mq" : NULL; } return r == 7 && v == 0 ? "vmptrst Mq" : NULL; } if (r == 7 && v == 2) { *used = 1; return "rdpid Rq"; } return r == 6 ? "rdrand Rv" : r == 7 ? "rdseed Rv" : NULL;
        default: break;
    }
    const int k = bxx_pick(BXX_0F[op], v, t, c); if (!k) return NULL;
    *used = k == 2 && v; return t[0] == '!' ? t + 1 : t;
}
static void bxx_go(BxX86 *x) {
    int n66 = 0, op, used = 0; char pre[80] = "", t[96]; const char *s = NULL; x->seg = -1;
    for (;;) { op = (int)bxx_b(x); if (x->bad) return; if (op == 0x66) { x->os = 1; n66++; } else if (op == 0x67) x->as = 1; else if (op == 0xF0) x->lock = 1; else if (op == 0xF2 || op == 0xF3) x->rep = op; else if (op == 0x26 || op == 0x2E || op == 0x36 || op == 0x3E) x->seg = (op >> 3) & 3; else if (op == 0x64 || op == 0x65) x->seg = op - 0x60; else break; }
    if (x->bits == 64 && (op & 0xF0) == 0x40) { x->rex = op; x->W = op >> 3 & 1; op = (int)bxx_b(x); if (x->bad) return; }
    const int b64 = x->bits == 64; const unsigned nx = bxx_peek(x);
    if ((op == 0xC4 || op == 0xC5) && (b64 || nx >= 0xC0)) {
        if (x->rex || x->os || x->rep || x->lock) { x->bad = 1; return; }
        const unsigned a = bxx_b(x); unsigned b = a; x->vex = 1; x->map = 1; x->rex = a & 0x80 ? 0 : 4;
        if (op == 0xC4) { if (!(a & 0x40)) x->rex |= 2; if (!(a & 0x20)) x->rex |= 1; x->map = (int)(a & 31); b = bxx_b(x); x->W = b >> 7 & 1; }
        x->vvvv = (int)(~b >> 3 & 15); x->L = b >> 2 & 1; x->pp = (int)(b & 3); if (!b64) { x->rex = 0; x->vvvv &= 7; }
        op = (int)bxx_b(x); if (!x->bad) bxx_vexop(x, op);
        return;
    }
    if (op == 0x62 && (b64 || nx >= 0xC0)) {
        if (x->rex || x->os || x->rep || x->lock) { x->bad = 1; return; }
        const unsigned a = bxx_b(x), b = bxx_b(x), c = bxx_b(x); if (x->bad) return;
        if ((a & 8) || !(b & 4)) { x->bad = 1; return; }
        x->vex = 2; x->rex = (a & 0x80 ? 0 : 4) | (a & 0x40 ? 0 : 2) | (a & 0x20 ? 0 : 1); x->Rx = !(a & 0x10); x->map = (int)(a & 7); x->W = b >> 7 & 1; x->vvvv = (int)(~b >> 3 & 15); x->pp = (int)(b & 3); x->z = c >> 7 & 1; x->L = (int)(c >> 5 & 3); x->b = c >> 4 & 1; x->Vx = !(c & 8); x->aaa = (int)(c & 7);
        if (!b64) { x->rex = 0; x->Rx = x->Vx = 0; x->vvvv &= 7; }
        op = (int)bxx_b(x); if (!x->bad) bxx_vexop(x, op);
        return;
    }
    if (op == 0x0F) {
        op = (int)bxx_b(x); if (x->bad) return;
        if (op == 0x38 || op == 0x3A) { const int m3 = op == 0x3A; op = (int)bxx_b(x); if (x->bad) return; const int v = x->rep == 0xF3 ? 2 : x->rep == 0xF2 ? 3 : x->os ? 1 : 0; x->map = m3 ? 3 : 2; const int k = bxx_pick(m3 ? BXX_3A[op] : BXX_38[op], v, t, sizeof t); if (!k) { x->bad = 1; return; } used = k == 2 && v; s = t[0] == '!' ? t + 1 : t; }
        else { x->map = 1; s = bxx_two(x, op, t, sizeof t, &used); if (!s) { x->bad = 1; return; }
            /* mnemonico sem operando escolhido pelo ModRM (endbr64, vmcall, mfence...): o byte ModRM e parte da instrucao */
            if ((op == 0x01 || op == 0x1E || op == 0xAE) && bxx_peek(x) >= 0xC0 && !bxx_usesmodrm(strchr(s, ' ') ? strchr(s, ' ') : "")) (void)bxx_b(x); }
    } else {
        const int r = (int)(nx >> 3 & 7), w = bxx_opw(x); static const char *const f6[8] = {"test Eb,Ib","test Eb,Ib","not Eb","neg Eb","mul Eb","imul Eb","div Eb","idiv Eb"}, *const f7[8] = {"test Ev,Iz","test Ev,Iz","not Ev","neg Ev","mul Ev","imul Ev","div Ev","idiv Ev"}, *const ff[8] = {"inc Ev","dec Ev","call Ef","call Mp","jmp Ef","jmp Mp","push Ef",NULL};
        static const char *const al[6] = {"Eb,Gb","Ev,Gv","Gb,Eb","Gv,Ev","Ab,Ib","Av,Iz"}; x->rm = op & 7; const char *di = bxx_adw(x) == 8 ? "rdi" : bxx_adw(x) == 4 ? "edi" : "di", *si = bxx_adw(x) == 8 ? "rsi" : bxx_adw(x) == 4 ? "esi" : "si", *sg = x->seg >= 0 ? BXX_SEG[x->seg] : "ds"; const int sw = op & 1 ? (w == 8 && (op < 0x70) ? 4 : w) : 1; char ac[8]; { BxX86 y = *x; y.o = ac; y.c = sizeof ac; y.k = 0; bxx_reg(&y, 0, sw); }
        if (op < 0x40 && (op & 7) < 6) { snprintf(t, sizeof t, "%s %s", BXX_G1[op >> 3], al[op & 7]); s = t; }
        else if (op < 0x40) { static const char *const q[8] = {"es","cs","ss","ds","daa","das","aaa","aas"}; if (b64) { x->bad = 1; return; } if (op >= 0x27) s = q[op >> 3]; else { snprintf(t, sizeof t, "%s %s", op & 1 ? "pop" : "push", q[op >> 3]); s = t; } }
        else if (op < 0x50) s = op < 0x48 ? "inc Zv" : "dec Zv"; else if (op < 0x60) s = op < 0x58 ? "push Zf" : "pop Zf"; else if (op >= 0x70 && op < 0x80) { snprintf(t, sizeof t, "j%s Jb", BXX_CC[op & 15]); s = t; }
        else if (op >= 0xD8 && op <= 0xDF) { if (x->rep) bxx_c(x, x->rep == 0xF3 ? "repz " : "repnz "); bxx_x87(x, op, ""); return; }
        else if (op >= 0xB0 && op < 0xB8) s = "mov Zb,Ib"; else if (op >= 0xB8 && op < 0xC0) s = w == 8 ? "movabs Zv,Iv" : "mov Zv,Iv"; else if (op > 0x90 && op < 0x98) s = "xchg Zv,Av";
        else switch (op) {
            case 0x60: s = b64 ? NULL : w == 2 ? "pushaw" : "pusha"; break; case 0x61: s = b64 ? NULL : w == 2 ? "popaw" : "popa"; break; case 0x62: s = "bound Gv,Mq"; break; case 0x63: s = b64 ? (w == 8 || w == 4 ? "movsxd Gv,Ed" : "movsxd Gv,Ew") : "arpl Ew,Gw"; break;
            case 0x68: s = "push IZ"; break; case 0x69: s = "imul Gv,Ev,Iz"; break; case 0x6A: s = "push IS"; break; case 0x6B: s = "imul Gv,Ev,Is"; break;
            case 0x6C: case 0x6D: snprintf(t, sizeof t, "ins    %ses:[%s],dx", bxx_ptr(sw), di); s = t; break; case 0x6E: case 0x6F: snprintf(t, sizeof t, "outs   dx,%s%s:[%s]", bxx_ptr(sw), sg, si); s = t; break;
            case 0x80: case 0x82: if (op == 0x82 && b64) break; snprintf(t, sizeof t, "%s Eb,Ib", BXX_G1[r]); s = t; break; case 0x81: snprintf(t, sizeof t, "%s Ev,Iz", BXX_G1[r]); s = t; break; case 0x83: snprintf(t, sizeof t, "%s Ev,Is", BXX_G1[r]); s = t; break;
            case 0x84: s = "test Eb,Gb"; break; case 0x85: s = "test Ev,Gv"; break; case 0x86: s = "xchg Eb,Gb"; break; case 0x87: s = "xchg Ev,Gv"; break; case 0x88: s = "mov Eb,Gb"; break; case 0x89: s = "mov Ev,Gv"; break; case 0x8A: s = "mov Gb,Eb"; break; case 0x8B: s = "mov Gv,Ev"; break;
            case 0x8C: s = nx < 0xC0 ? "mov Mw,Sw" : "mov Ev,Sw"; break; case 0x8D: s = "lea Gv,M0"; break; case 0x8E: s = nx < 0xC0 ? "mov Sw,Mw" : "mov Sw,Ed"; break; case 0x8F: s = r ? NULL : "pop Ef"; break;
            case 0x90: if (x->rep == 0xF3) { used = 1; s = "pause"; } else if (x->rex & 1) s = "xchg Zv,Av"; else s = x->os ? "xchg Av,Av" : "nop"; break;
            case 0x98: s = w == 8 ? "cdqe" : w == 4 ? "cwde" : "cbw"; break; case 0x99: s = w == 8 ? "cqo" : w == 4 ? "cdq" : "cwd"; break; case 0x9B: s = "fwait"; break; case 0x9C: s = "pushf"; break; case 0x9D: s = "popf"; break; case 0x9E: s = "sahf"; break; case 0x9F: s = "lahf"; break;
            case 0x9A: case 0xEA: if (!b64) { const uint64_t o = bxx_imm(x, w), g = bxx_imm(x, 2); snprintf(t, sizeof t, "%s 0x%llx:0x%llx", op == 0x9A ? "call  " : "jmp   ", (unsigned long long)g, (unsigned long long)o); s = t; } break;
            case 0xA0: s = b64 ? "movabs Ab,Ob" : "mov Ab,Ob"; break; case 0xA1: s = b64 ? "movabs Av,Ov" : "mov Av,Ov"; break; case 0xA2: s = b64 ? "movabs Ob,Ab" : "mov Ob,Ab"; break; case 0xA3: s = b64 ? "movabs Ov,Av" : "mov Ov,Av"; break;
            case 0xA4: case 0xA5: snprintf(t, sizeof t, "movs   %ses:[%s],%s%s:[%s]", bxx_ptr(sw), di, bxx_ptr(sw), sg, si); s = t; break; case 0xA6: case 0xA7: snprintf(t, sizeof t, "cmps   %s%s:[%s],%ses:[%s]", bxx_ptr(sw), sg, si, bxx_ptr(sw), di); s = t; break; case 0xA8: s = "test Ab,Ib"; break; case 0xA9: s = "test Av,Iz"; break;
            case 0xAA: case 0xAB: snprintf(t, sizeof t, "stos   %ses:[%s],%s", bxx_ptr(sw), di, ac); s = t; break; case 0xAC: case 0xAD: snprintf(t, sizeof t, "lods   %s,%s%s:[%s]", ac, bxx_ptr(sw), sg, si); s = t; break; case 0xAE: case 0xAF: snprintf(t, sizeof t, "scas   %s,%ses:[%s]", ac, bxx_ptr(sw), di); s = t; break;
            case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: snprintf(t, sizeof t, "%s %s,%s", BXX_G2[r], op & 1 ? "Ev" : "Eb", op < 0xD0 ? "Ib" : op < 0xD2 ? "1" : "cl"); s = t; break;
            case 0xC2: s = "ret Iw"; break; case 0xC3: s = "ret"; break; case 0xC4: s = "les Gv,Mp"; break; case 0xC5: s = "lds Gv,Mp"; break; case 0xC6: s = nx == 0xF8 ? (bxx_b(x), "xabort Ib") : r ? NULL : "mov Eb,Ib"; break; case 0xC7: s = nx == 0xF8 ? (bxx_b(x), "xbegin Jz") : r ? NULL : "mov Ev,Iz"; break;
            case 0xC8: s = "enter Iw,Ib"; break; case 0xC9: s = "leave"; break; case 0xCA: s = "retf Iw"; break; case 0xCB: s = "retf"; break; case 0xCC: s = "int3"; break; case 0xCD: s = "int Ib"; break; case 0xCE: s = b64 ? NULL : "into"; break; case 0xCF: s = w == 8 ? "iretq" : w == 2 ? "iretw" : "iret"; break; case 0xD4: s = b64 ? NULL : "aam Ib"; break; case 0xD5: s = b64 ? NULL : "aad Ib"; break;
            case 0xD7: snprintf(t, sizeof t, "xlat   BYTE PTR %s:[%s]", sg, bxx_adw(x) == 8 ? "rbx" : bxx_adw(x) == 4 ? "ebx" : "bx"); s = t; break; case 0xE0: s = "loopne Jb"; break; case 0xE1: s = "loope Jb"; break; case 0xE2: s = "loop Jb"; break; case 0xE3: s = bxx_adw(x) == 8 ? "jrcxz Jb" : bxx_adw(x) == 4 ? "jecxz Jb" : "jcxz Jb"; break;
            case 0xE4: s = "in Ab,Ib"; break; case 0xE5: s = "in Az,Ib"; break; case 0xE6: s = "out Ib,Ab"; break; case 0xE7: s = "out Ib,Az"; break; case 0xE8: s = "call Jz"; break; case 0xE9: s = "jmp Jz"; break; case 0xEB: s = "jmp Jb"; break; case 0xEC: s = "in Ab,dx"; break; case 0xED: s = "in Az,dx"; break; case 0xEE: s = "out dx,Ab"; break; case 0xEF: s = "out dx,Az"; break;
            case 0xF1: s = "int1"; break; case 0xF4: s = "hlt"; break; case 0xF5: s = "cmc"; break; case 0xF6: s = f6[r]; break; case 0xF7: s = f7[r]; break; case 0xF8: s = "clc"; break; case 0xF9: s = "stc"; break; case 0xFA: s = "cli"; break; case 0xFB: s = "sti"; break; case 0xFC: s = "cld"; break; case 0xFD: s = "std"; break; case 0xFE: s = r == 0 ? "inc Eb" : r == 1 ? "dec Eb" : NULL; break; case 0xFF: s = ff[r]; break; default: break;
        }
        if (!s) { if (!x->bad) x->bad = 1; return; }
    }
    /* prefixos que a instrucao nao consumiu aparecem como palavras */
    const int mem = bxx_usesmodrm(strchr(s, ' ') ? strchr(s, ' ') : "") && bxx_peek(x) < 0xC0, str = !x->map && ((op >= 0x6C && op <= 0x6F) || (op >= 0xA4 && op <= 0xA7) || (op >= 0xAA && op <= 0xAF)), br = (!x->map && (op == 0xE8 || op == 0xE9 || op == 0xC2 || op == 0xC3 || (op >= 0x70 && op < 0x80) || (op == 0xFF && ((nx >> 3 & 7) == 2 || (nx >> 3 & 7) == 4)))) || (x->map == 1 && op >= 0x80 && op < 0x90);
    for (int i = 1; i < n66; i++) if (strlen(pre) < 40) strcat(pre, "data16 ");
    if (x->lock) strcat(pre, "lock ");
    if (x->rep && !used) strcat(pre, x->rep == 0xF2 ? (br ? "bnd " : x->lock && mem ? "xacquire " : "repnz ") : str && (op < 0xA6 || op == 0xAA || op == 0xAB || op == 0xAC || op == 0xAD) ? "rep " : x->lock && mem ? "xrelease " : "repz ");
    if (x->seg >= 0 && !str) { if (!x->map && op == 0xFF && x->seg == 3 && ((nx >> 3 & 7) == 2 || (nx >> 3 & 7) == 4)) { strcat(pre, "notrack "); if (b64) x->seg = -1; } else if ((!mem && !(op >= 0xA0 && op < 0xA4 && !x->map) && op != 0xD7) || (b64 && x->seg < 4 && mem)) { strcat(pre, BXX_SEG[x->seg]); strcat(pre, " "); if (br && op != 0xE8 && op != 0xE9 && op != 0xFF && op != 0xC3 && op != 0xC2 && (x->seg == 1 || x->seg == 3)) { pre[strlen(pre) - 3] = 0; x->seg = -1; } } }
    if (strchr(s, ' ') && strchr(s, ' ')[1] == ' ') { bxx_c(x, pre); bxx_c(x, s); return; }
    if (!strncmp(s, "ins ", 4) || !strncmp(s, "outs ", 5) || !strncmp(s, "movs   ", 7)) { bxx_c(x, pre); bxx_c(x, s); return; }
    bxx_emit(x, s, pre);
}
/* interno: devolve tambem o destino do desvio ou do endereco relativo ao rip */
static int bxx_run(const uint8_t *p, size_t n, uint64_t addr, int bits, char *txt, size_t cap, uint64_t *tgt, int *kind) {
    BxX86 x; memset(&x, 0, sizeof x); x.p = p; x.n = n; x.addr = addr; x.bits = bits; x.o = txt; x.c = cap; if (cap) txt[0] = 0; if (tgt) *tgt = 0; if (kind) *kind = 0;
    bxx_go(&x); if (x.bad) { snprintf(txt, cap, "(bad)"); return 0; }
    const uint64_t rt = addr + x.i + x.rip; if (x.hasrip) bxx_f(&x, "        # 0x%llx", (unsigned long long)rt);
    if (kind) { *kind = x.hastgt ? 1 : x.hasrip ? 2 : 0; if (tgt) *tgt = x.hastgt ? x.tgt : rt; }
    return (int)x.i;
}
static int bx_x86_one(const uint8_t *p, size_t n, uint64_t addr, int bits, char *txt, size_t cap) { return bxx_run(p, n, addr, bits, txt, cap, NULL, NULL); }
