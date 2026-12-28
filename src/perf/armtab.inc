/* AArch64: latencia, unidades e portas do Neoverse N1 e do Neoverse V2. Escrita a mao a partir dos modelos de escalonamento do LLVM 21.1.0
 * (llvm/lib/Target/AArch64/AArch64SchedNeoverseN1.td e AArch64SchedNeoverseV2.td, Apache-2.0 WITH LLVM-exception), que citam os guias de
 * otimizacao da Arm. Nao sao medidas nossas. Ocupacao maior que 1 ciclo (divisao, MUL de 64 bits no N1) entra como uops repetidos na porta.
 * Portas, uma letra cada (PF_APORT em cost.c traduz):
 *   N1: S T inteiro de 1 ciclo, M inteiro de varios ciclos, L K leitura e escrita, D E dado de escrita, V W vetorial 0 e 1, B desvio
 *   V2: S T U X inteiro de 1 ciclo, M N inteiro de varios ciclos, L K leitura e escrita, J so leitura, D E dado de escrita, V W Y Z vetorial 0 a 3, B C desvio
 * No modelo do N1 a soma acumulada de FMLA nao tem encaminhamento adiantado; no do V2 tem (acumulador 2, SDOT 1).
 * {mnemonico, classe do primeiro operando, N1, V2}; classe v = vetor de 128 bits, d = 64 bits, z = SVE, * = qualquer. vagas 0 = sem dado */
