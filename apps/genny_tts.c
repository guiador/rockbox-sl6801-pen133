/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Genny-ES: Fixed-point 16 kHz streaming Spanish Klatt formant synthesizer
 * and musical sonifier for low-memory targets (Smartlink SL6801 / Rockbox).
 *
 * Adapted for Spanish from ogomez92/genny & genny-tts:
 *   - Integer / Q-format arithmetic only (zero float/double, zero malloc)
 *   - Causal 5 ms block streaming (80 samples/block, 320 samples/frame)
 *   - Full Spanish G2P + sinalefa + lenition + Spanish R/RR closures + numbers
 */

#ifdef GENNY_STANDALONE_TEST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define GENNY_IRAM_CODE
#define GENNY_IRAM_DATA
#define GENNY_ALWAYS_INLINE static inline
#else
#include "config.h"
#include "system.h"
#include "kernel.h"
#include <string.h>
#include "string-extra.h"
#define GENNY_IRAM_CODE __attribute__((section(".icode.genny"), noinline, optimize("O2")))
#define GENNY_IRAM_DATA __attribute__((section(".irodata.genny")))
#define GENNY_ALWAYS_INLINE static inline __attribute__((always_inline))
#endif

#include "genny_tts.h"

/* -------------------------------------------------------------------------- */
/* Fixed-point helpers & SRAM lookup tables (Q30 / Q28 / Q20)                 */
/* -------------------------------------------------------------------------- */

#define Q20_ONE   (1 << 20)
#define Q28_ONE   (1 << 28)
#define Q30_ONE   (1 << 30)

#define GENNY_SR        GENNY_SAMPLE_RATE
#define GENNY_BLK       64   /* 5.8 ms @ 11025 Hz (128-sample frame = 2 blocks) */
#define GENNY_TEXT_MAX  512
#define GENNY_MAX_WORDS 48
#define GENNY_MAX_SEGS  96
#define GENNY_MAX_F0PTS 72

