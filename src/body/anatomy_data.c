/* ---------- body/anatomy_data.c: medidas publicadas do corpo humano ----------
 * [ANSUR] Gordon et al. 2014, NATICK/TR-15/007, 4082 homens e 1986 mulheres de 17 a 58 anos. A tabela abaixo e regressao nossa sobre os
 *   dados publicos: medida_m = exp(a + b ln(estatura_m) + c ln(massa_kg)); a quarta coluna e o desvio do residuo em ln.
 * [CPSC] Snyder et al. 1977, UM-HSRI-77-17, 2 a 19 anos, medias dos dois sexos, cm.   [CDC] curvas de crescimento de 2000, mediana.
 * [LEVA] de Leva 1996, J Biomech 29:1223.   [ROM] CDC, Normal Joint Range of Motion Study (Soucie et al. 2011).
 * [DEUR] Deurenberg et al. 1991, Br J Nutr 65:105.   [LEE] Lee et al. 2000, Am J Clin Nutr 72:796.   [SIRI] Siri 1961: densidade e gordura.
 * [HOLZ] Holzbaur et al. 2007, J Biomech 40:742, membro superior, 10 adultos.   [HAND] Handsfield et al. 2014, 8 mulheres, pela tabela 2 de
 *   PMC7707470.   [SAT] PMC11869708, gordura subcutanea por ultrassom, milhares de adultos.   Lista completa: docs/body/anatomy.md */