#define PF_AI "1*pSTM"
#define PF_VI "1*pSTUXMN"
#define PF_ANO {-1,-1,-1,-1,0,0,0,""}
#define PF_A1(mn, c, l1, p1, l2, p2) {mn, c, {{l1,l1,-1,-1,0,1,0,p1}, {l2,l2,-1,-1,0,1,0,p2}}}
static const PfARow PF_AROW[] = {
    PF_A1("add,sub,and,orr,eor,bic,orn,mvn,neg,mov,movz,movk,movn,csel,cset,csetm,csinc,cinc,csneg,cneg,csinv,lsl,lsr,asr,ror,ubfx,sbfx,ubfiz,sbfiz,uxtw,sxtw,uxtb,uxth,sxtb,sxth,clz,rbit,rev,rev16,rev32,adr,adrp", "wx", 1, PF_AI, 1, PF_VI),
    PF_A1("cmp,cmn,tst,adds,subs,ands,adcs,ccmp,ccmn,negs", "wx", 1, PF_AI, 1, "1*pSTMN"),
    PF_A1("bfi,bfxil,bfm", "wx", 2, "1*pM", 2, "1*pMN"),
    PF_A1("mul,madd,msub,mneg", "w", 2, "1*pM", 2, "1*pMN"),
    {"madd,msub", "x", {{4,4,-1,-1,0,1,0,"3*pM"}, {1,2,-1,-1,0,1,0,"1*pMN"}}},
    PF_A1("mul,mneg,smull,umull,smaddl,umaddl", "x", 4, "3*pM", 2, "1*pMN"),
    PF_A1("smulh,umulh", "x", 5, "3*pM", 3, "1*pMN"),
    PF_A1("sdiv,udiv", "w", 12, "5*pM", 12, "12*pM"),
    PF_A1("sdiv,udiv", "x", 20, "5*pM", 20, "20*pM"),
    PF_A1("b,cbz,cbnz,tbz,tbnz", "*", -1, "1*pB", -1, "1*pBC"),
    {"ldr,ldur,ldrb,ldrh,ldrsw,ldrsb,ldrsh,ldurb,ldurh,ldursw", "wx", {{-1,-1,4,-1,0,1,0,"1*pLK"}, {-1,-1,4,-1,0,1,0,"1*pLKJ"}}},
    {"ldr,ldur", "bhsdq", {{-1,-1,5,-1,0,1,0,"1*pLK+1*pSTM"}, {-1,-1,6,-1,0,1,0,"1*pLKJ"}}},
    {"ldp", "x", {{-1,-1,4,-1,0,2,0,"2*pLK"}, PF_ANO}},
    {"ldp", "q", {{-1,-1,7,-1,0,3,0,"2*pLK+1*pSTM"}, {-1,-1,6,-1,0,2,0,"2*pLKJ"}}},
    {"str,stur,strb,strh,sturb,sturh", "wx", {{-1,-1,-1,-1,0,2,0,"1*pLK+1*pDE"}, {-1,-1,-1,-1,0,2,0,"1*pLK+1*pDE"}}},
    {"str,stur", "bhsd", {{-1,-1,-1,-1,0,2,0,"1*pLK+1*pVW"}, {-1,-1,-1,-1,0,2,0,"1*pLK+1*pVW"}}},
    {"str,stur", "q", {{-1,-1,-1,-1,0,4,0,"2*pLK+2*pVW"}, {-1,-1,-1,-1,0,2,0,"1*pLK+1*pVW"}}},
    {"stp", "x", {{-1,-1,-1,-1,0,3,0,"2*pLK+1*pDE"}, {-1,-1,-1,-1,0,2,0,"1*pLK+1*pDE"}}},
    {"stp", "q", {{-1,-1,-1,-1,0,6,0,"4*pLK+2*pVW"}, {-1,-1,-1,-1,0,3,0,"1*pLK+2*pVW"}}},
    PF_A1("fadd,fsub,fabd,fmax,fmin,fmaxnm,fminnm,fabs,fneg,fcsel,fmov,movi,mvni,faddp,fcmgt,fcmge,fcmeq,fcmlt,fcmle", "hsdv", 2, "1*pVW", 2, "1*pVWYZ"),
    PF_A1("fcmp,fcmpe", "*", 2, "1*pV", 2, "1*pV"),
    PF_A1("fmul,fnmul,fmulx", "hsdv", 3, "1*pVW", 3, "1*pVWYZ"),
    {"fmadd,fmsub,fnmadd,fnmsub,fmla,fmls", "hsdv", {{4,4,-1,-1,0,1,0,"1*pVW"}, {2,4,-1,-1,0,1,0,"1*pVWYZ"}}},
    PF_A1("fdiv,fsqrt", "h", 7, "7*pV", 7, "2*pVY"),
    PF_A1("fdiv", "s", 10, "7*pV", 10, "2*pVY"),
    PF_A1("fsqrt", "s", 10, "7*pV", 9, "2*pVY"),
    PF_A1("add,sub,and,orr,eor,bic,orn,cmeq,cmgt,cmge,cmhi,cmhs,cmtst,smax,smin,umax,umin,sabd,uabd,addp,dup,ext,zip1,zip2,uzp1,uzp2,trn1,trn2,rev64,bsl,bit,bif,not,mvn,mov,saddl,uaddl,saddw,uaddw,saddl2,uaddl2,saddw2,uaddw2,xtn,xtn2", "dv", 2, "1*pVW", 2, "1*pVWYZ"),
    PF_A1("shl,sshr,ushr,sshll,ushll,sshll2,ushll2,sxtl,uxtl,sxtl2,uxtl2,shrn,shrn2,sshl,ushl", "dv", 2, "1*pW", 2, "1*pWZ"),
    PF_A1("smull,umull,smull2,umull2", "v", 4, "1*pV", 3, "1*pVY"),
    {"smlal,umlal,smlal2,umlal2,smlsl,umlsl", "v", {{4,4,-1,-1,0,1,0,"1*pV"}, PF_ANO}},
    {"sdot,udot,usdot", "dv", {PF_ANO, {1,3,-1,-1,0,1,0,"1*pVWYZ"}}},
    PF_A1("scvtf,ucvtf,fcvtzs,fcvtzu", "v", 4, "2*pV", 4, "2*pVY"),
    PF_A1("whilelo,whilelt", "p", -1, "", 3, "2*pMN"),
    {"ld1w,ld1d,ld1b,ld1h,ldr", "z", {PF_ANO, {-1,-1,6,-1,0,1,0,"1*pLKJ"}}},
    {"st1w,st1d,st1b,str", "z", {PF_ANO, {-1,-1,-1,-1,0,2,0,"1*pLK+1*pVW"}}},
    {"fadd,fsub", "z", {PF_ANO, {2,2,-1,-1,0,1,0,"1*pVWYZ"}}},
    {"fmul", "z", {PF_ANO, {3,3,-1,-1,0,1,0,"1*pVWYZ"}}},
    {"fmla,fmls,fmad,fmsb,fnmla,fnmls", "z", {PF_ANO, {2,4,-1,-1,0,1,0,"1*pVWYZ"}}},
};
#define PF_NAROW ((int)(sizeof PF_AROW / sizeof PF_AROW[0]))