GENNY_ALWAYS_INLINE int32_t clamp_i32(int32_t x, int32_t lo, int32_t hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

GENNY_ALWAYS_INLINE int32_t sat_q20(int64_t x)
{
    const int64_t lim = (int64_t)128 * Q20_ONE;
    if (x > lim) return (int32_t)lim;
    if (x < -lim) return (int32_t)(-lim);
    return (int32_t)x;
}

/* sin(pi/2 * i / 256) in Q30 */
static const int32_t GENNY_IRAM_DATA sin_q30_tbl[257] = {
    0, 6588356, 13176464, 19764076, 26350943, 32936819, 39521455, 46104602,
    52686014, 59265442, 65842639, 72417357, 78989349, 85558366, 92124163, 98686491,
    105245103, 111799753, 118350194, 124896179, 131437462, 137973796, 144504935, 151030634,
    157550647, 164064728, 170572633, 177074115, 183568930, 190056834, 196537583, 203010932,
    209476638, 215934457, 222384147, 228825464, 235258165, 241682010, 248096755, 254502159,
    260897982, 267283981, 273659918, 280025552, 286380643, 292724951, 299058239, 305380268,
    311690799, 317989595, 324276419, 330551034, 336813204, 343062693, 349299266, 355522689,
    361732726, 367929144, 374111709, 380280190, 386434353, 392573967, 398698801, 404808624,
    410903207, 416982319, 423045732, 429093217, 435124548, 441139496, 447137835, 453119340,
    459083786, 465030947, 470960600, 476872522, 482766489, 488642281, 494499676, 500338453,
    506158392, 511959275, 517740883, 523502998, 529245404, 534967884, 540670223, 546352205,
    552013618, 557654248, 563273883, 568872310, 574449320, 580004702, 585538248, 591049748,
    596538995, 602005783, 607449906, 612871159, 618269338, 623644239, 628995660, 634323400,
    639627258, 644907034, 650162530, 655393548, 660599890, 665781362, 670937767, 676068911,
    681174602, 686254647, 691308855, 696337036, 701339000, 706314559, 711263525, 716185713,
    721080937, 725949013, 730789757, 735602987, 740388522, 745146182, 749875788, 754577161,
    759250125, 763894504, 768510122, 773096806, 777654384, 782182683, 786681534, 791150767,
    795590213, 799999706, 804379079, 808728167, 813046808, 817334838, 821592095, 825818421,
    830013654, 834177638, 838310216, 842411232, 846480531, 850517961, 854523370, 858496606,
    862437520, 866345964, 870221790, 874064853, 877875009, 881652112, 885396022, 889106597,
    892783698, 896427186, 900036924, 903612776, 907154608, 910662286, 914135678, 917574653,
    920979082, 924348837, 927683790, 930983817, 934248793, 937478595, 940673101, 943832191,
    946955747, 950043650, 953095785, 956112036, 959092290, 962036435, 964944360, 967815955,
    970651112, 973449725, 976211688, 978936898, 981625251, 984276646, 986890984, 989468165,
    992008094, 994510675, 996975812, 999403415, 1001793390, 1004145648, 1006460100, 1008736660,
    1010975242, 1013175761, 1015338134, 1017462281, 1019548121, 1021595575, 1023604567, 1025575020,
    1027506862, 1029400018, 1031254418, 1033069992, 1034846671, 1036584389, 1038283080, 1039942680,
    1041563127, 1043144360, 1044686319, 1046188946, 1047652185, 1049075980, 1050460278, 1051805027,
    1053110176, 1054375676, 1055601479, 1056787540, 1057933813, 1059040255, 1060106826, 1061133483,
    1062120190, 1063066909, 1063973603, 1064840240, 1065666786, 1066453210, 1067199483, 1067905576,
    1068571464, 1069197120, 1069782521, 1070327646, 1070832474, 1071296985, 1071721163, 1072104991,
    1072448455, 1072751542, 1073014240, 1073236540, 1073418433, 1073559913, 1073660973, 1073721611,
    1073741824
};

/* exp(-8.0 * i / 256) in Q30 */
static const int32_t GENNY_IRAM_DATA exp_neg_q30_tbl[257] = {
    1073741824, 1040706261, 1008687096, 977653056, 947573834, 918420052, 890163238, 862775794,
    836230973, 810502851, 785566300, 761396966, 737971244, 715266256, 693259826, 671930464,
    651257337, 631220255, 611799650, 592976553, 574732583, 557049920, 539911296, 523299971,
    507199724, 491594829, 476470046, 461810604, 447602185, 433830914, 420483340, 407546428,
    395007542, 382854438, 371075245, 359658460, 348592932, 337867855, 327472754, 317397477,
    307632183, 298167336, 288993691, 280102290, 271484449, 263131750, 255036038, 247189404,
    239584185, 232212955, 225068513, 218143883, 211432301, 204927213, 198622266, 192511301,
    186588351, 180847631, 175283534, 169890627, 164663642, 159597474, 154687176, 149927952,
    145315154, 140844277, 136510954, 132310953, 128240173, 124294638, 120470494, 116764006,
    113171556, 109689633, 106314838, 103043874, 99873547, 96800761, 93822515, 90935900,
    88138096, 85426372, 82798079, 80250650, 77781597, 75388509, 73069048, 70820950,
    68642018, 66530125, 64483209, 62499269, 60576369, 58712630, 56906232, 55155411,
    53458458, 51813714, 50219573, 48674480, 47176923, 45725442, 44318618, 42955077,
    41633489, 40352561, 39111043, 37907723, 36741425, 35611010, 34515374, 33453448,
    32424194, 31426606, 30459711, 29522564, 28614250, 27733882, 26880601, 26053571,
    25251987, 24475065, 23722047, 22992196, 22284801, 21599169, 20934633, 20290542,
    19666268, 19061200, 18474749, 17906340, 17355420, 16821450, 16303908, 15802290,
    15316105, 14844878, 14388149, 13945472, 13516415, 13100558, 12697497, 12306836,
    11928194, 11561202, 11205501, 10860744, 10526594, 10202725, 9888820, 9584573,
    9289687, 9003873, 8726853, 8458356, 8198120, 7945890, 7701421, 7464473,
    7234816, 7012224, 6796480, 6587374, 6384702, 6188266, 5997873, 5813338,
    5634480, 5461125, 5293104, 5130252, 4972411, 4819426, 4671148, 4527432,
    4388137, 4253129, 4122274, 3995445, 3872518, 3753373, 3637894, 3525967,
    3417485, 3312340, 3210430, 3111655, 3015920, 2923130, 2833194, 2746026,
    2661540, 2579653, 2500285, 2423360, 2348801, 2276536, 2206494, 2138607,
    2072809, 2009036, 1947224, 1887314, 1829248, 1772968, 1718419, 1665549,
    1614306, 1564639, 1516500, 1469842, 1424620, 1380789, 1338306, 1297131,
    1257222, 1218542, 1181051, 1144714, 1109495, 1075359, 1042274, 1010207,
    979126, 949001, 919804, 891504, 864075, 837491, 811724, 786750,
    762544, 739083, 716344, 694304, 672943, 652238, 632171, 612721,
    593870, 575598, 557889, 540725, 524088, 507964, 492335, 477188,
    462506, 448276, 434484, 421117, 408160, 395603, 383431, 371634,
    360200
};

/* Static biquad coefficients at 11025 Hz in Q28: {b0, b1, b2, -a1, -a2} */
static const int32_t GENNY_IRAM_DATA g_hp55_q28[5]     = { 262551283, -525102566, 262551283,  524973568, -256796108 };
static const int32_t GENNY_IRAM_DATA g_fr_hp700_q28[5] = { 202324686, -404649372, 202324686,  388112815, -152750474 };
static const int32_t GENNY_IRAM_DATA g_fr_lp4k9_q28[5] = { 214907387,  429814774, 214907387, -419032599, -172161492 };

/* 350 * fshift Hz lowpass for voicing bar @ 11025 Hz */
static const int32_t GENNY_IRAM_DATA g_vb_lp_q28[GENNY_VOICE_COUNT][5] = {
    { 2556165, 5112329, 2556165, 457845214, -199634417 }, /* CRISP (1.05) */
    { 2334163, 4668326, 2334163, 461557109, -202458304 }, /* MALE  (1.00) */
    { 3078509, 6157019, 3078509, 449638993, -193517574 }, /* FEMALE(1.16) */
    { 2334163, 4668326, 2334163, 461557109, -202458304 }, /* ROBOT (1.00) */
};

/* 3000 * fshift Hz air high-shelf @ 11025 Hz */
static const int32_t GENNY_IRAM_DATA g_shelf_q28[GENNY_VOICE_COUNT][5] = {
    { 400595927,  -2015380, 68733187, -139834056, -59044223 }, /* CRISP  +8 dB */
    { 455710312, -79042885, 80613415, -131342417, -57502970 }, /* MALE  +10 dB */
    { 415493198,  66606341, 73176404, -210903910, -75936576 }, /* FEMALE +10 dB */
    { 368697043, -14395480, 63357775,  -96952074, -52271808 }, /* ROBOT  +6 dB */
};

GENNY_ALWAYS_INLINE int32_t fast_sin_q30(uint32_t phase)
{
    uint32_t q = phase >> 30;
    uint32_t in_q = phase & 0x3FFFFFFFu;
    if (q & 1u)
        in_q = 0x40000000u - in_q;
    uint32_t idx = in_q >> 22;
    uint32_t frac = (in_q >> 6) & 0xFFFFu;
    int32_t y0 = sin_q30_tbl[idx];
    int32_t y1 = sin_q30_tbl[idx + 1];
    int32_t val = y0 + (int32_t)(((int64_t)(y1 - y0) * (int32_t)frac) >> 16);
    return (q >= 2u) ? -val : val;
}

GENNY_ALWAYS_INLINE int32_t fast_cos_q30(uint32_t phase)
{
    return fast_sin_q30(phase + 0x40000000u);
}

/* exp(-x), x in Q16 [0..8.0) -> Q30 */
GENNY_ALWAYS_INLINE int32_t fast_exp_neg_q30(int32_t x_q16)
{
    if (x_q16 <= 0)
        return Q30_ONE;
    uint32_t ux = (uint32_t)x_q16;
    uint32_t idx = ux >> 11; /* 8.0 / 256 = 1/32 = 2048 = 1<<11 */
    if (idx >= 256u)
        return 0;
    uint32_t frac = ux & 0x7FFu;
    int32_t y0 = exp_neg_q30_tbl[idx];
    int32_t y1 = exp_neg_q30_tbl[idx + 1];
    return y0 + (int32_t)(((int64_t)(y1 - y0) * (int32_t)frac) >> 11);
}

/* Convert Hz (int32_t) -> 2^32 * Hz / 11025 (zero division) */
GENNY_ALWAYS_INLINE uint32_t hz_to_phase(int32_t hz)
{
    if (hz <= 0) return 0;
    return (uint32_t)((uint64_t)(uint32_t)hz * 389566ULL);
}

/* Convert bw_hz (int32_t) -> (c * pi * bw / 11025) in Q16 */
GENNY_ALWAYS_INLINE int32_t bw_to_x_q16(int32_t bw_hz, int mult)
{
    int64_t num = (int64_t)bw_hz * (int64_t)mult * 19123LL;
    return (int32_t)((num + 512LL) >> 10);
}

static uint32_t GENNY_IRAM_CODE isqrt32(uint32_t n)
{
    uint32_t res = 0;
    uint32_t bit = 1u << 30;
    while (bit > n)
        bit >>= 2;
    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static uint32_t isqrt64(uint64_t n)
{
    uint64_t res = 0;
    uint64_t bit = (uint64_t)1 << 62;
    while (bit > n)
        bit >>= 2;
    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)res;
}

static void GENNY_IRAM_CODE compute_reson_q28(int32_t f_hz, int32_t bw_hz,
                                            int32_t *A, int32_t *B, int32_t *C)
{
    const int32_t f_lim = (GENNY_SR * 47) / 100; /* 5181 Hz @ 11025 */
    f_hz = clamp_i32(f_hz, 20, f_lim);
    if (bw_hz < 10) bw_hz = 10;

    int32_t exp_full = fast_exp_neg_q30(bw_to_x_q16(bw_hz, 2));
    int32_t exp_half = fast_exp_neg_q30(bw_to_x_q16(bw_hz, 1));
    int32_t cos_w = fast_cos_q30(hz_to_phase(f_hz));

    int32_t c_q28 = -(exp_full >> 2);
    int32_t b_q28 = (int32_t)(((int64_t)exp_half * cos_w) >> 31);
    int32_t a_q28 = Q28_ONE - b_q28 - c_q28;
    if (a_q28 < 1024) a_q28 = 1024;
    *A = a_q28;
    *B = b_q28;
    *C = c_q28;
}

static void GENNY_IRAM_CODE compute_anti_q20(int32_t f_hz, int32_t bw_hz,
                                           int32_t *zp, int32_t *zq, int32_t *zr)
{
    int32_t a_q28, b_q28, c_q28;
    compute_reson_q28(f_hz, bw_hz, &a_q28, &b_q28, &c_q28);
    uint32_t a_q13 = (uint32_t)(a_q28 >> 15);
    if (a_q13 < 8u) a_q13 = 8u;
    /* 1/a in Q20 = (2^31 / a_q13) << 2 (32-bit UDIV!) */
    int32_t zp_val = (int32_t)((0x80000000u / a_q13) << 2);
    *zp = zp_val;
    *zq = -(int32_t)(((int64_t)b_q28 * zp_val) >> 28);
    *zr = -(int32_t)(((int64_t)c_q28 * zp_val) >> 28);
}

static void GENNY_IRAM_CODE compute_bandpass_q28(int32_t fc_hz, int32_t bw_hz,
                                               int32_t *bp0, int32_t *bpna1, int32_t *bpna2)
{
    fc_hz = clamp_i32(fc_hz, 20, (GENNY_SR * 46) / 100); /* 5071 Hz @ 11025 */
    if (bw_hz < 20) bw_hz = 20;
    int32_t q_q12 = (fc_hz << 12) / bw_hz; /* 32-bit SDIV */
    if (q_q12 < 1229) q_q12 = 1229;

    uint32_t w0 = hz_to_phase(fc_hz);
    int32_t sw = fast_sin_q30(w0);
    int32_t cw = fast_cos_q30(w0);
    /* alpha = sw / (2*Q) in Q28: (sw>>2)/q_q12 is Q16, << 11 is Q27 -> wait: (sw_q30>>2)=Q28 / Q12 = Q16, *2^11 = Q27 = 0.5*(sw/Q) in Q28 */
    int32_t alpha_q28 = ((sw >> 2) / q_q12) << 11;

    int32_t a0_q28 = Q28_ONE + alpha_q28;
    uint32_t a0_q15 = (uint32_t)(a0_q28 >> 13);
    uint32_t inv_a0_q16 = 0x80000000u / a0_q15; /* 32-bit UDIV */
    *bp0   = (int32_t)(((int64_t)alpha_q28 * inv_a0_q16) >> 16);
    *bpna1 = (int32_t)(((int64_t)(cw >> 1) * inv_a0_q16) >> 16);
    *bpna2 = -(int32_t)(((int64_t)(Q28_ONE - alpha_q28) * inv_a0_q16) >> 16);
}

/* -------------------------------------------------------------------------- */
/* Phoneme inventory & acoustic tables                                        */
/* -------------------------------------------------------------------------- */

enum phone_kind {
    PK_PAUSE = 0,
    PK_VOWEL,
    PK_STOP,
    PK_FRIC,
    PK_AFFR,
    PK_NASAL,
    PK_LIQUID,
    PK_GLIDE,
    PK_TAP,
    PK_TRILL
};

enum place_id {
    PL_NONE = 0,
    PL_LAB,
    PL_LABD,
    PL_DENT,
    PL_ALV,
    PL_POST,
    PL_VEL
};

enum phone_id {
    PH_PAUSE = 0,
    PH_A, PH_E, PH_I, PH_O, PH_U,
    PH_P, PH_B, PH_T, PH_D, PH_K, PH_G,
    PH_F, PH_TH, PH_S, PH_CH, PH_X,
    PH_M, PH_N, PH_NG,
    PH_L, PH_Y, PH_W,
    PH_BH, PH_DH, PH_GH,
    PH_DX, PH_RR,
    PH_COUNT
};

struct phone_info {
    uint8_t kind;
    uint8_t voiced;
    uint8_t place;
    uint8_t av_q7;    /* default AV scaled by 128 (0 if N/A, 128 = 1.0) */
    uint16_t f[3];    /* vowel/liquid/glide formants F1..F3 */
    uint16_t dur_inh; /* inherent ms */
    uint16_t dur_min; /* minimum ms */
    uint16_t fnz;     /* nasal zero Hz (or 270) */
    int8_t fric_db;   /* 0 if none */
};

#define FNP_HZ 270
#define F4_HZ  3400
#define F5_HZ  4200

static const struct phone_info ph_table[PH_COUNT] = {
    [PH_PAUSE] = { PK_PAUSE, 0, PL_NONE, 0,   {0, 0, 0},          0,   0,  FNP_HZ, 0 },
    [PH_A]     = { PK_VOWEL, 1, PL_NONE, 128, {700, 1300, 2550}, 120, 60, FNP_HZ, 0 },
    [PH_E]     = { PK_VOWEL, 1, PL_NONE, 128, {460, 1850, 2550}, 112, 55, FNP_HZ, 0 },
    [PH_I]     = { PK_VOWEL, 1, PL_NONE, 128, {290, 2250, 2950}, 105, 50, FNP_HZ, 0 },
    [PH_O]     = { PK_VOWEL, 1, PL_NONE, 128, {480,  900, 2450}, 115, 55, FNP_HZ, 0 },
    [PH_U]     = { PK_VOWEL, 1, PL_NONE, 128, {320,  780, 2300}, 108, 50, FNP_HZ, 0 },
    [PH_P]     = { PK_STOP,  0, PL_LAB,  0,   {0, 0, 0},          90, 50, FNP_HZ, 0 },
    [PH_B]     = { PK_STOP,  1, PL_LAB,  0,   {0, 0, 0},          85, 60, FNP_HZ, 0 },
    [PH_T]     = { PK_STOP,  0, PL_ALV,  0,   {0, 0, 0},          75, 50, FNP_HZ, 0 },
    [PH_D]     = { PK_STOP,  1, PL_ALV,  0,   {0, 0, 0},          75, 50, FNP_HZ, 0 },
    [PH_K]     = { PK_STOP,  0, PL_VEL,  0,   {0, 0, 0},          80, 60, FNP_HZ, 0 },
    [PH_G]     = { PK_STOP,  1, PL_VEL,  0,   {0, 0, 0},          80, 60, FNP_HZ, 0 },
    [PH_F]     = { PK_FRIC,  0, PL_LABD, 0,   {0, 0, 0},         100, 80, FNP_HZ, -25 },
    [PH_TH]    = { PK_FRIC,  0, PL_DENT, 0,   {0, 0, 0},          90, 60, FNP_HZ, -27 },
    [PH_S]     = { PK_FRIC,  0, PL_ALV,  0,   {0, 0, 0},         105, 60, FNP_HZ, -14 },
    [PH_CH]    = { PK_AFFR,  0, PL_POST, 0,   {0, 0, 0},         120, 80, FNP_HZ, -11 },
    [PH_X]     = { PK_FRIC,  0, PL_VEL,  0,   {0, 0, 0},         100, 70, FNP_HZ, -15 },
    [PH_M]     = { PK_NASAL, 1, PL_LAB,  28,  {0, 0, 0},          70, 60, 1000,   0 },
    [PH_N]     = { PK_NASAL, 1, PL_ALV,  28,  {0, 0, 0},          60, 50, 1500,   0 },
    [PH_NG]    = { PK_NASAL, 1, PL_VEL,  28,  {0, 0, 0},          95, 60, 2200,   0 },
    [PH_L]     = { PK_LIQUID,1, PL_ALV,  90,  {330, 1050, 2800},  80, 40, FNP_HZ, 0 },
    [PH_Y]     = { PK_GLIDE, 1, PL_NONE, 100, {260, 2070, 3020},  80, 40, FNP_HZ, 0 },
    [PH_W]     = { PK_GLIDE, 1, PL_NONE, 100, {290,  650, 2150},  80, 60, FNP_HZ, 0 },
    [PH_BH]    = { PK_GLIDE, 1, PL_NONE, 79,  {300,  850, 2250},  55, 35, FNP_HZ, 0 },
    [PH_DH]    = { PK_GLIDE, 1, PL_NONE, 79,  {280, 1400, 2550},  55, 35, FNP_HZ, 0 },
    [PH_GH]    = { PK_GLIDE, 1, PL_NONE, 79,  {330, 1350, 2350},  55, 35, FNP_HZ, 0 },
    [PH_DX]    = { PK_TAP,   1, PL_ALV,  109, {0, 0, 0},          28, 22, FNP_HZ, 0 },
    [PH_RR]    = { PK_TRILL, 1, PL_ALV,  109, {0, 0, 0},          95, 75, FNP_HZ, 0 },
};

static const uint16_t locus_tbl[7][3] = {
    [PL_NONE] = { 500, 1500, 2500 },
    [PL_LAB]  = { 220,  850, 2200 },
    [PL_LABD] = { 250, 1100, 2300 },
    [PL_DENT] = { 260, 1400, 2650 },
    [PL_ALV]  = { 240, 1700, 2650 },
    [PL_POST] = { 270, 1900, 2500 },
    [PL_VEL]  = { 250, 1600, 2250 },
};

struct fric_band {
    uint16_t fc;
    uint16_t bw;
    uint8_t gain_q7; /* 128 = 1.0 */
};

struct fric_spec {
    struct fric_band b[3];
    uint8_t bypass_q7;
};

static const struct fric_spec fric_s    = { {{3400,1200,75},  {4200,1500,128}, {4800,1800,80}},  0 };
static const struct fric_spec fric_ch   = { {{2400, 800,128}, {3400,1200, 77}, {4500,1800,45}},  0 };
static const struct fric_spec fric_f    = { {{1800,2200, 38}, {3800,2600, 64}, {4800,2600,51}}, 32 };
static const struct fric_spec fric_th   = { {{2200,2200, 38}, {3800,2600, 64}, {4800,2600,58}}, 38 };
static const struct fric_spec burst_lab = { {{1000,1500, 64}, {2500,2000, 45}, {4400,2400,26}}, 38 };
static const struct fric_spec burst_alv = { {{3200,1200, 77}, {4200,1600,102}, {4800,2000,51}}, 13 };

struct voice_preset {
    uint16_t pitch_hz;
    uint16_t fshift_q10; /* 1024 = 1.0 */
    uint16_t breath_q10;
    uint16_t oq_q10;
    int32_t  tilt_a_q28; /* exp(-2*pi*tilt/11025) */
    uint16_t tilt_scale_q16;
    uint16_t bw_q10;
    uint16_t ring_q10;
    uint8_t  flat_pitch;
    uint16_t out_gain_q10;
    uint32_t tp_q20;
    uint32_t oq_q20;
    uint32_t inv_tp;
    uint32_t inv_tn;
};

static const struct voice_preset GENNY_IRAM_DATA g_presets[GENNY_VOICE_COUNT] = {
    [GENNY_VOICE_CRISP]  = { 140, 1075,  20, 594,  8786267, 46000,  870,   0, 0,  980, 401448, 608256, 5349, 5191 },
    [GENNY_VOICE_MALE]   = { 115, 1024,  82, 635, 15534966, 45000, 1024,   0, 0,  980, 429158, 650240, 5003, 4856 },
    [GENNY_VOICE_FEMALE] = { 205, 1188, 164, 717, 34499960, 44000, 1178,   0, 0, 1040, 484577, 734208, 4431, 4301 },
    [GENNY_VOICE_ROBOT]  = { 105, 1024,   0, 512,  4969337, 46000,  922, 256, 1, 1000, 346030, 524288, 6206, 6023 },
};

/* -------------------------------------------------------------------------- */
/* Text normalization, UTF-8 decoding, Spanish numbers & G2P                  */
/* -------------------------------------------------------------------------- */

static inline bool is_ascii_alpha(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static inline bool is_ascii_digit(unsigned char c)
{
    return (c >= '0' && c <= '9');
}

/* Decode one UTF-8 character; map Spanish letters/accents into compact code. */
enum es_ch {
    ES_NONE = 0,
    ES_A = 'a', ES_B, ES_C, ES_D, ES_E, ES_F, ES_G, ES_H, ES_I, ES_J,
    ES_K, ES_L, ES_M, ES_N, ES_O, ES_P, ES_Q, ES_R, ES_S, ES_T,
    ES_U, ES_V, ES_W, ES_X, ES_Y, ES_Z,
    ES_AA = 128, /* á */
    ES_EE,       /* é */
    ES_II,       /* í */
    ES_OO,       /* ó */
    ES_UU,       /* ú */
    ES_UD,       /* ü */
    ES_NY,       /* ñ */
};

static uint32_t utf8_next_cp(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = s[0];
    if (c == 0) return 0;
    if (c < 0x80) {
        *p = (const char *)(s + 1);
        return c;
    }
    if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        *p = (const char *)(s + 2);
        return ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu);
    }
    if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *p = (const char *)(s + 3);
        return ((c & 0x0Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
    }
    if ((c & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 &&
        (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        *p = (const char *)(s + 4);
        return ((c & 0x07u) << 18) | ((uint32_t)(s[1] & 0x3Fu) << 12) |
               ((uint32_t)(s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu);
    }
    *p = (const char *)(s + 1);
    return c;
}

static unsigned char cp_to_es(uint32_t cp, bool *is_upper)
{
    if (is_upper) *is_upper = false;
    if (cp >= 'A' && cp <= 'Z') {
        if (is_upper) *is_upper = true;
        return (unsigned char)(cp + 32);
    }
    if (cp >= 'a' && cp <= 'z')
        return (unsigned char)cp;
    switch (cp) {
    case 0x00C1: if (is_upper) *is_upper = true; /* fall through */
    case 0x00E1: return ES_AA;
    case 0x00C9: if (is_upper) *is_upper = true; /* fall through */
    case 0x00E9: return ES_EE;
    case 0x00CD: if (is_upper) *is_upper = true; /* fall through */
    case 0x00ED: return ES_II;
    case 0x00D3: if (is_upper) *is_upper = true; /* fall through */
    case 0x00F3: return ES_OO;
    case 0x00DA: if (is_upper) *is_upper = true; /* fall through */
    case 0x00FA: return ES_UU;
    case 0x00DC: if (is_upper) *is_upper = true; /* fall through */
    case 0x00FC: return ES_UD;
    case 0x00D1: if (is_upper) *is_upper = true; /* fall through */
    case 0x00F1: return ES_NY;
    default: return 0;
    }
}

static bool es_is_vowel(unsigned char ch)
{
    switch (ch) {
    case 'a': case 'e': case 'i': case 'o': case 'u':
    case ES_AA: case ES_EE: case ES_II: case ES_OO: case ES_UU: case ES_UD:
        return true;
    default:
        return false;
    }
}

static bool es_is_accented(unsigned char ch)
{
    return ch == ES_AA || ch == ES_EE || ch == ES_II || ch == ES_OO || ch == ES_UU;
}

static uint8_t es_vowel_phone(unsigned char ch)
{
    switch (ch) {
    case 'a': case ES_AA: return PH_A;
    case 'e': case ES_EE: return PH_E;
    case 'i': case ES_II: return PH_I;
    case 'o': case ES_OO: return PH_O;
    default:              return PH_U;
    }
}

static const char * const es_letters[26] = {
    "a", "be", "ce", "de", "e", "efe", "ge", "hache", "i", "jota", "ka", "ele",
    "eme", "ene", "o", "pe", "cu", "erre", "ese", "te", "u", "uve",
    "uve doble", "equis", "ye", "zeta"
};

static const char * const es_func_words[] = {
    "el", "la", "los", "las", "lo", "le", "les", "de", "del", "a", "al",
    "en", "con", "por", "para", "sin", "sobre", "tras", "hasta", "desde",
    "entre", "hacia", "y", "o", "u", "que", "se", "su", "sus", "mi", "mis",
    "tu", "tus", "te", "me", "nos", "un", "una", "unos", "unas", "es", "son"
};

/* Common technical / Rockbox terms mapped to clean Spanish phonetics */
struct tech_map { const char *src; const char *es; };
static const struct tech_map g_tech_words[] = {
    { "rockbox",   "rokbox" },
    { "bluetooth", "blutuz" },
    { "play",      "plei" },
    { "stop",      "estop" },
    { "pause",     "pausa" },
    { "rec",       "rek" },
    { "usb",       "u ese be" },
    { "sbc",       "ese be ce" },
    { "a2dp",      "a dos de pe" },
    { "avrcp",     "a uve erre ce pe" },
    { "hfp",       "hache efe pe" },
    { "wav",       "guav" },
    { "mp3",       "eme pe tres" },
    { "aac",       "a a ce" },
    { "flac",      "flak" },
    { "opus",      "opus" },
    { "ogg",       "og" },
    { "wma",       "uve doble eme a" },
    { "aiff",      "a i efe efe" },
    { "speex",     "espix" },
    { "eq",        "ecualizador" },
    { "wps",       "reproductor" },
    { "sbs",       "barra de estado" },
    { "ok",        "okey" },
    { "off",       "apagado" },
    { "on",        "encendido" },
    { "khz",       "kilohercios" },
    { "mhz",       "megahercios" },
    { "ghz",       "gigahercios" },
    { "hz",        "hercios" },
    { "db",        "decibelios" },
    { "kbps",      "kilobits por segundo" },
    { "mb",        "megabytes" },
    { "gb",        "gigabytes" },
    { "kb",        "kilobytes" },
    { "tb",        "terabytes" },
    { "ms",        "milisegundos" },
    { "mah",       "miliamperios hora" },
    { "cfg",       "configuración" },
    { "txt",       "texto" },
    { "m3u",       "lista eme tres u" },
    { "m3u8",      "lista eme tres u ocho" },
    { "genny",     "yeni" },
    { "tts",       "te te ese" },
    { "boot",      "arranque" },
    { "root",      "raíz" },
    { "debug",     "depuración" },
    { "reset",     "reinicio" },
};

/* -------------------------------------------------------------------------- */
/* Synthesizer state (BSS ~7 KiB total)                                       */
/* -------------------------------------------------------------------------- */

struct ph_pair {
    uint8_t ph;
    uint8_t st; /* 0 unstressed, 1 primary */
};

struct word_item {
    uint8_t start_seg;
    uint8_t count;
    uint8_t is_letter;
    uint8_t is_func;
    uint8_t linked;
};

struct genny_seg {
    uint8_t  ph;
    uint8_t  st;
    uint8_t  final_syl;
    uint8_t  wstart;
    uint8_t  wend;
    uint8_t  is_func;
    uint8_t  is_letter;
    uint8_t  linked;
    int32_t  s_us;
    int32_t  e_us;
    int32_t  t1_us;
    int32_t  t2_us;
    int32_t  head_us;
    int32_t  post_us;
    int32_t  burst_us;
    uint8_t  head_asp_q7; /* 128 = 1.0 */
    uint8_t  burst_amp_q7;
    int16_t  tgt[10]; /* F1..F5, B1..B5 */
};

struct trk_curve {
    uint8_t n;
    int32_t t[20];
    int32_t v[20]; /* Q10 for amps/ratios, Hz for B1ADD/FNZ/FR */
};

struct seg_tracks {
    int32_t prev_t[6], prev_v[6];
    int32_t next_t[6], next_v[6];
    struct trk_curve c[6]; /* 0:AV, 1:AH, 2:AF, 3:AVB, 4:B1ADD, 5:FNZ */
    int32_t fr_f[3], fr_b[3], fr_g_q7[3], fr_byp_q7;
    uint8_t has_fr;
};

struct f0_pt {
    int32_t t_us;
    int32_t f0_q8;
};

struct genny_state {
    struct genny_tts_cfg cfg;

    /* Chunking buffer */
    char    text[GENNY_TEXT_MAX];
    int     text_len;
    int     text_pos;

    /* Active mode: 0=idle, 1=tts, 2=tone */
    uint8_t mode;
    uint8_t end_punct;

    /* Sonifier tone state */
    uint16_t tone_f1;
    uint16_t tone_f2;
    int32_t  tone_total;
    int32_t  tone_pos;
    uint32_t tone_ph;

    /* Segment & track timeline */
    struct genny_seg segs[GENNY_MAX_SEGS];
    int     num_segs;
    int     cur_seg;
    int32_t total_us;
    int32_t cur_us;
    struct seg_tracks trk;
    int32_t cur_fr_f[3], cur_fr_b[3], cur_fr_g[3], cur_fr_byp;

    /* F0 contour */
    struct f0_pt f0_pts[GENNY_MAX_F0PTS];
    int     num_f0pts;
    int32_t f0_sm_q8;
    int32_t fm_sm[10];

    /* Continuous DSP filter state across blocks/chunks */
    uint32_t glot_ph;
    uint32_t rng_state;
    int32_t  tilt_y1;
    int32_t  asp_prev;
    int32_t  ry1[7], ry2[7]; /* 0:nas_p, 1..5:F5..F1, 6:hp4900 */
    int32_t  zx1, zx2;
    int32_t  sx1, sx2, sy1, sy2;
    int32_t  bx1[3], bx2[3], by1[3], by2[3];
    int32_t  fr_hx1, fr_hx2, fr_hy1, fr_hy2;
    int32_t  fr_lx1, fr_lx2, fr_ly1, fr_ly2;
    int32_t  vb_x1, vb_x2, vb_y1, vb_y2;
    int32_t  vb_x1b, vb_x2b, vb_y1b, vb_y2b;
    int32_t  hp55_x1, hp55_x2, hp55_y1, hp55_y2;
    int32_t  ref_est_q20;
    uint32_t ring_ph;

    /* Scratch working buffers */
    int32_t exc_buf[GENNY_BLK];
    int32_t flow_buf[GENNY_BLK];
    int32_t out_buf[GENNY_BLK];
    int16_t pcm_rem[GENNY_BLK];
    int     pcm_rem_off;
    int     pcm_rem_len;
};

static struct genny_state g;

GENNY_ALWAYS_INLINE uint32_t rng_next_u32(void)
{
    uint32_t x = g.rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g.rng_state = x ? x : 0x6d2b79f5u;
    return g.rng_state;
}

/* Uniform noise in Q20 [-1.0, +1.0) */
GENNY_ALWAYS_INLINE int32_t rng_uni_q20(void)
{
    int32_t v = (int32_t)(rng_next_u32() >> 11) - Q20_ONE; /* [-2^20, 2^20) */
    return v;
}

/* -------------------------------------------------------------------------- */
/* Number -> Spanish words                                                    */
/* -------------------------------------------------------------------------- */

static void append_str(char *dst, int *pos, int cap, const char *s)
{
    int p = *pos;
    if (p > 0 && p < cap - 1 && dst[p - 1] != ' ' && *s && *s != ' ')
        dst[p++] = ' ';
    while (*s && p < cap - 1)
        dst[p++] = *s++;
    dst[p] = '\0';
    *pos = p;
}

static void num_to_es_999(int n, char *dst, int *pos, int cap)
{
    static const char * const u_1_29[] = {
        "", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve",
        "diez", "once", "doce", "trece", "catorce", "quince", "dieciséis", "diecisiete",
        "dieciocho", "diecinueve", "veinte", "veintiuno", "veintidós", "veintitrés",
        "veinticuatro", "veinticinco", "veintiséis", "veintisiete", "veintiocho", "veintinueve"
    };
    static const char * const tens[] = {
        "", "", "", "treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta", "noventa"
    };
    static const char * const hund[] = {
        "", "ciento", "doscientos", "trescientos", "cuatrocientos",
        "quinientos", "seiscientos", "setecientos", "ochocientos", "novecientos"
    };
    if (n == 100) {
        append_str(dst, pos, cap, "cien");
        return;
    }
    int c = n / 100;
    int r = n % 100;
    if (c > 0)
        append_str(dst, pos, cap, hund[c]);
    if (r == 0)
        return;
    if (r < 30) {
        append_str(dst, pos, cap, u_1_29[r]);
    } else {
        append_str(dst, pos, cap, tens[r / 10]);
        if (r % 10) {
            append_str(dst, pos, cap, "y");
            append_str(dst, pos, cap, u_1_29[r % 10]);
        }
    }
}

static void num_to_es(uint64_t n, char *dst, int *pos, int cap)
{
    if (n == 0) {
        append_str(dst, pos, cap, "cero");
        return;
    }
    if (n >= 1000000ULL) {
        uint64_t m = n / 1000000ULL;
        n %= 1000000ULL;
        if (m == 1)
            append_str(dst, pos, cap, "un millón");
        else {
            num_to_es(m, dst, pos, cap);
            append_str(dst, pos, cap, "millones");
        }
    }
    if (n >= 1000ULL) {
        uint64_t k = n / 1000ULL;
        n %= 1000ULL;
        if (k != 1) {
            int rem_pos = *pos;
            num_to_es_999((int)k, dst, pos, cap);
            /* Replace trailing "uno" with "un" before "mil" */
            if (*pos >= rem_pos + 3 && !strncmp(dst + *pos - 3, "uno", 3)) {
                (*pos)--;
                dst[*pos] = '\0';
            }
        }
        append_str(dst, pos, cap, "mil");
    }
    if (n > 0)
        num_to_es_999((int)n, dst, pos, cap);
}

/* -------------------------------------------------------------------------- */
/* G2P Spanish + lexical normalization                                        */
/* -------------------------------------------------------------------------- */

static bool eq_ascii_ci(const char *a, int len, const char *b)
{
    int i;
    for (i = 0; i < len && b[i]; i++) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (ca != cb) return false;
    }
    return i == len && b[i] == '\0';
}

static const char *lookup_tech_word(const char *w, int len)
{
    for (unsigned i = 0; i < sizeof(g_tech_words) / sizeof(g_tech_words[0]); i++) {
        if (eq_ascii_ci(w, len, g_tech_words[i].src))
            return g_tech_words[i].es;
    }
    return NULL;
}

static bool is_es_func_word(const char *w, int len)
{
    for (unsigned i = 0; i < sizeof(es_func_words) / sizeof(es_func_words[0]); i++) {
        if (eq_ascii_ci(w, len, es_func_words[i]))
            return true;
    }
    return false;
}

struct g2p_item {
    uint8_t ph;
    uint8_t is_v;
    uint8_t acc;
};

static int g2p_es_word(const unsigned char *w, int n, bool seseo, struct ph_pair *out, int cap)
{
    struct g2p_item it[64];
    int m = 0;
    for (int i = 0; i < n && m < 62; i++) {
        unsigned char c = w[i];
        unsigned char nx = (i + 1 < n) ? w[i + 1] : 0;
        if (es_is_vowel(c)) {
            it[m++] = (struct g2p_item){ es_vowel_phone(c), 1, es_is_accented(c) ? 1 : 0 };
        } else if (c == 'c' && nx == 'h') {
            it[m++] = (struct g2p_item){ PH_CH, 0, 0 }; i++;
        } else if (c == 'l' && nx == 'l') {
            it[m++] = (struct g2p_item){ PH_Y, 0, 0 }; i++;
        } else if (c == 'r' && nx == 'r') {
            it[m++] = (struct g2p_item){ PH_RR, 0, 0 }; i++;
        } else if (c == 'r') {
            uint8_t p = (i == 0 || w[i - 1] == 'n' || w[i - 1] == 'l' || w[i - 1] == 's') ? PH_RR : PH_DX;
            it[m++] = (struct g2p_item){ p, 0, 0 };
        } else if (c == 'q' && nx == 'u') {
            it[m++] = (struct g2p_item){ PH_K, 0, 0 }; i++;
        } else if (c == 'g' && nx == 'u' && i + 2 < n &&
                   (w[i + 2] == 'e' || w[i + 2] == ES_EE || w[i + 2] == 'i' || w[i + 2] == ES_II)) {
            it[m++] = (struct g2p_item){ PH_G, 0, 0 }; i++;
        } else if (c == 'g' && nx == ES_UD) {
            it[m++] = (struct g2p_item){ PH_G, 0, 0 };
            it[m++] = (struct g2p_item){ PH_W, 0, 0 };
            i++;
        } else if (c == 'g') {
            bool soft = (nx == 'e' || nx == ES_EE || nx == 'i' || nx == ES_II);
            it[m++] = (struct g2p_item){ soft ? PH_X : PH_G, 0, 0 };
        } else if (c == 'c') {
            bool soft = (nx == 'e' || nx == ES_EE || nx == 'i' || nx == ES_II);
            it[m++] = (struct g2p_item){ soft ? (seseo ? PH_S : PH_TH) : PH_K, 0, 0 };
        } else if (c == 'z') {
            it[m++] = (struct g2p_item){ seseo ? PH_S : PH_TH, 0, 0 };
        } else if (c == 'j') {
            it[m++] = (struct g2p_item){ PH_X, 0, 0 };
        } else if (c == 'h') {
            /* silent */
        } else if (c == 'b' || c == 'v') {
            it[m++] = (struct g2p_item){ PH_B, 0, 0 };
        } else if (c == ES_NY) {
            it[m++] = (struct g2p_item){ PH_N, 0, 0 };
            it[m++] = (struct g2p_item){ PH_Y, 0, 0 };
        } else if (c == 'x') {
            it[m++] = (struct g2p_item){ PH_K, 0, 0 };
            it[m++] = (struct g2p_item){ PH_S, 0, 0 };
        } else if (c == 'y') {
            if (n == 1 || i == n - 1 || !es_is_vowel(nx))
                it[m++] = (struct g2p_item){ PH_I, 1, 0 };
            else
                it[m++] = (struct g2p_item){ PH_Y, 0, 0 };
        } else if (c == 'w') {
            it[m++] = (struct g2p_item){ PH_W, 0, 0 };
        } else if (c == 'k') {
            it[m++] = (struct g2p_item){ PH_K, 0, 0 };
        } else if (c == 'd') {
            it[m++] = (struct g2p_item){ PH_D, 0, 0 };
        } else if (c == 'f') {
            it[m++] = (struct g2p_item){ PH_F, 0, 0 };
        } else if (c == 'l') {
            it[m++] = (struct g2p_item){ PH_L, 0, 0 };
        } else if (c == 'm') {
            it[m++] = (struct g2p_item){ PH_M, 0, 0 };
        } else if (c == 'n') {
            it[m++] = (struct g2p_item){ PH_N, 0, 0 };
        } else if (c == 'p') {
            it[m++] = (struct g2p_item){ PH_P, 0, 0 };
        } else if (c == 's') {
            it[m++] = (struct g2p_item){ PH_S, 0, 0 };
        } else if (c == 't') {
            it[m++] = (struct g2p_item){ PH_T, 0, 0 };
        }
    }

    int v_count = 0;
    for (int j = 0; j < m; j++)
        if (it[j].is_v) v_count++;

    for (int j = 0; j < m; j++) {
        if (it[j].is_v && (it[j].ph == PH_I || it[j].ph == PH_U) && !it[j].acc) {
            bool nxt_v = (j + 1 < m) && it[j + 1].is_v;
            bool prv_v = (j > 0) && it[j - 1].is_v;
            if ((nxt_v || prv_v) && v_count > 1) {
                it[j].ph = (it[j].ph == PH_I) ? PH_Y : PH_W;
                it[j].is_v = 0;
                v_count--;
            }
        }
    }

    int nuclei[32];
    int nn = 0;
    int stressed = -1;
    for (int j = 0; j < m && nn < 32; j++) {
        if (it[j].is_v) {
            if (it[j].acc) stressed = j;
            nuclei[nn++] = j;
        }
    }
    if (stressed < 0 && nn > 0) {
        unsigned char last = w[n - 1];
        if (last == ES_NY) last = 'n';
        if (nn >= 2 && (es_is_vowel(last) || last == 'n' || last == 's'))
            stressed = nuclei[nn - 2];
        else
            stressed = nuclei[nn - 1];
    }

    int out_n = 0;
    for (int j = 0; j < m && out_n < cap; j++) {
        out[out_n].ph = it[j].ph;
        out[out_n].st = (it[j].is_v && j == stressed) ? 1 : 0;
        out_n++;
    }
    return out_n;
}

/* -------------------------------------------------------------------------- */
/* Phrase parser -> segments -> durations -> coarticulated targets -> F0      */
/* -------------------------------------------------------------------------- */

static void add_pause_seg(int32_t dur_ms)
{
    if (g.num_segs >= GENNY_MAX_SEGS) return;
    struct genny_seg *sg = &g.segs[g.num_segs++];
    memset(sg, 0, sizeof(*sg));
    sg->ph = PH_PAUSE;
    sg->s_us = dur_ms * 1000; /* temporary store raw ms/us before _durations */
    sg->e_us = sg->s_us;
}

static bool add_word_from_raw(const char *w_utf8, int w_len, bool single_word,
                              bool force_spell, bool allow_func)
{
    unsigned char es_w[64];
    int n = 0;
    bool all_upper = true;
    int alpha_cnt = 0;
    const char *p = w_utf8;
    const char *end = w_utf8 + w_len;

    while (p < end && n < 63) {
        bool up = false;
        uint32_t cp = utf8_next_cp(&p);
        unsigned char ec = cp_to_es(cp, &up);
        if (ec) {
            es_w[n++] = ec;
            alpha_cnt++;
            if (!up) all_upper = false;
        }
    }
    if (n == 0) return true;

    const char *tech = lookup_tech_word(w_utf8, w_len);
    if (tech && !force_spell) {
        /* Expand tech phrase recursively */
        const char *tp = tech;
        while (*tp) {
            while (*tp == ' ') tp++;
            const char *s0 = tp;
            while (*tp && *tp != ' ') tp++;
            if (tp > s0)
                if (!add_word_from_raw(s0, (int)(tp - s0), false, false, false))
                    return false;
        }
        return true;
    }

    if (force_spell || (alpha_cnt == 1 && (single_word || all_upper)) ||
        (all_upper && alpha_cnt >= 2 && alpha_cnt <= 4)) {
        for (int i = 0; i < n; i++) {
            unsigned char ec = es_w[i];
            const char *lname = (ec >= 'a' && ec <= 'z') ? es_letters[ec - 'a']
                              : (ec == ES_NY) ? "eñe" : NULL;
            if (!lname) continue;
            const char *lp = lname;
            while (*lp) {
                while (*lp == ' ') lp++;
                const char *s0 = lp;
                while (*lp && *lp != ' ') lp++;
                if (lp > s0) {
                    struct ph_pair phs[16];
                    int k = g2p_es_word((const unsigned char *)s0, (int)(lp - s0),
                                        g.cfg.seseo, phs, 16);
                    if (g.num_segs + k >= GENNY_MAX_SEGS - 2) return false;
                    for (int j = 0; j < k; j++) {
                        struct genny_seg *sg = &g.segs[g.num_segs++];
                        memset(sg, 0, sizeof(*sg));
                        sg->ph = phs[j].ph;
                        sg->st = phs[j].st;
                        sg->is_letter = 1;
                        sg->wstart = (j == 0);
                        sg->wend = (j == k - 1);
                    }
                }
            }
            if (i + 1 < n)
                add_pause_seg(70);
        }
        return true;
    }

    struct ph_pair phs[64];
    int k = g2p_es_word(es_w, n, g.cfg.seseo, phs, 64);
    if (k == 0) return true;
    if (g.num_segs + k >= GENNY_MAX_SEGS - 2) return false;

    bool func = allow_func && !single_word && !all_upper && is_es_func_word(w_utf8, w_len);
    for (int j = 0; j < k; j++) {
        struct genny_seg *sg = &g.segs[g.num_segs++];
        memset(sg, 0, sizeof(*sg));
        sg->ph = phs[j].ph;
        sg->st = (func || (n == 1 && es_w[0] == 'y')) ? 0 : phs[j].st;
        sg->is_func = func ? 1 : 0;
        sg->wstart = (j == 0);
        sg->wend = (j == k - 1);
    }
    return true;
}

static bool add_number_str(const char *num_s, int len)
{
    uint64_t val = 0;
    for (int i = 0; i < len; i++) {
        if (val > 999999999ULL) break;
        val = val * 10 + (uint64_t)(num_s[i] - '0');
    }
    char words[192];
    int pos = 0;
    words[0] = '\0';
    num_to_es(val, words, &pos, sizeof(words));
    const char *p = words;
    while (*p) {
        while (*p == ' ') p++;
        const char *s0 = p;
        while (*p && *p != ' ') p++;
        if (p > s0)
            if (!add_word_from_raw(s0, (int)(p - s0), false, false, false))
                return false;
    }
    return true;
}

static void connect_es_segs(void)
{
    /* Sinalefa across adjacent word-boundary vowels + soft b/d/g lenition */
    int i = 0;
    while (i < g.num_segs - 1) {
        struct genny_seg *a = &g.segs[i];
        struct genny_seg *b = &g.segs[i + 1];
        if (a->ph != PH_PAUSE && b->ph != PH_PAUSE &&
            a->wend && b->wstart && !a->is_letter && !b->is_letter &&
            ph_table[a->ph].kind == PK_VOWEL && ph_table[b->ph].kind == PK_VOWEL) {
            if (a->ph == b->ph) {
                if (b->st > a->st) a->st = b->st;
                a->linked = 1;
                /* Delete segment i+1, mark i+2 as wstart if needed */
                for (int j = i + 1; j < g.num_segs - 1; j++)
                    g.segs[j] = g.segs[j + 1];
                g.num_segs--;
                if (i + 1 < g.num_segs && g.segs[i + 1].ph != PH_PAUSE)
                    g.segs[i + 1].wstart = 1;
                a->wend = 1;
                continue;
            } else if ((a->ph == PH_I || a->ph == PH_U) && a->st == 0) {
                a->ph = (a->ph == PH_I) ? PH_Y : PH_W;
            } else if ((b->ph == PH_I || b->ph == PH_U) && b->st == 0 &&
                       i + 2 < g.num_segs && g.segs[i + 2].ph != PH_PAUSE &&
                       !g.segs[i + 2].wstart && ph_table[g.segs[i + 2].ph].kind != PK_VOWEL) {
                b->ph = (b->ph == PH_I) ? PH_Y : PH_W;
            } else {
                a->linked = 1;
            }
        }
        i++;
    }

    uint8_t prev = PH_PAUSE;
    for (int k = 0; k < g.num_segs; k++) {
        uint8_t p = g.segs[k].ph;
        if (p == PH_PAUSE) {
            prev = PH_PAUSE;
            continue;
        }
        if (!g.segs[k].is_letter && (p == PH_B || p == PH_D || p == PH_G)) {
            bool hard = (prev == PH_PAUSE || prev == PH_M || prev == PH_N || prev == PH_NG ||
                         (p == PH_D && prev == PH_L));
            bool word_final_d = (p == PH_D && g.segs[k].wend && !g.segs[k].wstart);
            if (!hard || word_final_d) {
                p = (p == PH_B) ? PH_BH : (p == PH_D) ? PH_DH : PH_GH;
                g.segs[k].ph = p;
            }
        }
        prev = p;
    }
}

static void compute_durations_and_targets(void)
{
    int rate_pct = clamp_i32(g.cfg.rate_pct, 75, 250);
    /* Convert rate_pct to stretch_q10 = 1024 * 100 / rate_pct */
    int32_t stretch_q10 = (1024 * 100) / rate_pct;
    /* sqrt(rate) approx in Q10 for VOT scaling */
    int32_t inv_sqrt_rate_q10 = (int32_t)(10240ULL / isqrt64((uint64_t)rate_pct));

    /* Citation lengthening for single-word utterances */
    int word_starts = 0;
    for (int i = 0; i < g.num_segs; i++)
        if (g.segs[i].ph != PH_PAUSE && g.segs[i].wstart) word_starts++;
    int32_t citation_q10 = (word_starts <= 1) ? 1178 : 1024; /* 1.15 : 1.0 */

    /* Final-syllable marking from last vowel to end */
    int last_v = -1;
    for (int i = 0; i < g.num_segs; i++)
        if (ph_table[g.segs[i].ph].kind == PK_VOWEL) last_v = i;
    if (last_v >= 0) {
        for (int i = last_v; i < g.num_segs; i++)
            if (g.segs[i].ph != PH_PAUSE) g.segs[i].final_syl = 1;
    }
    for (int i = 0; i < g.num_segs; i++) {
        if (g.segs[i].is_letter && ph_table[g.segs[i].ph].kind == PK_VOWEL && g.segs[i].st > 0)
            g.segs[i].final_syl = 1;
    }

    for (int i = 0; i < g.num_segs; i++) {
        struct genny_seg *sg = &g.segs[i];
        if (sg->ph == PH_PAUSE) {
            int32_t ms_q10 = (sg->s_us / 1000) * stretch_q10;
            sg->e_us = ms_q10; /* temporarily holds duration in us? Better: dur_us = (sg->s_us/1000)*stretch_q10*1000/1024 */
            sg->e_us = (int32_t)(((int64_t)(sg->s_us / 1000) * stretch_q10 * 1000LL) >> 10);
            continue;
        }
        const struct phone_info *pi = &ph_table[sg->ph];
        int32_t pct_q10 = 1024;
        const struct genny_seg *nxt = (i + 1 < g.num_segs && g.segs[i + 1].ph != PH_PAUSE) ? &g.segs[i + 1] : NULL;
        const struct genny_seg *prv = (i > 0 && g.segs[i - 1].ph != PH_PAUSE) ? &g.segs[i - 1] : NULL;
        bool same_word_next = (nxt && !nxt->wstart);

        if (pi->kind == PK_VOWEL) {
            if (sg->st == 0)
                pct_q10 = (pct_q10 * 737) >> 10; /* * 0.72 */
            else if (!sg->final_syl)
                pct_q10 = (pct_q10 * 819) >> 10; /* * 0.80 */
            if (sg->is_func)
                pct_q10 = (pct_q10 * 768) >> 10; /* * 0.75 */
            if (sg->linked)
                pct_q10 = (pct_q10 * 717) >> 10; /* * 0.70 */
            if (sg->final_syl)
                pct_q10 = (pct_q10 * 1485) >> 10; /* * 1.45 */
            if (same_word_next) {
                uint8_t nk = ph_table[nxt->ph].kind;
                if ((nk == PK_STOP || nk == PK_AFFR || nk == PK_FRIC) && !ph_table[nxt->ph].voiced)
                    pct_q10 = (pct_q10 * 840) >> 10; /* * 0.82 */
                else if (sg->final_syl && nk != PK_VOWEL && nk != PK_LIQUID && nk != PK_GLIDE)
                    pct_q10 = (pct_q10 * 1147) >> 10; /* * 1.12 */
            }
        } else {
            bool cons_next = (nxt && !nxt->wstart && ph_table[nxt->ph].kind != PK_VOWEL);
            bool cons_prev = (prv && !sg->wstart && ph_table[prv->ph].kind != PK_VOWEL);
            if (cons_next || cons_prev)
                pct_q10 = (pct_q10 * 819) >> 10;
            if (sg->final_syl)
                pct_q10 = (pct_q10 * 1178) >> 10; /* * 1.15 */
        }

        int32_t dur_ms_q10 = ((int32_t)pi->dur_min << 10) + ((int32_t)(pi->dur_inh - pi->dur_min) * pct_q10);
        int64_t dur_us = ((int64_t)dur_ms_q10 * stretch_q10 * 1000LL) >> 20;
        if (pi->kind == PK_VOWEL)
            dur_us = (dur_us * citation_q10) >> 10;
        sg->e_us = (int32_t)dur_us;
    }

    /* Stop VOT / burst / post + Spanish R/RR minimum duration protection */
    for (int i = 0; i < g.num_segs; i++) {
        struct genny_seg *sg = &g.segs[i];
        if (sg->ph == PH_PAUSE) continue;
        if (ph_table[sg->ph].kind == PK_STOP) {
            struct genny_seg *nxt = (i + 1 < g.num_segs && g.segs[i + 1].ph != PH_PAUSE) ? &g.segs[i + 1] : NULL;
            uint8_t pl = ph_table[sg->ph].place;
            sg->burst_us = (pl == PL_LAB) ? 6000 : (pl == PL_ALV) ? 9000 : 15000;
            sg->burst_amp_q7 = 128;
            if (nxt && (ph_table[nxt->ph].kind == PK_VOWEL || ph_table[nxt->ph].kind == PK_LIQUID ||
                        ph_table[nxt->ph].kind == PK_GLIDE || ph_table[nxt->ph].kind == PK_TAP ||
                        ph_table[nxt->ph].kind == PK_TRILL)) {
                int32_t vot_us = ph_table[sg->ph].voiced ? 4000 : 14000;
                uint8_t asp_q7 = ph_table[sg->ph].voiced ? 0 : 64;
                nxt->head_us = (int32_t)(((int64_t)vot_us * inv_sqrt_rate_q10) >> 10);
                nxt->head_asp_q7 = asp_q7;
                nxt->e_us += (nxt->head_us * 7) / 10;
            } else if (!nxt) {
                int32_t post_us = ph_table[sg->ph].voiced ? 12000 : 40000;
                sg->post_us = (int32_t)(((int64_t)post_us * inv_sqrt_rate_q10) >> 10);
                sg->burst_amp_q7 = 90; /* 0.7 */
                sg->e_us += sg->post_us;
            } else {
                sg->burst_amp_q7 = 58; /* 0.45 */
            }
        }
    }

    /* Spanish_r.py protect_durations: DX >= 35 ms, RR >= 105 ms */
    for (int i = 0; i < g.num_segs; i++) {
        struct genny_seg *sg = &g.segs[i];
        if (sg->ph == PH_DX || sg->ph == PH_RR) {
            int32_t mn = sg->head_us + (sg->ph == PH_DX ? 35000 : 105000);
            if (sg->e_us < mn) sg->e_us = mn;
        }
    }

    /* Cumulative start/end timestamps */
    int32_t t = 12000;
    for (int i = 0; i < g.num_segs; i++) {
        int32_t dur = g.segs[i].e_us;
        g.segs[i].s_us = t;
        t += dur;
        g.segs[i].e_us = t;
    }
    g.total_us = t + 110000;

    /* Formant targets + bandwidths */
    uint16_t fshift = g_presets[g.cfg.voice_profile].fshift_q10;
    for (int i = 0; i < g.num_segs; i++) {
        struct genny_seg *sg = &g.segs[i];
        if (sg->ph == PH_PAUSE) continue;
        const struct phone_info *pi = &ph_table[sg->ph];
        uint8_t k = pi->kind;

        /* Nearest vowel F1..F3 lookup */
        const struct phone_info *nv = NULL;
        for (int j = i + 1; j < g.num_segs && j < i + 4; j++) {
            if (g.segs[j].ph == PH_PAUSE) break;
            if (ph_table[g.segs[j].ph].kind == PK_VOWEL) { nv = &ph_table[g.segs[j].ph]; break; }
        }
        if (!nv) {
            for (int j = i - 1; j >= 0 && j > i - 4; j--) {
                if (g.segs[j].ph == PH_PAUSE) break;
                if (ph_table[g.segs[j].ph].kind == PK_VOWEL) { nv = &ph_table[g.segs[j].ph]; break; }
            }
        }

        int32_t f[5] = { 500, 1500, 2500, F4_HZ, F5_HZ };
        int32_t b[5] = { 120, 150, 200, 300, 400 };
        if (k == PK_VOWEL || k == PK_LIQUID || k == PK_GLIDE) {
            f[0] = pi->f[0]; f[1] = pi->f[1]; f[2] = pi->f[2];
            if (sg->ph == PH_L && sg->wend && !sg->wstart) f[1] = 900;
            if (sg->ph == PH_GH && nv)
                f[1] = clamp_i32((nv->f[1] * 9) / 10 + 100, 900, 2000);
            if (k == PK_VOWEL) {
                b[0] = 55 + (f[0] > 300 ? ((f[0] - 300) * 7) / 100 : 0);
                b[1] = 85 + (f[1] > 1000 ? ((f[1] - 1000) * 2) / 100 : 0);
                b[2] = 140; b[3] = 250; b[4] = 320;
            } else {
                b[0] = 80; b[1] = 120; b[2] = 150; b[3] = 250; b[4] = 320;
            }
        } else {
            if (pi->place == PL_VEL) {
                int32_t vf2 = nv ? nv->f[1] : 1500;
                f[0] = 250;
                f[1] = clamp_i32(vf2 + 150, 1350, 2400);
                f[2] = f[1] + 450; if (f[2] < 2200) f[2] = 2200;
            } else {
                const uint16_t *loc = locus_tbl[pi->place];
                f[0] = loc[0]; f[1] = loc[1]; f[2] = loc[2];
                if (nv) {
                    int kk_pct = (k == PK_STOP) ? 45 : (k == PK_FRIC) ? 40 : (k == PK_AFFR) ? 30
                               : (k == PK_NASAL) ? 35 : (k == PK_TAP) ? 50 : 40;
                    f[1] = loc[1] + (kk_pct * ((int32_t)nv->f[1] - loc[1])) / 100;
                    f[2] = loc[2] + (kk_pct * 6 * ((int32_t)nv->f[2] - loc[2])) / 1000;
                }
            }
            if (k == PK_NASAL) {
                f[0] = 280;
                b[0] = 100; b[1] = 300; b[2] = 300; b[3] = 350; b[4] = 400;
            } else if (k == PK_TAP || k == PK_TRILL) {
                f[0] = 300;
                if (nv) f[1] = 1700 + ((int32_t)nv->f[1] - 1700) / 2;
            }
        }
        for (int j = 0; j < 5; j++) {
            sg->tgt[j] = (int16_t)((f[j] * fshift) >> 10);
            sg->tgt[5 + j] = (int16_t)b[j];
        }
    }

    /* Coarticulation transition bounds t1_us / t2_us */
    for (int i = 0; i < g.num_segs; i++) {
        struct genny_seg *sg = &g.segs[i];
        if (sg->ph == PH_PAUSE) continue;
        int32_t tin = 0, tout = 0;
        if (i > 0 && g.segs[i - 1].ph != PH_PAUSE) {
            uint8_t ka = ph_table[g.segs[i - 1].ph].kind;
            uint8_t kb = ph_table[sg->ph].kind;
            int32_t tt = (ka == PK_STOP || kb == PK_STOP) ? 50000
                       : (ka == PK_FRIC || kb == PK_FRIC) ? 45000
                       : (ka == PK_AFFR || kb == PK_AFFR) ? 40000
                       : (ka == PK_NASAL || kb == PK_NASAL || ka == PK_TRILL || kb == PK_TRILL) ? 35000
                       : (ka == PK_TAP || kb == PK_TAP) ? 30000
                       : (ka == PK_LIQUID || kb == PK_LIQUID || ka == PK_GLIDE || kb == PK_GLIDE) ? 75000
                       : 100000;
            int32_t obs_a = (ka == PK_STOP || ka == PK_FRIC || ka == PK_AFFR ||
                             ka == PK_NASAL || ka == PK_TAP || ka == PK_TRILL);
            int32_t obs_b = (kb == PK_STOP || kb == PK_FRIC || kb == PK_AFFR ||
                             kb == PK_NASAL || kb == PK_TAP || kb == PK_TRILL);
            int32_t fl_pct = (obs_a && obs_b) ? 50 : obs_a ? 5 : obs_b ? 95 : 50;
            tin = (tt * (100 - fl_pct)) / 100;
        }
        if (i + 1 < g.num_segs && g.segs[i + 1].ph != PH_PAUSE) {
            uint8_t ka = ph_table[sg->ph].kind;
            uint8_t kb = ph_table[g.segs[i + 1].ph].kind;
            int32_t tt = (ka == PK_STOP || kb == PK_STOP) ? 50000
                       : (ka == PK_FRIC || kb == PK_FRIC) ? 45000
                       : (ka == PK_AFFR || kb == PK_AFFR) ? 40000
                       : (ka == PK_NASAL || kb == PK_NASAL || ka == PK_TRILL || kb == PK_TRILL) ? 35000
                       : (ka == PK_TAP || kb == PK_TAP) ? 30000
                       : (ka == PK_LIQUID || kb == PK_LIQUID || ka == PK_GLIDE || kb == PK_GLIDE) ? 75000
                       : 100000;
            int32_t obs_a = (ka == PK_STOP || ka == PK_FRIC || ka == PK_AFFR ||
                             ka == PK_NASAL || ka == PK_TAP || ka == PK_TRILL);
            int32_t obs_b = (kb == PK_STOP || kb == PK_FRIC || kb == PK_AFFR ||
                             kb == PK_NASAL || kb == PK_TAP || kb == PK_TRILL);
            int32_t fl_pct = (obs_a && obs_b) ? 50 : obs_a ? 5 : obs_b ? 95 : 50;
            tout = (tt * fl_pct) / 100;
        }
        if (sg->head_us > 0 && tin < sg->head_us + 15000)
            tin = sg->head_us + 15000;
        int32_t d = sg->e_us - sg->s_us;
        int32_t tot = tin + tout;
        if (tot > (d * 85) / 100 && tot > 0) {
            int64_t num = (int64_t)d * 85;
            tin = (int32_t)((num * tin) / ((int64_t)tot * 100));
            tout = (int32_t)((num * tout) / ((int64_t)tot * 100));
        }
        sg->t1_us = sg->s_us + tin;
        sg->t2_us = sg->e_us - tout;
    }

    /* Build F0 contour */
    const struct voice_preset *vp = &g_presets[g.cfg.voice_profile];
    int32_t base_f0 = (g.cfg.pitch_hz >= 70 && g.cfg.pitch_hz <= 260) ? g.cfg.pitch_hz : vp->pitch_hz;
    int32_t base_q8 = base_f0 << 8;
    g.num_f0pts = 0;

    if (vp->flat_pitch || g.num_segs == 0) {
        g.f0_pts[0] = (struct f0_pt){ 0, base_q8 };
        g.f0_pts[1] = (struct f0_pt){ g.total_us + 100000, base_q8 };
        g.num_f0pts = 2;
    } else {
        int mode = (g.end_punct == '?') ? 1 : (g.end_punct == '!') ? 2 : (g.end_punct == ',') ? 3 : 0;
        int32_t ps = g.segs[0].s_us;
        int32_t pe = g.segs[g.num_segs - 1].e_us;
        int32_t span = pe - ps;
        if (span < 1000) span = 1000;
        int32_t top_pct = (mode == 2) ? 112 : 106;
        int32_t drop_pct = (mode == 2) ? 20 : 14;
        int32_t acc_scale = (mode == 2) ? 180 : 100;

        int vowels[GENNY_MAX_SEGS];
        int nvows = 0, first_st = -1, nuclear = -1;
        for (int i = 0; i < g.num_segs; i++) {
            if (ph_table[g.segs[i].ph].kind == PK_VOWEL) {
                vowels[nvows++] = i;
                if (g.segs[i].st > 0) {
                    if (first_st < 0) first_st = i;
                    nuclear = i;
                }
            }
        }
        if (nuclear < 0 && nvows > 0) nuclear = vowels[nvows - 1];

        #define DECL_Q8(TUS) (int32_t)(((int64_t)base_q8 * (top_pct * 1024LL - (drop_pct * 1024LL * ((TUS) - ps)) / span)) / 102400LL)
        g.f0_pts[g.num_f0pts++] = (struct f0_pt){ ps, (DECL_Q8(ps) * 97) / 100 };

        for (int vi = 0; vi < nvows && g.num_f0pts + 4 < GENNY_MAX_F0PTS; vi++) {
            int j = vowels[vi];
            if (j == nuclear) break;
            int32_t s = g.segs[j].s_us + g.segs[j].head_us;
            int32_t e = g.segs[j].e_us;
            int32_t d = e - s;
            int32_t acc_pct = (g.segs[j].st == 1) ? (((j == first_st ? 16 : 10) * acc_scale) / 100) : -2;
            int32_t tmid = s + (d * 3) / 10;
            g.f0_pts[g.num_f0pts++] = (struct f0_pt){ tmid, (DECL_Q8(tmid) * (100 + acc_pct)) / 100 };
            g.f0_pts[g.num_f0pts++] = (struct f0_pt){ e,    (DECL_Q8(e)    * (100 + (acc_pct * 6) / 10)) / 100 };
        }
        if (nuclear >= 0 && g.num_f0pts + 3 < GENNY_MAX_F0PTS) {
            int32_t s = g.segs[nuclear].s_us + g.segs[nuclear].head_us;
            int32_t e = g.segs[nuclear].e_us;
            int32_t d = e - s;
            if (mode == 1) {
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ s + d / 4, (DECL_Q8(s) * 95) / 100 };
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ pe, (base_q8 * 145) / 100 };
            } else if (mode == 3) {
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ s + (d * 3) / 10, (DECL_Q8(s) * (100 + (10 * acc_scale) / 100)) / 100 };
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ pe, (DECL_Q8(pe) * 104) / 100 };
            } else {
                int32_t end_pct = (mode == 2) ? 72 : 80;
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ s + d / 5, (DECL_Q8(s) * (100 + (13 * acc_scale) / 100)) / 100 };
                g.f0_pts[g.num_f0pts++] = (struct f0_pt){ pe, (base_q8 * (end_pct + (100 - end_pct) / 6)) / 100 };
            }
        }
        #undef DECL_Q8
    }

    g.f0_sm_q8 = base_q8;
    for (int j = 0; j < 5; j++) {
        g.fm_sm[j] = (g.num_segs > 0 && g.segs[0].ph != PH_PAUSE) ? g.segs[0].tgt[j] : 500 + j * 1000;
        g.fm_sm[5 + j] = (g.num_segs > 0 && g.segs[0].ph != PH_PAUSE) ? g.segs[0].tgt[5 + j] : 150;
    }
}