enum { AD_CERVICALEHEIGHT, AD_SUPRASTERNALEHEIGHT, AD_ACROMIALHEIGHT, AD_AXILLAHEIGHT, AD_CHESTHEIGHT, AD_TENTHRIBHEIGHT, AD_WAISTHEIGHTOMPHALION, AD_ILIOCRISTALEHEIGHT, AD_TROCHANTERIONHEIGHT, AD_BUTTOCKHEIGHT, AD_CROTCHHEIGHT, AD_LATERALFEMORALEPICONDYLEHEIGHT, AD_TIBIALHEIGHT, AD_LATERALMALLEOLUSHEIGHT, AD_SITTINGHEIGHT, AD_ACROMIONRADIALELENGTH, AD_RADIALESTYLIONLENGTH, AD_HANDLENGTH, AD_PALMLENGTH, AD_FOOTLENGTH, AD_BALLOFFOOTLENGTH, AD_BIACROMIALBREADTH, AD_BIDELTOIDBREADTH, AD_BICRISTALBREADTH, AD_CHESTBREADTH, AD_WAISTBREADTH, AD_HIPBREADTH, AD_HANDBREADTH, AD_FOOTBREADTHHORIZONTAL, AD_HEELBREADTH, AD_HEADBREADTH, AD_BIZYGOMATICBREADTH, AD_INTERPUPILLARYBREADTH, AD_EARBREADTH, AD_CHESTDEPTH, AD_WAISTDEPTH, AD_BUTTOCKDEPTH, AD_HEADLENGTH, AD_TRAGIONTOPOFHEAD, AD_MENTONSELLIONLENGTH, AD_EARLENGTH, AD_EARPROTRUSION, AD_CHESTCIRCUMFERENCE, AD_WAISTCIRCUMFERENCE, AD_BUTTOCKCIRCUMFERENCE, AD_NECKCIRCUMFERENCE, AD_NECKCIRCUMFERENCEBASE, AD_THIGHCIRCUMFERENCE, AD_LOWERTHIGHCIRCUMFERENCE, AD_CALFCIRCUMFERENCE, AD_ANKLECIRCUMFERENCE, AD_BICEPSCIRCUMFERENCEFLEXED, AD_FOREARMCIRCUMFERENCEFLEXED, AD_WRISTCIRCUMFERENCE, AD_HEADCIRCUMFERENCE, AD_N };
static const float AN_ANSUR[AD_N][2][4] = {      /* [medida][homem, mulher][a, b, c, desvio do residuo] */
    {{-0.2251f, 1.0224f, 0.0149f, 0.007f}, {-0.1958f, 1.0582f, 0.0031f, 0.008f}},  /* cervicaleheight */
    {{-0.3106f, 1.0275f, 0.0215f, 0.008f}, {-0.2929f, 1.0317f, 0.0177f, 0.008f}},  /* suprasternaleheight */
    {{-0.3293f, 1.0387f, 0.0246f, 0.011f}, {-0.2793f, 1.0413f, 0.0144f, 0.010f}},  /* acromialheight */
    {{-0.3222f, 1.1230f, -0.0058f, 0.011f}, {-0.2976f, 1.1246f, -0.0087f, 0.011f}},  /* axillaheight */
    {{-0.3493f, 1.0695f, 0.0005f, 0.014f}, {-0.2924f, 1.1601f, -0.0274f, 0.019f}},  /* chestheight */
    {{-0.5684f, 1.1075f, 0.0131f, 0.018f}, {-0.5189f, 1.1118f, 0.0074f, 0.016f}},  /* tenthribheight */
    {{-0.4466f, 1.2367f, -0.0440f, 0.020f}, {-0.4576f, 1.2733f, -0.0437f, 0.021f}},  /* waistheightomphalion */
    {{-0.5423f, 1.1657f, -0.0123f, 0.020f}, {-0.5881f, 1.1482f, 0.0056f, 0.020f}},  /* iliocristaleheight */
    {{-0.6986f, 1.2315f, -0.0225f, 0.028f}, {-0.7485f, 1.1398f, 0.0058f, 0.027f}},  /* trochanterionheight */
    {{-0.7328f, 1.2211f, -0.0168f, 0.031f}, {-0.8226f, 1.1251f, 0.0218f, 0.030f}},  /* buttockheight */
    {{-0.7158f, 1.2870f, -0.0399f, 0.028f}, {-0.7534f, 1.2944f, -0.0295f, 0.030f}},  /* crotchheight */
    {{-1.3555f, 1.2033f, -0.0074f, 0.028f}, {-1.4024f, 1.1386f, 0.0197f, 0.035f}},  /* lateralfemoralepicondyleheight */
    {{-1.4482f, 1.2649f, -0.0053f, 0.029f}, {-1.4476f, 1.2262f, 0.0055f, 0.030f}},  /* tibialheight */
    {{-3.4579f, 0.7457f, 0.0940f, 0.068f}, {-3.2791f, 0.8668f, 0.0203f, 0.074f}},  /* lateralmalleolusheight */
    {{-0.5618f, 0.7522f, 0.0119f, 0.024f}, {-0.5205f, 0.7474f, 0.0003f, 0.025f}},  /* sittingheight */
    {{-1.7546f, 1.0272f, 0.0186f, 0.031f}, {-1.8445f, 1.0208f, 0.0425f, 0.033f}},  /* acromionradialelength */
    {{-1.9284f, 1.0439f, 0.0051f, 0.040f}, {-2.0609f, 1.0330f, 0.0320f, 0.045f}},  /* radialestylionlength */
    {{-2.2858f, 0.8017f, 0.0428f, 0.037f}, {-2.3576f, 0.7634f, 0.0656f, 0.041f}},  /* handlength */
    {{-2.7949f, 0.6884f, 0.0577f, 0.042f}, {-2.8096f, 0.6893f, 0.0603f, 0.043f}},  /* palmlength */
    {{-1.9920f, 0.7803f, 0.0557f, 0.033f}, {-2.0632f, 0.7775f, 0.0671f, 0.034f}},  /* footlength */
    {{-2.3066f, 0.7703f, 0.0603f, 0.038f}, {-2.3869f, 0.7625f, 0.0740f, 0.037f}},  /* balloffootlength */
    {{-1.6331f, 0.3881f, 0.1208f, 0.035f}, {-1.5807f, 0.5636f, 0.0709f, 0.040f}},  /* biacromialbreadth */
    {{-2.1662f, -0.2139f, 0.3635f, 0.029f}, {-2.2566f, -0.2394f, 0.3743f, 0.031f}},  /* bideltoidbreadth */
    {{-2.4499f, 0.4081f, 0.2094f, 0.046f}, {-2.7458f, 0.0609f, 0.3368f, 0.060f}},  /* bicristalbreadth */
    {{-2.4468f, 0.0172f, 0.2695f, 0.044f}, {-2.6039f, -0.0904f, 0.3173f, 0.048f}},  /* chestbreadth */
    {{-3.5667f, -0.5634f, 0.6220f, 0.049f}, {-3.5786f, -0.6246f, 0.6358f, 0.060f}},  /* waistbreadth */
    {{-2.6434f, -0.0316f, 0.3600f, 0.037f}, {-2.6858f, -0.1565f, 0.4093f, 0.041f}},  /* hipbreadth */
    {{-3.1742f, 0.3479f, 0.1240f, 0.040f}, {-3.1674f, 0.3591f, 0.1052f, 0.041f}},  /* handbreadth */
    {{-3.0840f, 0.3076f, 0.1410f, 0.041f}, {-3.0771f, 0.2323f, 0.1390f, 0.043f}},  /* footbreadthhorizontal */
    {{-3.6600f, -0.0026f, 0.2333f, 0.064f}, {-3.6929f, -0.0020f, 0.2356f, 0.066f}},  /* heelbreadth */
    {{-2.1878f, -0.0996f, 0.0844f, 0.033f}, {-2.1329f, 0.0351f, 0.0483f, 0.034f}},  /* headbreadth */
    {{-2.5659f, -0.1595f, 0.1594f, 0.036f}, {-2.4742f, -0.0554f, 0.1163f, 0.038f}},  /* bizygomaticbreadth */
    {{-3.1583f, 0.0832f, 0.0815f, 0.051f}, {-3.1512f, 0.1406f, 0.0703f, 0.057f}},  /* interpupillarybreadth */
    {{-3.7267f, 0.1449f, 0.0720f, 0.083f}, {-3.7507f, 0.1648f, 0.0624f, 0.082f}},  /* earbreadth */
    {{-3.7264f, -0.6412f, 0.6112f, 0.048f}, {-3.7503f, -0.7732f, 0.6481f, 0.062f}},  /* chestdepth */
    {{-4.6010f, -1.1224f, 0.8535f, 0.068f}, {-4.6079f, -1.3532f, 0.8827f, 0.076f}},  /* waistdepth */
    {{-3.8978f, -0.7182f, 0.6523f, 0.045f}, {-3.8101f, -0.7744f, 0.6483f, 0.048f}},  /* buttockdepth */
    {{-2.0003f, 0.2161f, 0.0600f, 0.032f}, {-2.0151f, 0.2342f, 0.0568f, 0.036f}},  /* headlength */
    {{-2.2581f, 0.1847f, 0.0274f, 0.046f}, {-2.3865f, 0.1663f, 0.0563f, 0.050f}},  /* tragiontopofhead */
    {{-2.5404f, 0.2997f, 0.0613f, 0.051f}, {-2.6285f, 0.2333f, 0.0794f, 0.050f}},  /* mentonsellionlength */
    {{-3.3786f, 0.0875f, 0.1311f, 0.066f}, {-3.2775f, 0.1670f, 0.0880f, 0.063f}},  /* earlength */
    {{-3.8402f, 0.0220f, 0.0123f, 0.130f}, {-3.9412f, 0.2791f, -0.0228f, 0.129f}},  /* earprotrusion */
    {{-1.9247f, -0.4917f, 0.5084f, 0.030f}, {-1.9800f, -0.5704f, 0.5233f, 0.044f}},  /* chestcircumference */
    {{-2.8327f, -0.8234f, 0.7277f, 0.047f}, {-2.7403f, -0.8967f, 0.7186f, 0.055f}},  /* waistcircumference */
    {{-1.8485f, -0.2476f, 0.4519f, 0.025f}, {-1.7784f, -0.2955f, 0.4617f, 0.028f}},  /* buttockcircumference */
    {{-2.2690f, -0.3768f, 0.3510f, 0.037f}, {-2.2794f, -0.2322f, 0.3049f, 0.036f}},  /* neckcircumference */
    {{-2.0364f, -0.1616f, 0.2914f, 0.037f}, {-1.9974f, 0.0371f, 0.2348f, 0.036f}},  /* neckcircumferencebase */
    {{-2.7141f, -0.5382f, 0.5733f, 0.035f}, {-2.6474f, -0.5351f, 0.5757f, 0.036f}},  /* thighcircumference */
    {{-2.7103f, -0.2931f, 0.4462f, 0.036f}, {-2.8288f, -0.3746f, 0.4979f, 0.047f}},  /* lowerthighcircumference */
    {{-2.6050f, -0.3149f, 0.4156f, 0.040f}, {-2.6003f, -0.2390f, 0.4112f, 0.045f}},  /* calfcircumference */
    {{-2.7198f, 0.0586f, 0.2733f, 0.044f}, {-2.6448f, 0.0906f, 0.2533f, 0.054f}},  /* anklecircumference */
    {{-3.1125f, -0.6257f, 0.5485f, 0.051f}, {-3.4800f, -0.7500f, 0.6316f, 0.045f}},  /* bicepscircumferenceflexed */
    {{-2.7006f, -0.1877f, 0.3681f, 0.041f}, {-2.8471f, -0.2062f, 0.3839f, 0.039f}},  /* forearmcircumferenceflexed */
    {{-2.7397f, 0.2551f, 0.1933f, 0.034f}, {-2.7917f, 0.2876f, 0.1867f, 0.034f}},  /* wristcircumference */
    {{-0.9417f, 0.0967f, 0.0750f, 0.024f}, {-0.9116f, 0.1374f, 0.0634f, 0.031f}},  /* headcircumference */
};
static double an_ansur(int d, double female, double H, double M) {
    double r[2]; for (int s = 0; s < 2; s++) { const float *c = AN_ANSUR[d][s]; r[s] = exp(c[0] + c[1] * log(H) + c[2] * log(M)); }
    return an_lerp(r[0], r[1], female);
}
#define AN_NAGE 16
static const double AN_AGE[AN_NAGE] = {2.75, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18.25};
enum { AC_SITTING, AC_HEADHEIGHT, AC_BIDELTOID, AC_HEADCIRC, AC_NECKBREADTH, AC_ACRAD, AC_ARMCIRC, AC_FOREARMCIRC, AC_HANDLEN, AC_CHESTCIRC, AC_WAISTCIRC, AC_HIPCIRC, AC_HIPBREADTH, AC_THIGHCIRC, AC_CALFCIRC, AC_ANKLECIRC, AC_FOOTLEN, AC_N };
static const float AN_CHILD[AC_N][AN_NAGE] = {      /* [CPSC], cm */
    {54.4f, 57.6f, 60.5f, 63.4f, 65.8f, 68.2f, 70.3f, 72.1f, 74.5f, 76.7f, 79.7f, 82.4f, 85.2f, 87.7f, 88.5f, 89.4f},
    {17.3f, 17.9f, 17.9f, 18.4f, 18.7f, 18.8f, 19.0f, 19.5f, 19.9f, 20.0f, 20.3f, 20.6f, 20.8f, 21.3f, 21.2f, 21.4f},
    {24.4f, 25.7f, 26.8f, 28.1f, 29.5f, 30.7f, 32.1f, 33.1f, 34.4f, 35.3f, 36.9f, 38.6f, 39.9f, 41.4f, 42.0f, 43.2f},
    {49.5f, 50.2f, 50.7f, 51.1f, 51.5f, 52.2f, 52.3f, 52.8f, 53.2f, 53.5f, 54.0f, 54.5f, 54.9f, 55.4f, 55.6f, 56.0f},
    {7.1f, 7.5f, 7.7f, 7.9f, 7.9f, 8.3f, 8.3f, 8.4f, 8.7f, 8.8f, 9.1f, 9.4f, 9.4f, 9.7f, 9.9f, 10.2f},
    {16.7f, 17.9f, 19.3f, 20.7f, 22.3f, 23.0f, 24.5f, 25.6f, 26.6f, 27.8f, 29.2f, 30.2f, 30.6f, 31.4f, 31.8f, 31.8f},
    {15.8f, 16.2f, 16.7f, 17.2f, 18.1f, 18.9f, 19.6f, 20.4f, 21.3f, 21.9f, 23.0f, 24.1f, 25.1f, 26.2f, 26.6f, 27.5f},
    {15.7f, 16.0f, 16.6f, 17.0f, 17.7f, 18.5f, 19.1f, 19.6f, 20.5f, 21.0f, 21.9f, 22.9f, 23.7f, 24.6f, 24.8f, 25.7f},
    {10.5f, 11.4f, 12.0f, 12.7f, 13.3f, 13.8f, 14.4f, 15.0f, 15.6f, 16.3f, 16.9f, 17.5f, 17.8f, 18.0f, 17.9f, 18.4f},
    {50.7f, 52.7f, 55.0f, 57.3f, 60.2f, 62.5f, 65.4f, 67.6f, 70.8f, 72.6f, 76.1f, 79.4f, 82.5f, 85.9f, 87.2f, 89.6f},
    {48.1f, 49.3f, 51.1f, 52.0f, 54.9f, 56.8f, 58.8f, 60.9f, 63.4f, 64.8f, 67.1f, 69.2f, 71.0f, 73.2f, 74.2f, 75.9f},
    {51.7f, 53.5f, 56.1f, 58.3f, 61.9f, 65.0f, 67.7f, 70.8f, 74.3f, 76.6f, 81.0f, 84.3f, 88.1f, 90.5f, 91.8f, 93.0f},
    {18.0f, 18.7f, 19.6f, 20.2f, 21.4f, 22.4f, 23.5f, 24.2f, 25.8f, 26.6f, 28.3f, 29.7f, 30.9f, 32.2f, 32.4f, 32.8f},
    {29.1f, 30.9f, 32.5f, 34.0f, 36.4f, 38.5f, 40.3f, 42.1f, 44.5f, 45.6f, 48.0f, 49.9f, 52.1f, 53.5f, 54.4f, 55.3f},
    {20.6f, 21.2f, 22.1f, 23.0f, 24.4f, 25.6f, 26.6f, 27.7f, 28.9f, 29.7f, 31.3f, 32.5f, 33.6f, 34.6f, 34.8f, 35.6f},
    {14.8f, 14.9f, 15.5f, 16.0f, 16.6f, 17.3f, 17.9f, 18.5f, 18.5f, 19.5f, 20.4f, 21.3f, 21.1f, 21.8f, 21.5f, 22.1f},
    {14.7f, 16.1f, 17.0f, 17.9f, 18.9f, 19.8f, 20.8f, 21.6f, 22.4f, 23.2f, 23.9f, 24.6f, 24.8f, 25.1f, 25.0f, 25.5f}};