/* -------------------------------------------------------------------------- */
/* Per-segment envelope track generator (exact _Tracks + spanish_r.py parity) */
/* -------------------------------------------------------------------------- */

static void trk_add(struct trk_curve *c, int32_t t, int32_t v)
{
    if (c->n > 0 && c->t[c->n - 1] == t) {
        c->v[c->n - 1] = v;
        return;
    }
    if (c->n < 20) {
        c->t[c->n] = t;
        c->v[c->n] = v;
        c->n++;
    }
}

/* Tracks: 0=AV(Q10), 1=AH(Q10), 2=AF(Q10), 3=AVB(Q10), 4=B1ADD(Hz), 5=FNZ(Hz) */
static void build_single_seg_tracks(int idx, struct trk_curve out_c[6],
                                    struct fric_spec *out_fr, int32_t *out_fric_gain_q10,
                                    uint8_t *has_fr)
{
    for (int m = 0; m < 6; m++) out_c[m].n = 0;
    *has_fr = 0;
    *out_fric_gain_q10 = 0;
    if (idx < 0 || idx >= g.num_segs) return;

    const struct genny_seg *sg = &g.segs[idx];
    int32_t s = sg->s_us, e = sg->e_us, d = e - s;
    const struct phone_info *pi = &ph_table[sg->ph];
    uint16_t fshift = g_presets[g.cfg.voice_profile].fshift_q10;
    uint16_t breath = g_presets[g.cfg.voice_profile].breath_q10;
    bool prv_pause = (idx == 0 || g.segs[idx - 1].ph == PH_PAUSE);
    bool nxt_pause = (idx == g.num_segs - 1 || g.segs[idx + 1].ph == PH_PAUSE);

    if (sg->ph == PH_PAUSE) {
        int32_t r = d / 3; if (r > 5000) r = 5000;
        for (int m = 0; m < 5; m++) {
            trk_add(&out_c[m], s + r, 0);
            trk_add(&out_c[m], e - r, 0);
        }
        return;
    }

    int32_t r = d / 4; if (r > 6000) r = 6000;
    int32_t rz = d / 3; if (rz > 8000) rz = 8000;
    int32_t fnz = ((int32_t)pi->fnz * fshift) >> 10;
    trk_add(&out_c[5], s + rz, fnz);
    trk_add(&out_c[5], e - rz, fnz);

    uint8_t k = pi->kind;
    if (k == PK_VOWEL || k == PK_NASAL || k == PK_LIQUID ||
        k == PK_GLIDE || k == PK_TAP || k == PK_TRILL) {
        int32_t av = (k == PK_VOWEL) ? (sg->st > 0 ? 1024 : 799) : ((int32_t)pi->av_q7 << 3);
        int32_t head = sg->head_us;
        if (head > (d * 6) / 10) head = (d * 6) / 10;
        if (head > 0) {
            int32_t asp = (int32_t)sg->head_asp_q7 << 3;
            trk_add(&out_c[0], s, 0);
            trk_add(&out_c[0], s + head, 0);
            trk_add(&out_c[0], s + head + 7000, av);
            trk_add(&out_c[1], s, asp);
            trk_add(&out_c[1], s + head, (asp * 6) / 10);
            trk_add(&out_c[1], s + head + 12000, 0);
            trk_add(&out_c[4], s, 220);
            trk_add(&out_c[4], s + head, 150);
            trk_add(&out_c[4], s + head + 20000, 0);
        } else {
            int32_t on = prv_pause ? (d / 3 > 30000 ? 30000 : d / 3) : r;
            if (prv_pause) trk_add(&out_c[0], s, 0);
            trk_add(&out_c[0], s + on, av);
            trk_add(&out_c[1], s + on, 0);
            trk_add(&out_c[4], s + on, 0);
        }
        if (nxt_pause) {
            int32_t off = (d * 45) / 100; if (off > 90000) off = 90000;
            trk_add(&out_c[0], e - off, av);
            trk_add(&out_c[0], e - (off * 35) / 100, (av * 35) / 100);
            trk_add(&out_c[0], e, 0);
            trk_add(&out_c[1], e - off, 0);
            trk_add(&out_c[1], e - (off * 30) / 100, 51 + (breath * 3) / 10);
            trk_add(&out_c[1], e, 0);
            trk_add(&out_c[4], e - off, 0);
            trk_add(&out_c[4], e, 150);
        } else {
            trk_add(&out_c[0], e - r, av);
            trk_add(&out_c[1], e - r, 0);
            trk_add(&out_c[4], e - r, 0);
        }
        trk_add(&out_c[2], s + r, 0);
        trk_add(&out_c[2], e - r, 0);
        trk_add(&out_c[3], s + r, 0);
        trk_add(&out_c[3], e - r, 0);

        /* spanish_r.py closures for DX and RR */
        if (k == PK_TAP || k == PK_TRILL) {
            out_c[0].n = out_c[3].n = out_c[4].n = 0;
            int32_t onset = s + head;
            int32_t len = e - onset;
            int count = (k == PK_TAP) ? 1 : clamp_i32((len + 17500) / 35000, 3, 5);
            int32_t width = (k == PK_TAP) ? 9000 : 8000;
            trk_add(&out_c[0], s, (head > 0 || prv_pause) ? 0 : 870);
            if (head > 0) trk_add(&out_c[0], onset, 0);
            trk_add(&out_c[0], onset + 3000, 870);
            trk_add(&out_c[3], s, 0);
            trk_add(&out_c[4], s, 0);
            for (int c = 0; c < count; c++) {
                int32_t mid = onset + (len * (2 * c + 1)) / (2 * count);
                int32_t left = mid - width / 2, right = mid + width / 2;
                trk_add(&out_c[0], left - 2000, 870);
                trk_add(&out_c[0], left,        52);
                trk_add(&out_c[0], right,       52);
                trk_add(&out_c[0], right + 2000, 870);
                trk_add(&out_c[3], left - 2000, 0);
                trk_add(&out_c[3], left,        123);
                trk_add(&out_c[3], right,       123);
                trk_add(&out_c[3], right + 2000, 0);
                trk_add(&out_c[4], left - 2000, 0);
                trk_add(&out_c[4], left,        350);
                trk_add(&out_c[4], right,       350);
                trk_add(&out_c[4], right + 2000, 0);
            }
            trk_add(&out_c[0], e - 4000, 870);
            trk_add(&out_c[0], e, nxt_pause ? 0 : 870);
            trk_add(&out_c[3], e, 0);
            trk_add(&out_c[4], e, 0);
        }
        return;
    }

    if (k == PK_STOP) {
        int32_t rel = e - sg->burst_us - sg->post_us;
        int32_t ba_q10 = (pi->place == PL_LAB) ? (pi->voiced ? 102 : 145)
                                               : (pi->voiced ? 257 : 363);
        ba_q10 = (ba_q10 * sg->burst_amp_q7) >> 7;
        trk_add(&out_c[0], s + r, 0);
        trk_add(&out_c[0], e - 1000, 0);
        trk_add(&out_c[1], s + r, 0);
        trk_add(&out_c[4], s + r, 0);
        if (sg->post_us > 0) {
            trk_add(&out_c[1], rel + sg->burst_us, 0);
            trk_add(&out_c[1], rel + sg->burst_us + 4000, pi->voiced ? 205 : 563);
            trk_add(&out_c[1], e - 2000, 0);
            trk_add(&out_c[4], rel + sg->burst_us, 200);
        } else {
            trk_add(&out_c[1], e - 1000, 0);
        }
        if (pi->voiced) {
            int32_t vb = prv_pause ? 512 : 1024;
            int32_t rb = d / 4; if (rb > 12000) rb = 12000;
            trk_add(&out_c[3], s + rb, vb);
            trk_add(&out_c[3], rel - 2000, vb);
            trk_add(&out_c[3], rel + 4000, 0);
        } else {
            trk_add(&out_c[3], s + r, 0);
        }
        trk_add(&out_c[3], e, 0);
        trk_add(&out_c[2], s + r, 0);
        trk_add(&out_c[2], rel - 400, 0);
        trk_add(&out_c[2], rel, ba_q10);
        trk_add(&out_c[2], rel + sg->burst_us, (ba_q10 * 35) / 100);
        trk_add(&out_c[2], rel + sg->burst_us + 4000, 0);

        *has_fr = 1;
        *out_fric_gain_q10 = ba_q10;
        if (pi->place == PL_VEL) {
            int32_t fv = clamp_i32((sg->tgt[1] * 105) / 100 + 100, 1500, 3000);
            *out_fr = (struct fric_spec){
                { {fv, 450, 128}, {(fv * 145) / 100, 900, 45}, {5000, 3000, 13} }, 6
            };
        } else if (pi->place == PL_LAB) {
            *out_fr = burst_lab;
        } else {
            *out_fr = burst_alv;
        }
    } else if (k == PK_AFFR) {
        int32_t c = (d * 42) / 100;
        int32_t a_q10 = 289; /* -11 dB */
        int32_t fd = d / 4; if (fd > 15000) fd = 15000;
        trk_add(&out_c[0], s + r, 0);
        trk_add(&out_c[0], e - 2000, 0);
        trk_add(&out_c[1], s + r, 0);
        trk_add(&out_c[4], s + r, 0);
        trk_add(&out_c[3], s + r, 0);
        trk_add(&out_c[3], e - r, 0);
        trk_add(&out_c[2], s + r, 0);
        trk_add(&out_c[2], s + c - 400, 0);
        trk_add(&out_c[2], s + c, (a_q10 * 12) / 10);
        trk_add(&out_c[2], e - fd, a_q10);
        if (nxt_pause) trk_add(&out_c[2], e, 0);
        *has_fr = 1;
        *out_fric_gain_q10 = a_q10;
        *out_fr = fric_ch;
    } else if (k == PK_FRIC) {
        int32_t rise = d / 3; if (rise > 20000) rise = 20000;
        int32_t ro = d / 3; if (ro > 12000) ro = 12000;
        int32_t a_q10 = (sg->ph == PH_S) ? 204 : (sg->ph == PH_F) ? 58
                      : (sg->ph == PH_TH) ? 46 : 182; /* X: -15 dB */
        trk_add(&out_c[0], s + ro, 0);
        trk_add(&out_c[0], e - ro, 0);
        trk_add(&out_c[3], s + r, 0);
        trk_add(&out_c[3], e - r, 0);
        if (prv_pause) trk_add(&out_c[2], s, 0);
        trk_add(&out_c[2], s + rise, a_q10);
        trk_add(&out_c[2], e - rise, a_q10);
        if (nxt_pause) trk_add(&out_c[2], e, 0);
        int32_t asp = (sg->ph == PH_X) ? 461 : 0;
        trk_add(&out_c[1], s + rise, asp);
        trk_add(&out_c[1], e - rise, asp);
        trk_add(&out_c[4], s + r, 0);
        trk_add(&out_c[4], e - r, 0);
        *has_fr = 1;
        *out_fric_gain_q10 = a_q10;
        if (sg->ph == PH_X) {
            int32_t fv = clamp_i32(sg->tgt[1] + 100, 1200, 2600);
            *out_fr = (struct fric_spec){
                { {fv, 700, 128}, {(fv * 18) / 10, 1500, 64}, {5000, 3000, 13} }, 0
            };
        } else if (sg->ph == PH_S) {
            *out_fr = fric_s;
        } else if (sg->ph == PH_F) {
            *out_fr = fric_f;
        } else {
            *out_fr = fric_th;
        }
    }
}