static double an_child(int k, double age) { double y[AN_NAGE]; for (int i = 0; i < AN_NAGE; i++) y[i] = AN_CHILD[k][i] / 100; return an_tab(AN_AGE, y, AN_NAGE, age); }
/* [CDC] mediana de estatura (cm) e massa (kg) nas idades (meses) 24.5, 36.5, ..., 228.5 */
static const float AN_CDC[2][2][18] = {
    {{86.86f, 95.27f, 102.51f, 109.18f, 115.66f, 122.03f, 128.12f, 133.73f, 138.82f, 143.73f, 149.31f, 156.41f, 164.14f, 170.14f, 173.61f, 175.34f, 176.19f, 176.62f},
     {12.74f, 14.40f, 16.32f, 18.49f, 20.78f, 23.17f, 25.75f, 28.68f, 32.09f, 36.07f, 40.67f, 45.81f, 51.23f, 56.49f, 61.10f, 64.70f, 67.29f, 69.19f}},
    {{85.40f, 94.21f, 101.03f, 107.96f, 115.01f, 121.76f, 127.83f, 133.13f, 138.21f, 144.26f, 151.49f, 157.34f, 160.48f, 161.90f, 162.57f, 162.92f, 163.13f, 163.26f},
     {12.13f, 13.94f, 15.88f, 18.02f, 20.34f, 22.87f, 25.76f, 29.14f, 33.06f, 37.39f, 41.83f, 45.98f, 49.49f, 52.14f, 53.95f, 55.18f, 56.23f, 57.35f}}};