static struct trk_curve g_tmp_trk[6];

static void load_seg_tracks(int seg_idx)
{
    struct fric_spec fr;
    int32_t fg;
    uint8_t hfr;

    for (int m = 0; m < 6; m++) {
        if (seg_idx > 0 && g.trk.c[m].n > 0) {
            int last = g.trk.c[m].n - 1;
            g.trk.prev_t[m] = g.trk.c[m].t[last];
            g.trk.prev_v[m] = g.trk.c[m].v[last];
        } else {
            g.trk.prev_t[m] = 0;
            g.trk.prev_v[m] = (m == 5) ? ((FNP_HZ * g_presets[g.cfg.voice_profile].fshift_q10) >> 10) : 0;
        }
    }

    build_single_seg_tracks(seg_idx, g.trk.c, &fr, &fg, &hfr);
    g.trk.has_fr = hfr;
    if (hfr) {
        for (int j = 0; j < 3; j++) {
            g.trk.fr_f[j] = fr.b[j].fc;
            g.trk.fr_b[j] = fr.b[j].bw;
            g.trk.fr_g_q7[j] = fr.b[j].gain_q7;
        }
        g.trk.fr_byp_q7 = fr.bypass_q7;
        for (int j = 0; j < 3; j++) {
            g.cur_fr_f[j] = g.trk.fr_f[j];
            g.cur_fr_b[j] = g.trk.fr_b[j];
            g.cur_fr_g[j] = g.trk.fr_g_q7[j];
        }
        g.cur_fr_byp = g.trk.fr_byp_q7;
    }

    build_single_seg_tracks(seg_idx + 1, g_tmp_trk, &fr, &fg, &hfr);
    for (int m = 0; m < 6; m++) {
        if (g_tmp_trk[m].n > 0) {
            g.trk.next_t[m] = g_tmp_trk[m].t[0];
            g.trk.next_v[m] = g_tmp_trk[m].v[0];
        } else {
            g.trk.next_t[m] = g.total_us;
            g.trk.next_v[m] = (m == 5) ? ((FNP_HZ * g_presets[g.cfg.voice_profile].fshift_q10) >> 10) : 0;
        }
    }
}

GENNY_ALWAYS_INLINE int32_t lin_interp_32(int32_t v0, int32_t v1, int32_t dt_cur, int32_t dt)
{
    int32_t d = dt >> 6;
    if (d <= 0) return v0;
    int32_t dc = dt_cur >> 6;
    if (dc >= d) return v1;
    return v0 + ((v1 - v0) * dc) / d; /* 32-bit SDIV, zero __aeabi_ldivmod */
}

static int32_t eval_curve(int m, int32_t t)
{
    const struct trk_curve *c = &g.trk.c[m];
    if (c->n == 0) {
        int32_t t0 = g.trk.prev_t[m], t1 = g.trk.next_t[m];
        if (t <= t0 || t1 <= t0) return g.trk.prev_v[m];
        if (t >= t1) return g.trk.next_v[m];
        return lin_interp_32(g.trk.prev_v[m], g.trk.next_v[m], t - t0, t1 - t0);
    }
    if (t <= c->t[0]) {
        int32_t t0 = g.trk.prev_t[m], t1 = c->t[0];
        if (t <= t0 || t1 <= t0) return g.trk.prev_v[m];
        return lin_interp_32(g.trk.prev_v[m], c->v[0], t - t0, t1 - t0);
    }
    int last = c->n - 1;
    if (t >= c->t[last]) {
        int32_t t0 = c->t[last], t1 = g.trk.next_t[m];
        if (t >= t1 || t1 <= t0) return g.trk.next_v[m];
        return lin_interp_32(c->v[last], g.trk.next_v[m], t - t0, t1 - t0);
    }
    for (int k = 0; k < last; k++) {
        if (t <= c->t[k + 1]) {
            int32_t dt = c->t[k + 1] - c->t[k];
            if (dt <= 0) return c->v[k];
            return lin_interp_32(c->v[k], c->v[k + 1], t - c->t[k], dt);
        }
    }
    return c->v[last];
}