static double an_cdc(int what, double female, double age) {
    double x[18], r[2]; for (int i = 0; i < 18; i++) x[i] = (24.5 + 12 * i) / 12;
    for (int s = 0; s < 2; s++) { double y[18]; for (int i = 0; i < 18; i++) y[i] = AN_CDC[s][what][i]; r[s] = an_tab(x, y, 18, age); }
    return an_lerp(r[0], r[1], female) * (what ? 1 : .01);
}
/* [LEVA] fracao da massa e posicao do centro de massa (fracao do comprimento a partir da ponta proximal), mulher e homem */
enum { AL_HEAD, AL_TRUNK, AL_UPPERARM, AL_FOREARM, AL_HAND, AL_THIGH, AL_SHANK, AL_FOOT, AL_N };
static const float AN_LEVA[AL_N][4] = {{.0668f, .0694f, .5894f, .5976f}, {.4257f, .4346f, .4151f, .4486f}, {.0255f, .0271f, .5754f, .5772f}, {.0138f, .0162f, .4559f, .4574f}, {.0056f, .0061f, .7474f, .7900f}, {.1478f, .1416f, .3612f, .4095f}, {.0481f, .0433f, .4416f, .4459f}, {.0129f, .0137f, .4014f, .4415f}};
/* [ROM] graus, [idade 2-8, 9-19, 20-44, 45-69][mulher, homem] */
enum { AR_HIPEXT, AR_HIPFLEX, AR_KNEEFLEX, AR_KNEEEXT, AR_DORSI, AR_PLANTAR, AR_SHFLEX, AR_ELFLEX, AR_ELEXT, AR_PRON, AR_SUP, AR_N };
static const float AN_ROM[AR_N][4][2] = {
    {{26.2f, 28.3f}, {20.5f, 18.2f}, {18.1f, 17.4f}, {16.7f, 13.5f}}, {{140.8f, 131.1f}, {134.9f, 135.2f}, {133.8f, 130.4f}, {130.8f, 127.2f}},
    {{152.6f, 147.8f}, {142.3f, 142.2f}, {141.9f, 137.7f}, {137.8f, 132.9f}}, {{5.4f, 1.6f}, {2.4f, 1.8f}, {1.6f, 1.0f}, {1.2f, .5f}},
    {{24.8f, 22.8f}, {17.3f, 16.3f}, {13.8f, 12.7f}, {11.6f, 11.9f}}, {{67.1f, 55.8f}, {57.3f, 52.8f}, {62.1f, 54.6f}, {56.5f, 49.4f}},
    {{178.6f, 177.8f}, {171.8f, 170.9f}, {172.0f, 168.8f}, {168.1f, 164.0f}}, {{152.9f, 151.4f}, {149.7f, 148.3f}, {150.0f, 144.6f}, {148.3f, 143.5f}},
    {{6.8f, 2.2f}, {6.4f, 5.3f}, {4.7f, .8f}, {3.6f, -.7f}}, {{84.6f, 79.6f}, {81.2f, 79.8f}, {82.0f, 76.9f}, {80.8f, 77.7f}}, {{93.7f, 86.4f}, {90.0f, 87.8f}, {90.6f, 85.0f}, {87.2f, 82.4f}}};