static int32_t eval_f0_q8(int32_t t)
{
    if (g.num_f0pts == 0) return 140 << 8;
    if (t <= g.f0_pts[0].t_us) return g.f0_pts[0].f0_q8;
    int last = g.num_f0pts - 1;
    if (t >= g.f0_pts[last].t_us) return g.f0_pts[last].f0_q8;
    for (int k = 0; k < last; k++) {
        if (t <= g.f0_pts[k + 1].t_us) {
            int32_t dt = g.f0_pts[k + 1].t_us - g.f0_pts[k].t_us;
            if (dt <= 0) return g.f0_pts[k].f0_q8;
            return lin_interp_32(g.f0_pts[k].f0_q8, g.f0_pts[k + 1].f0_q8,
                                 t - g.f0_pts[k].t_us, dt);
        }
    }
    return g.f0_pts[last].f0_q8;
}

static void eval_formant_targets(int seg_idx, int32_t t, int32_t out_fm[10])
{
    int prv = -1, nxt = -1;
    for (int i = seg_idx; i >= 0; i--) {
        if (g.segs[i].ph != PH_PAUSE) { prv = i; break; }
    }
    for (int i = seg_idx + 1; i < g.num_segs; i++) {
        if (g.segs[i].ph != PH_PAUSE) { nxt = i; break; }
    }
    if (prv < 0 && nxt < 0) {
        static const int16_t def[10] = {500, 1500, 2500, F4_HZ, F5_HZ, 60, 90, 150, 250, 320};
        for (int j = 0; j < 10; j++) out_fm[j] = def[j];
        return;
    }
    if (prv < 0) {
        for (int j = 0; j < 10; j++) out_fm[j] = g.segs[nxt].tgt[j];
        return;
    }
    if (nxt < 0 || t <= g.segs[prv].t2_us) {
        for (int j = 0; j < 10; j++) out_fm[j] = g.segs[prv].tgt[j];
        return;
    }
    if (t >= g.segs[nxt].t1_us) {
        for (int j = 0; j < 10; j++) out_fm[j] = g.segs[nxt].tgt[j];
        return;
    }
    int32_t dt = g.segs[nxt].t1_us - g.segs[prv].t2_us;
    if (dt <= 0) {
        for (int j = 0; j < 10; j++) out_fm[j] = g.segs[prv].tgt[j];
        return;
    }
    int32_t dt_cur = t - g.segs[prv].t2_us;
    for (int j = 0; j < 10; j++) {
        out_fm[j] = lin_interp_32(g.segs[prv].tgt[j], g.segs[nxt].tgt[j], dt_cur, dt);
    }
}

/* -------------------------------------------------------------------------- */
/* Next phrase parser (chunks text smoothly on punctuation / word budget)     */
/* -------------------------------------------------------------------------- */

static bool parse_next_chunk(void)
{
    while (g.text_pos < g.text_len) {
        g.num_segs = 0;
        g.end_punct = 0;

        int pos = g.text_pos;
        /* Count words in first glance to know if single-word */
        int pscan = pos;
        int w_seen = 0;
        while (pscan < g.text_len && w_seen < 3) {
            uint32_t cp = utf8_next_cp(&(const char *){g.text + pscan});
            (void)cp;
            break;
        }
        const char *sp = g.text + pos;
        bool single_word = true;
        int words_found = 0;
        while (*sp) {
            const char *prev = sp;
            uint32_t cp = utf8_next_cp(&sp);
            if (cp == ',' || cp == '.' || cp == ';' || cp == ':' || cp == '!' || cp == '?')
                break;
            if (cp_to_es(cp, NULL) || is_ascii_digit((unsigned char)cp)) {
                words_found++;
                if (words_found > 1) { single_word = false; break; }
                while (*sp) {
                    const char *s2 = sp;
                    uint32_t c2 = utf8_next_cp(&sp);
                    if (!cp_to_es(c2, NULL) && !is_ascii_digit((unsigned char)c2)) {
                        sp = s2;
                        break;
                    }
                }
            }
            if (sp == prev) break;
        }

        while (pos < g.text_len) {
            const char *cur = g.text + pos;
            uint32_t cp = utf8_next_cp(&cur);
            if (cp == ',' || cp == '.' || cp == ';' || cp == ':' || cp == '!' || cp == '?') {
                pos = (int)(cur - g.text);
                if (g.num_segs > 0) {
                    g.end_punct = (uint8_t)cp;
                    break;
                }
                continue;
            }
            if (is_ascii_digit((unsigned char)cp)) {
                const char *d0 = g.text + pos;
                const char *d1 = cur;
                while ((int)(d1 - g.text) < g.text_len && is_ascii_digit((unsigned char)*d1))
                    d1++;
                if (!add_number_str(d0, (int)(d1 - d0)))
                    break;
                pos = (int)(d1 - g.text);
                continue;
            }
            if (cp_to_es(cp, NULL)) {
                const char *w0 = g.text + pos;
                const char *w1 = cur;
                while ((int)(w1 - g.text) < g.text_len) {
                    const char *nxt = w1;
                    uint32_t c2 = utf8_next_cp(&nxt);
                    if (!cp_to_es(c2, NULL) && !is_ascii_digit((unsigned char)c2))
                        break;
                    w1 = nxt;
                }
                if (!add_word_from_raw(w0, (int)(w1 - w0), single_word, false, true))
                    break;
                pos = (int)(w1 - g.text);
                continue;
            }
            /* Non-alphanumeric separator (space, underscore, slash handled at norm time) */
            pos = (int)(cur - g.text);
        }

        g.text_pos = pos;
        if (g.num_segs > 0) {
            connect_es_segs();
            compute_durations_and_targets();
            g.cur_seg = 0;
            g.cur_us = 0;
            load_seg_tracks(0);
            return true;
        }
    }
    return false;
}

/* Normalize UTF-8 input into g.text: strips printf placeholders, expands symbols */
static void normalize_into_state(const char *utf8)
{
    char *dst = g.text;
    int pos = 0;
    const int cap = GENNY_TEXT_MAX;
    dst[0] = '\0';
    if (!utf8) { g.text_len = 0; g.text_pos = 0; return; }

    const char *p = utf8;
    while (*p && pos < cap - 24) {
        unsigned char ch = (unsigned char)*p;
        /* Strip Rockbox format tags %d, %s, %% just in case */
        if (ch == '%' && (is_ascii_alpha((unsigned char)p[1]) || p[1] == '%' || p[1] == '.')) {
            if (p[1] == '%') {
                append_str(dst, &pos, cap, "por ciento");
                p += 2;
            } else {
                p += 2;
            }
            continue;
        }
        if (ch == '%') { append_str(dst, &pos, cap, "por ciento"); p++; continue; }
        if (ch == '$') { append_str(dst, &pos, cap, "dólares"); p++; continue; }
        if (ch == '@') { append_str(dst, &pos, cap, "arroba"); p++; continue; }
        if (ch == '#') { append_str(dst, &pos, cap, "numeral"); p++; continue; }
        if (ch == '&') { append_str(dst, &pos, cap, "y"); p++; continue; }
        if (ch == '+') { append_str(dst, &pos, cap, "más"); p++; continue; }
        if (ch == '-' && is_ascii_digit((unsigned char)p[1])) {
            append_str(dst, &pos, cap, "menos");
            p++;
            continue;
        }
        if (ch == '/' || ch == '\\') {
            if (pos > 0 && pos < cap - 1 && dst[pos - 1] != ' ') dst[pos++] = ' ';
            p++;
            continue;
        }
        if (ch == '_' || ch == '-' || ch == '=') {
            if (pos > 0 && dst[pos - 1] != ' ') dst[pos++] = ' ';
            p++;
            continue;
        }
        /* Decimal dot or comma between digits -> " coma " */
        if ((ch == '.' || ch == ',') && pos > 0 && is_ascii_digit((unsigned char)dst[pos - 1]) &&
            is_ascii_digit((unsigned char)p[1])) {
            append_str(dst, &pos, cap, "coma");
            p++;
            continue;
        }
        /* Dot before common file extensions -> " punto " */
        if (ch == '.' && is_ascii_alpha((unsigned char)p[1]) && pos > 0 &&
            (is_ascii_alpha((unsigned char)dst[pos - 1]) || is_ascii_digit((unsigned char)dst[pos - 1]))) {
            append_str(dst, &pos, cap, "punto");
            p++;
            continue;
        }
        /* Euro sign E2 82 AC */
        if (ch == 0xE2 && (unsigned char)p[1] == 0x82 && (unsigned char)p[2] == 0xAC) {
            append_str(dst, &pos, cap, "euros");
            p += 3;
            continue;
        }
        /* Degree sign C2 B0 */
        if (ch == 0xC2 && (unsigned char)p[1] == 0xB0) {
            append_str(dst, &pos, cap, "grados");
            p += 2;
            continue;
        }
        dst[pos++] = (char)ch;
        dst[pos] = '\0';
        p++;
    }
    g.text_len = pos;
    g.text_pos = 0;
}

/* -------------------------------------------------------------------------- */
/* SRAM-hot block synthesis kernel (Q20 samples, Q28 biquads, Q20 anti-res)   */
/* -------------------------------------------------------------------------- */

static void GENNY_IRAM_CODE genny_render_block_samples(
    int32_t f0_q8,
    int32_t av0_q10, int32_t av1_q10,
    int32_t ah0_q10, int32_t ah1_q10,
    int32_t af0_q10, int32_t af1_q10,
    int32_t avb0_q10, int32_t avb1_q10,
    int32_t fnz_hz, int32_t b1add_hz, const int32_t fm[10],
    int16_t *pcm_out)
{
    const struct voice_preset *vp = &g_presets[g.cfg.voice_profile];
    const int32_t *shelf = g_shelf_q28[g.cfg.voice_profile];
    const int32_t *vb_lp = g_vb_lp_q28[g.cfg.voice_profile];

    int32_t oq_q20 = (int32_t)vp->oq_q20;
    int32_t tp_q20 = (int32_t)vp->tp_q20;
    uint32_t inv_tp = vp->inv_tp;
    uint32_t inv_tn = vp->inv_tn;

    uint32_t ph_inc = (uint32_t)(((uint64_t)(uint32_t)clamp_i32(f0_q8, 40 << 8, 2200 << 8) * 389566ULL) >> 8);
    int32_t d_q20  = clamp_i32((int32_t)(ph_inc >> 12), 1, Q20_ONE >> 2);
    uint32_t inv_d_q11 = 0x80000000u / (uint32_t)d_q20; /* 32-bit UDIV */

    /* tn/tp = 34/66 in Q20 = 540144 */
    const int32_t tn_over_tp_q20 = 540144;
    int32_t tilt_a = vp->tilt_a_q28;
    int32_t tilt_sc = vp->tilt_scale_q16;
    int32_t kb_q10 = ((int32_t)vp->breath_q10 * 115) >> 10; /* breath * 0.16 * 0.7 */

    /* Step 1: glottal + aspiration excitation into exc_buf & flow_buf (Q20) */
    int32_t av_diff = av1_q10 - av0_q10;
    int32_t ah_diff = ah1_q10 - ah0_q10;
    for (int i = 0; i < GENNY_BLK; i++) {
        int32_t av_q10  = av0_q10 + ((av_diff * i) >> 6);
        int32_t ah_q10  = ah0_q10 + ((ah_diff * i) >> 6);
        g.glot_ph += ph_inc;
        int32_t t_q20 = (int32_t)(g.glot_ph >> 12);
        int32_t s_q20, fl_q20;

        if (t_q20 < tp_q20) {
            uint32_t u = (uint32_t)t_q20 * inv_tp; /* 1-cycle MUL */
            int32_t su = fast_sin_q30(u);
            int32_t cu = fast_cos_q30(u);
            s_q20  = (int32_t)(((int64_t)tn_over_tp_q20 * su) >> 30);
            fl_q20 = (Q20_ONE - (cu >> 10)) >> 1;
        } else if (t_q20 < oq_q20) {
            uint32_t u = (uint32_t)(t_q20 - tp_q20) * inv_tn; /* 1-cycle MUL */
            int32_t su = fast_sin_q30(u);
            int32_t cu = fast_cos_q30(u);
            s_q20  = -(su >> 10);
            fl_q20 = cu >> 10;
        } else {
            s_q20  = 0;
            fl_q20 = 0;
        }

        /* PolyBLEP closure correction (zero division) */
        int32_t x_q20 = (t_q20 - oq_q20) & (Q20_ONE - 1);
        if (x_q20 < d_q20) {
            int32_t tt_q20 = (int32_t)(((uint32_t)x_q20 * inv_d_q11) >> 11);
            int32_t corr = tt_q20 + tt_q20 - (int32_t)(((int64_t)tt_q20 * tt_q20) >> 20) - Q20_ONE;
            s_q20 += corr >> 1;
        } else if (x_q20 > Q20_ONE - d_q20) {
            int32_t dx = Q20_ONE - x_q20;
            int32_t tt_q20 = -(int32_t)(((uint32_t)dx * inv_d_q11) >> 11);
            int32_t corr = (int32_t)(((int64_t)tt_q20 * tt_q20) >> 20) + tt_q20 + tt_q20 + Q20_ONE;
            s_q20 += corr >> 1;
        }

        /* Spectral tilt LPF */
        g.tilt_y1 = (int32_t)(((int64_t)(Q28_ONE - tilt_a) * s_q20 + (int64_t)tilt_a * g.tilt_y1) >> 28);
        int32_t s_tilted = (int32_t)(((int64_t)g.tilt_y1 * tilt_sc) >> 16);

        int32_t u_nz = rng_uni_q20();
        int32_t asp = (u_nz + g.asp_prev) >> 1;
        g.asp_prev = u_nz;

        int32_t asp_gain_q20 = (ah_q10 * 164) +
                               (int32_t)(((int64_t)kb_q10 * av_q10 * ((314573 + fl_q20) >> 10)) >> 20);
        int32_t voiced_exc = (int32_t)(((int64_t)av_q10 * s_tilted) >> 10);
        int32_t asp_exc    = (int32_t)(((int64_t)asp_gain_q20 * asp) >> 20);
        g.exc_buf[i]  = voiced_exc + asp_exc;
        g.flow_buf[i] = fl_q20;
    }

    /* Step 2: compute cascade filter coefficients for this block */
    int32_t npA, npB, npC, zp, zq, zr;
    compute_reson_q28((FNP_HZ * vp->fshift_q10) >> 10, 100, &npA, &npB, &npC);
    compute_anti_q20(fnz_hz, 100, &zp, &zq, &zr);

    int32_t fA[5], fB[5], fC[5];
    for (int s = 0; s < 5; s++) {
        int j = 4 - s;
        int32_t bw = ((fm[5 + j] * vp->bw_q10) >> 10) + (j == 0 ? b1add_hz : 0);
        compute_reson_q28(fm[j], bw, &fA[s], &fB[s], &fC[s]);
    }
    int32_t hp_f = (4900 * vp->fshift_q10) >> 10;
    bool use_hp = (hp_f < 4630); /* < 0.42 * 11025 */
    int32_t hpA = 0, hpB = 0, hpC = 0;
    if (use_hp) compute_reson_q28(hp_f, 600, &hpA, &hpB, &hpC);

    int32_t av_mid = (av0_q10 + av1_q10) >> 1;
    int64_t v_sq_sum = 0;

    for (int i = 0; i < GENNY_BLK; i++) {
        int32_t v = g.exc_buf[i];
        int32_t o;

        /* Nasal pole */
        o = sat_q20(((int64_t)npA * v + (int64_t)npB * g.ry1[0] + (int64_t)npC * g.ry2[0]) >> 28);
        g.ry2[0] = g.ry1[0]; g.ry1[0] = o; v = o;

        /* Nasal anti-resonator (Q20 coeffs) */
        o = sat_q20(((int64_t)zp * v + (int64_t)zq * g.zx1 + (int64_t)zr * g.zx2) >> 20);
        g.zx2 = g.zx1; g.zx1 = v; v = o;

        /* F5..F1 cascade */
        for (int s = 0; s < 5; s++) {
            int idx = 1 + s;
            o = sat_q20(((int64_t)fA[s] * v + (int64_t)fB[s] * g.ry1[idx] + (int64_t)fC[s] * g.ry2[idx]) >> 28);
            g.ry2[idx] = g.ry1[idx]; g.ry1[idx] = o; v = o;
        }

        if (use_hp) {
            o = sat_q20(((int64_t)hpA * v + (int64_t)hpB * g.ry1[6] + (int64_t)hpC * g.ry2[6]) >> 28);
            g.ry2[6] = g.ry1[6]; g.ry1[6] = o; v = o;
        }

        /* Air high-shelf */
        o = sat_q20(((int64_t)shelf[0] * v + (int64_t)shelf[1] * g.sx1 + (int64_t)shelf[2] * g.sx2 +
                     (int64_t)shelf[3] * g.sy1 + (int64_t)shelf[4] * g.sy2) >> 28);
        g.sx2 = g.sx1; g.sx1 = v; g.sy2 = g.sy1; g.sy1 = o;
        g.out_buf[i] = o;
        if (av_mid > 750) {
            int64_t ov = o;
            v_sq_sum += ov * ov;
        }
    }

    /* Slowly adapt vowel reference RMS when strong vowel present (32-bit isqrt) */
    if (av_mid > 750) {
        uint32_t ms_q20 = (uint32_t)(v_sq_sum >> 26); /* /64 = >>6, then Q40 -> Q20 is >>20 */
        int32_t blk_rms = (int32_t)(isqrt32(ms_q20) << 10);
        if (blk_rms > (Q20_ONE >> 5))
            g.ref_est_q20 += (blk_rms - g.ref_est_q20) >> 3;
    }

    /* Step 3: parallel frication if active (zero 64-bit div) */
    if (af0_q10 > 0 || af1_q10 > 0) {
        int32_t bp0[3], bpna1[3], bpna2[3];
        uint32_t byp_q10 = (uint32_t)g.cur_fr_byp << 3;
        uint32_t pow_q16 = (byp_q10 * byp_q10) >> 4;
        for (int j = 0; j < 3; j++) {
            compute_bandpass_q28(g.cur_fr_f[j], g.cur_fr_b[j], &bp0[j], &bpna1[j], &bpna2[j]);
            uint32_t gj_q10 = (uint32_t)g.cur_fr_g[j] << 3;
            uint32_t g2_q16 = (gj_q10 * gj_q10) >> 4;
            /* (sr/2)/(pi/2) = 3509 @ 11025 Hz; 32-bit UDIV */
            pow_q16 += (g2_q16 * (uint32_t)g.cur_fr_b[j]) / 3509u;
        }
        if (pow_q16 < 8u) pow_q16 = 8u;
        uint32_t sqrt_pow_q8 = isqrt32(pow_q16);
        if (sqrt_pow_q8 < 1u) sqrt_pow_q8 = 1u;
        uint32_t inv_pow_q10 = (1u << 18) / sqrt_pow_q8; /* 32-bit UDIV */

        int32_t gn[3];
        for (int j = 0; j < 3; j++)
            gn[j] = (int32_t)((((uint32_t)g.cur_fr_g[j] << 3) * inv_pow_q10) >> 10);
        int32_t gb = (int32_t)((byp_q10 * inv_pow_q10) >> 10);
        int32_t ref_q20 = g.ref_est_q20;
        int32_t af_diff = af1_q10 - af0_q10;

        for (int i = 0; i < GENNY_BLK; i++) {
            int32_t av_q10 = clamp_i32(av0_q10 + ((av_diff * i) >> 6), 0, 1024);
            int32_t af_q10 = af0_q10 + ((af_diff * i) >> 6);
            int32_t nz = (int32_t)(((int64_t)rng_uni_q20() * 1774LL) >> 10);
            int32_t mod_q10 = 1024 - ((614 * av_q10) >> 10) +
                              (int32_t)(((int64_t)1229 * av_q10 * g.flow_buf[i]) >> 30);
            nz = (int32_t)(((int64_t)nz * mod_q10) >> 10);

            int32_t o0 = sat_q20(((int64_t)bp0[0] * (nz - g.bx2[0]) + (int64_t)bpna1[0] * g.by1[0] + (int64_t)bpna2[0] * g.by2[0]) >> 28);
            g.bx2[0] = g.bx1[0]; g.bx1[0] = nz; g.by2[0] = g.by1[0]; g.by1[0] = o0;

            int32_t o1 = sat_q20(((int64_t)bp0[1] * (nz - g.bx2[1]) + (int64_t)bpna1[1] * g.by1[1] + (int64_t)bpna2[1] * g.by2[1]) >> 28);
            g.bx2[1] = g.bx1[1]; g.bx1[1] = nz; g.by2[1] = g.by1[1]; g.by1[1] = o1;

            int32_t o2 = sat_q20(((int64_t)bp0[2] * (nz - g.bx2[2]) + (int64_t)bpna1[2] * g.by1[2] + (int64_t)bpna2[2] * g.by2[2]) >> 28);
            g.bx2[2] = g.bx1[2]; g.bx1[2] = nz; g.by2[2] = g.by1[2]; g.by1[2] = o2;

            int32_t fr = (int32_t)(((int64_t)o0 * gn[0] + (int64_t)o1 * gn[1] +
                                    (int64_t)o2 * gn[2] + (int64_t)nz * gb) >> 10);
            int32_t h = sat_q20(((int64_t)g_fr_hp700_q28[0] * fr + (int64_t)g_fr_hp700_q28[1] * g.fr_hx1 +
                                 (int64_t)g_fr_hp700_q28[2] * g.fr_hx2 + (int64_t)g_fr_hp700_q28[3] * g.fr_hy1 +
                                 (int64_t)g_fr_hp700_q28[4] * g.fr_hy2) >> 28);
            g.fr_hx2 = g.fr_hx1; g.fr_hx1 = fr; g.fr_hy2 = g.fr_hy1; g.fr_hy1 = h;

            int32_t l = sat_q20(((int64_t)g_fr_lp4k9_q28[0] * h + (int64_t)g_fr_lp4k9_q28[1] * g.fr_lx1 +
                                 (int64_t)g_fr_lp4k9_q28[2] * g.fr_lx2 + (int64_t)g_fr_lp4k9_q28[3] * g.fr_ly1 +
                                 (int64_t)g_fr_lp4k9_q28[4] * g.fr_ly2) >> 28);
            g.fr_lx2 = g.fr_lx1; g.fr_lx1 = h; g.fr_ly2 = g.fr_ly1; g.fr_ly1 = l;

            int32_t add = (int32_t)(((((int64_t)l * af_q10) >> 10) * ref_q20) >> 20);
            g.out_buf[i] += add;
        }
    }

    /* Step 4: voicing bar (350 Hz cascaded LPF of glottal flow) */
    if (avb0_q10 > 0 || avb1_q10 > 0) {
        int32_t vb_gain = (int32_t)(((int64_t)g.ref_est_q20 * 229LL) >> 10);
        int32_t avb_diff = avb1_q10 - avb0_q10;
        for (int i = 0; i < GENNY_BLK; i++) {
            int32_t avb_q10 = avb0_q10 + ((avb_diff * i) >> 6);
            int32_t fx = g.flow_buf[i] - (Q20_ONE >> 2);
            int32_t y1 = sat_q20(((int64_t)vb_lp[0] * fx + (int64_t)vb_lp[1] * g.vb_x1 + (int64_t)vb_lp[2] * g.vb_x2 +
                                  (int64_t)vb_lp[3] * g.vb_y1 + (int64_t)vb_lp[4] * g.vb_y2) >> 28);
            g.vb_x2 = g.vb_x1; g.vb_x1 = fx; g.vb_y2 = g.vb_y1; g.vb_y1 = y1;
            int32_t y2 = sat_q20(((int64_t)vb_lp[0] * y1 + (int64_t)vb_lp[1] * g.vb_x1b + (int64_t)vb_lp[2] * g.vb_x2b +
                                  (int64_t)vb_lp[3] * g.vb_y1b + (int64_t)vb_lp[4] * g.vb_y2b) >> 28);
            g.vb_x2b = g.vb_x1b; g.vb_x1b = y1; g.vb_y2b = g.vb_y1b; g.vb_y1b = y2;
            g.out_buf[i] += (int32_t)(((((int64_t)y2 * avb_q10) >> 10) * vb_gain) >> 20);
        }
    }

    /* Step 5: optional robot ring modulation + 55 Hz HPF + output gain + soft limiter (zero 64-bit div) */
    uint32_t ring_inc = hz_to_phase(90);
    int32_t out_gain = vp->out_gain_q10;
    uint32_t r12 = (uint32_t)(g.ref_est_q20 >> 8);
    if (r12 < 32u) r12 = 32u;
    int32_t ref_scale = (int32_t)((0x40000000u / r12) << 1); /* 0.5 / ref in Q20, 32-bit UDIV */
    const int32_t knee = (85 * Q20_ONE) / 100;
    for (int i = 0; i < GENNY_BLK; i++) {
        int32_t v = g.out_buf[i];
        if (vp->ring_q10 > 0) {
            g.ring_ph += ring_inc;
            int32_t car_q20 = fast_sin_q30(g.ring_ph) >> 10;
            int32_t wet = (int32_t)(((int64_t)v * car_q20) >> 20);
            v = v + (int32_t)(((int64_t)(wet - v) * vp->ring_q10) >> 10);
        }
        int32_t y = sat_q20(((int64_t)g_hp55_q28[0] * v + (int64_t)g_hp55_q28[1] * g.hp55_x1 +
                             (int64_t)g_hp55_q28[2] * g.hp55_x2 + (int64_t)g_hp55_q28[3] * g.hp55_y1 +
                             (int64_t)g_hp55_q28[4] * g.hp55_y2) >> 28);
        g.hp55_x2 = g.hp55_x1; g.hp55_x1 = v; g.hp55_y2 = g.hp55_y1; g.hp55_y1 = y;

        /* Calibrated level scaling + 32-bit rational soft limiter */
        int64_t s64 = (((int64_t)y * ref_scale) >> 20);
        s64 = (s64 * out_gain) >> 10;
        int32_t s = sat_q20(s64);
        int32_t av = s < 0 ? -s : s;
        if (av > knee) {
            int32_t d12 = (av - knee) >> 8;
            if (d12 > 1000000) d12 = 1000000;
            int32_t lim = knee + (((573 * d12) / (573 + d12)) << 8);
            s = (s < 0) ? -lim : lim;
        }
        int32_t pcm = (int32_t)(((int64_t)s * 30000LL) >> 20);
        pcm_out[i] = (int16_t)clamp_i32(pcm, -32767, 32767);
    }
}