static double an_rom(int k, double female, double age) {
    static const double X[4] = {5, 14, 32, 57}; double y[4]; for (int i = 0; i < 4; i++) y[i] = an_lerp(AN_ROM[k][i][1], AN_ROM[k][i][0], female);
    return an_tab(X, y, 4, age);
}
/* composicao: gordura prevista [DEUR] (fracao) e musculo esqueletico previsto [LEE] (kg) */
static double an_fatpred(double female, double age, double H, double M) {
    const double bmi = M / (H * H), male = 1 - female, a = 1.20 * bmi + .23 * age - 10.8 * male - 5.4, c = 1.51 * bmi - .70 * age - 3.6 * male + 1.4;
    return an_clamp(an_lerp(c, a, an_smooth(14, 17, age)) / 100, .04, .60);
}
static double an_musclepred(double female, double age, double H, double M, double fat) {
    const double adult = .244 * M + 7.80 * H + 6.6 * (1 - female) - .098 * age - 3.3;
    /* a formula e de adultos; em crianca, fracao da massa magra (escolhida: 0,42 aos 5 anos ate 0,50) */
    const double child = M * (1 - fat) * an_lerp(.42, .50, an_smooth(5, 17, age));
    return fmax(an_lerp(child, adult, an_smooth(16, 20, age)), .2 * M * (1 - fat));
}