/* -------------------------------------------------------------------------- */
/* Public streaming API                                                       */
/* -------------------------------------------------------------------------- */

void genny_tts_init(void)
{
    memset(&g, 0, sizeof(g));
    g.cfg.rate_pct = 125;
    g.cfg.pitch_hz = 0;
    g.cfg.voice_profile = GENNY_VOICE_CRISP;
    g.cfg.seseo = true;
    g.rng_state = 0x12345678u;
    g.ref_est_q20 = Q20_ONE >> 2;
}

void genny_tts_set_config(const struct genny_tts_cfg *cfg)
{
    if (!cfg) return;
    g.cfg.rate_pct = clamp_i32(cfg->rate_pct, 75, 250);
    g.cfg.pitch_hz = (cfg->pitch_hz <= 0) ? 0 : clamp_i32(cfg->pitch_hz, 70, 260);
    g.cfg.voice_profile = (cfg->voice_profile >= 0 && cfg->voice_profile < GENNY_VOICE_COUNT)
                        ? cfg->voice_profile : GENNY_VOICE_CRISP;
    g.cfg.seseo = cfg->seseo;
}

void genny_tts_get_config(struct genny_tts_cfg *cfg)
{
    if (cfg) *cfg = g.cfg;
}

static void reset_dsp_filters(void)
{
    g.glot_ph = 0;
    g.rng_state = 0x13579bdfu;
    g.tilt_y1 = 0;
    g.asp_prev = 0;
    memset(g.ry1, 0, sizeof(g.ry1));
    memset(g.ry2, 0, sizeof(g.ry2));
    g.zx1 = g.zx2 = 0;
    g.sx1 = g.sx2 = g.sy1 = g.sy2 = 0;
    memset(g.bx1, 0, sizeof(g.bx1));
    memset(g.bx2, 0, sizeof(g.bx2));
    memset(g.by1, 0, sizeof(g.by1));
    memset(g.by2, 0, sizeof(g.by2));
    g.fr_hx1 = g.fr_hx2 = g.fr_hy1 = g.fr_hy2 = 0;
    g.fr_lx1 = g.fr_lx2 = g.fr_ly1 = g.fr_ly2 = 0;
    g.vb_x1 = g.vb_x2 = g.vb_y1 = g.vb_y2 = 0;
    g.vb_x1b = g.vb_x2b = g.vb_y1b = g.vb_y2b = 0;
    g.hp55_x1 = g.hp55_x2 = g.hp55_y1 = g.hp55_y2 = 0;
    g.ref_est_q20 = Q20_ONE >> 1;
    g.ring_ph = 0;
    g.pcm_rem_off = 0;
    g.pcm_rem_len = 0;
}

void genny_tts_start_text(const char *utf8)
{
    reset_dsp_filters();
    normalize_into_state(utf8);
    if (parse_next_chunk()) {
        g.mode = 1;
    } else {
        g.mode = 0;
    }
}

void genny_tts_start_tone(uint16_t freq1_hz, uint16_t dur_ms, uint16_t freq2_hz)
{
    reset_dsp_filters();
    if (dur_ms < 20) dur_ms = 20;
    if (dur_ms > 2000) dur_ms = 2000;
    g.tone_f1 = clamp_i32(freq1_hz, 120, 4000);
    g.tone_f2 = freq2_hz ? clamp_i32(freq2_hz, 120, 4000) : g.tone_f1;
    g.tone_total = ((int32_t)dur_ms * GENNY_SR) / 1000;
    g.tone_pos = 0;
    g.tone_ph = 0;
    g.mode = 2;
}

void genny_tts_stop(void)
{
    g.mode = 0;
    g.pcm_rem_len = 0;
    g.pcm_rem_off = 0;
}

bool genny_tts_is_active(void)
{
    return g.mode != 0 || g.pcm_rem_len > 0;
}

static int GENNY_IRAM_CODE render_tone_samples(int16_t *out, int count)
{
    int written = 0;
    const int32_t fade = 55; /* 5 ms @ 11025 Hz */
    uint32_t inc1 = hz_to_phase(g.tone_f1);
    uint32_t inc2 = hz_to_phase(g.tone_f2);
    int32_t half = g.tone_total >> 1;
    while (written < count && g.tone_pos < g.tone_total) {
        g.tone_ph += (g.tone_pos < half) ? inc1 : inc2;
        int32_t s = fast_sin_q30(g.tone_ph) + (fast_sin_q30(g.tone_ph * 2u) / 5);
        int32_t env_q15 = 32768;
        int32_t rem = g.tone_total - 1 - g.tone_pos;
        if (g.tone_pos < fade)
            env_q15 = (g.tone_pos * 32768) / fade;
        else if (rem < fade)
            env_q15 = (rem * 32768) / fade;
        int32_t pcm = (int32_t)((((int64_t)s * env_q15) >> 15) * 14000LL >> 30);
        out[written++] = (int16_t)clamp_i32(pcm, -32767, 32767);
        g.tone_pos++;
    }
    if (g.tone_pos >= g.tone_total)
        g.mode = 0;
    return written;
}

int genny_tts_render_frame(int16_t *out, int count)
{
    if (!out || count <= 0) return 0;
    if (g.mode == 2)
        return render_tone_samples(out, count);

    int written = 0;
    if (g.pcm_rem_len > 0) {
        int take = (g.pcm_rem_len < count) ? g.pcm_rem_len : count;
        memcpy(out, &g.pcm_rem[g.pcm_rem_off], (size_t)take * sizeof(int16_t));
        g.pcm_rem_off += take;
        g.pcm_rem_len -= take;
        written += take;
        if (g.mode == 0) return written;
    }

    while (written < count && g.mode == 1) {
        if (g.cur_us >= g.total_us) {
            if (!parse_next_chunk()) {
                g.mode = 0;
                break;
            }
#ifndef GENNY_STANDALONE_TEST
            yield();
#endif
        }
        int32_t t0 = g.cur_us;
        int32_t t1 = t0 + 5805; /* 64 samples @ 11025 Hz = 5804.99 us */
        int32_t tm = t0 + 2902;
        while (g.cur_seg + 1 < g.num_segs && tm >= g.segs[g.cur_seg].e_us) {
            g.cur_seg++;
            load_seg_tracks(g.cur_seg);
        }

        int32_t av0  = eval_curve(0, t0), av1  = eval_curve(0, t1);
        int32_t ah0  = eval_curve(1, t0), ah1  = eval_curve(1, t1);
        int32_t af0  = eval_curve(2, t0), af1  = eval_curve(2, t1);
        int32_t avb0 = eval_curve(3, t0), avb1 = eval_curve(3, t1);
        int32_t b1add = eval_curve(4, tm);
        int32_t fnz   = eval_curve(5, tm);
        int32_t f0_raw = eval_f0_q8(tm);
        g.f0_sm_q8 += (f0_raw - g.f0_sm_q8) >> 2;

        int32_t fm_raw[10];
        eval_formant_targets(g.cur_seg, tm, fm_raw);
        for (int j = 0; j < 10; j++)
            g.fm_sm[j] += ((fm_raw[j] - g.fm_sm[j]) * 3) >> 2; /* ~8 ms smoothing */

        int16_t blk_pcm[GENNY_BLK];
        genny_render_block_samples(g.f0_sm_q8, av0, av1, ah0, ah1, af0, af1,
                                   avb0, avb1, fnz, b1add, g.fm_sm, blk_pcm);
        g.cur_us = t1;
#ifndef GENNY_STANDALONE_TEST
        yield();
#endif

        int need = count - written;
        int take = (need < GENNY_BLK) ? need : GENNY_BLK;
        memcpy(&out[written], blk_pcm, (size_t)take * sizeof(int16_t));
        written += take;
        if (take < GENNY_BLK) {
            int left = GENNY_BLK - take;
            memcpy(g.pcm_rem, &blk_pcm[take], (size_t)left * sizeof(int16_t));
            g.pcm_rem_off = 0;
            g.pcm_rem_len = left;
        }
    }
    return written;
}

/* -------------------------------------------------------------------------- */
/* Standalone PC WAV generator test harness                                   */
/* -------------------------------------------------------------------------- */
#ifdef GENNY_STANDALONE_TEST
static void write_wav_header(FILE *fp, uint32_t data_bytes, uint32_t sr)
{
    uint8_t hdr[44] = {
        'R','I','F','F', 0,0,0,0, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
        0,0,0,0, 0,0,0,0, 2,0, 16,0,
        'd','a','t','a', 0,0,0,0
    };
    uint32_t riff_sz = data_bytes + 36;
    uint32_t byte_rate = sr * 2;
    memcpy(hdr + 4, &riff_sz, 4);
    memcpy(hdr + 24, &sr, 4);
    memcpy(hdr + 28, &byte_rate, 4);
    memcpy(hdr + 40, &data_bytes, 4);
    fwrite(hdr, 1, 44, fp);
}

static void synth_to_wav(const char *path, const char *text, const struct genny_tts_cfg *cfg,
                         int append_chime)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) { fprintf(stderr, "Cannot open %s\n", path); exit(1); }
    write_wav_header(fp, 0, GENNY_SR);
    genny_tts_set_config(cfg);
    genny_tts_start_text(text);

    uint32_t total = 0;
    int16_t buf[GENNY_FRAME_SAMPLES];
    int got;
    while ((got = genny_tts_render_frame(buf, GENNY_FRAME_SAMPLES)) > 0) {
        fwrite(buf, sizeof(int16_t), (size_t)got, fp);
        total += (uint32_t)got;
    }
    if (append_chime) {
        genny_tts_start_tone(880, 220, 1320);
        while ((got = genny_tts_render_frame(buf, GENNY_FRAME_SAMPLES)) > 0) {
            fwrite(buf, sizeof(int16_t), (size_t)got, fp);
            total += (uint32_t)got;
        }
    }
    fseek(fp, 0, SEEK_SET);
    write_wav_header(fp, total * 2u, GENNY_SR);
    fclose(fp);
    printf("Wrote %s (%u samples, %.2f s)\n", path, total, (double)total / GENNY_SR);
}

int main(int argc, char **argv)
{
    const char *outdir = (argc > 1) ? argv[1] : ".";
    char path[512];
    genny_tts_init();

    struct genny_tts_cfg cfg = { 125, 0, GENNY_VOICE_CRISP, true };
    snprintf(path, sizeof(path), "%s/01_menus.wav", outdir);
    synth_to_wav(path, "Archivos. Grabación. Ahora suena. Configuración. Bluetooth. Sistema. Apagar.", &cfg, 0);

    snprintf(path, sizeof(path), "%s/02_numeros_bateria.wav", outdir);
    synth_to_wav(path, "Nivel de batería 85 por ciento. Volumen menos 12 decibelios. 44.1 kilohercios.", &cfg, 0);

    snprintf(path, sizeof(path), "%s/03_r_rr.wav", outdir);
    synth_to_wav(path, "Pero, perro. Caro, carro. Tres, comer. Grabadora rápida.", &cfg, 0);

    snprintf(path, sizeof(path), "%s/04_archivos_bt.wav", outdir);
    synth_to_wav(path, "REC_2026-12-14_0930.wav. Carpeta grabaciones. Bluetooth conectado: JBL Flip 5.", &cfg, 0);

    snprintf(path, sizeof(path), "%s/05_perfiles_tonos.wav", outdir);
    FILE *fp = fopen(path, "wb");
    if (!fp) return 1;
    write_wav_header(fp, 0, GENNY_SR);
    uint32_t total = 0;
    const char *samples_txt[4] = {
        "Perfil claro activado.",
        "Perfil masculino activado.",
        "Perfil femenino activado.",
        "Perfil robot activado."
    };
    for (int p = 0; p < GENNY_VOICE_COUNT; p++) {
        cfg.voice_profile = p;
        genny_tts_set_config(&cfg);
        genny_tts_start_text(samples_txt[p]);
        int16_t buf[GENNY_FRAME_SAMPLES];
        int got;
        while ((got = genny_tts_render_frame(buf, GENNY_FRAME_SAMPLES)) > 0) {
            fwrite(buf, sizeof(int16_t), (size_t)got, fp);
            total += (uint32_t)got;
        }
    }
    genny_tts_start_tone(784, 240, 1175);
    int16_t buf[GENNY_FRAME_SAMPLES];
    int got;
    while ((got = genny_tts_render_frame(buf, GENNY_FRAME_SAMPLES)) > 0) {
        fwrite(buf, sizeof(int16_t), (size_t)got, fp);
        total += (uint32_t)got;
    }
    fseek(fp, 0, SEEK_SET);
    write_wav_header(fp, total * 2u, GENNY_SR);
    fclose(fp);
    printf("Wrote %s (%u samples, %.2f s)\n", path, total, (double)total / GENNY_SR);

    /* Edge case fuzzing */
    const char *edges[] = { "", "...", "   ", "0", "999999999",
        "Texto muy largo de prueba para verificar que el motor divide automáticamente en bloques sin desbordar ni fallar aunque tenga más de trescientos caracteres y números como 123456 y símbolos 50% + 12 dB y nombres como Bluetooth JBL Rockbox WAV MP3 FLAC.",
    };
    for (int r = 0; r < 2; r++) {
        cfg.rate_pct = (r == 0) ? 75 : 250;
        cfg.voice_profile = GENNY_VOICE_CRISP;
        genny_tts_set_config(&cfg);
        for (int e = 0; e < 6; e++) {
            genny_tts_start_text(edges[e]);
            uint32_t cnt = 0;
            while ((got = genny_tts_render_frame(buf, GENNY_FRAME_SAMPLES)) > 0)
                cnt += (uint32_t)got;
            printf("Edge[%d] rate=%d -> %u samples\n", e, cfg.rate_pct, cnt);
        }
    }
    printf("sizeof(genny_state)=%zu bytes\n", sizeof(g));
    return 0;
}
#endif
