/* SPDX-License-Identifier: GPL-3.0-only */
/* THE TECH BILIONAIRE MOLESTER — prototype 0.9
 * Deux moteurs : un calque de sample boucle + un calque de synthese (2 osc, filtre
 * echelle Moog, 2 enveloppes) et un etage de bruit. Quatre pages, chacune sur deux vues.
 *
 *   HOME  page MAIN : MIX (SMP SIN NOISE INTV) / FILT (CUT RESO ENV AMT TYPE)
 *   FX    page FX   : MIX (violence disorder aware profit) / ALGOS (un algo par FX)
 *   ENV   page ENV  : enveloppe AMP, un nouveau clic sur ENV passe a FILT
 *   LFO   page LFO  : deux modulateurs
 *   SEQ   page SEQ  : sequenceur pas a pas (LEN / PAS / NOTE / TEMPO)
 *   GLO   page SET  : portrait, mode excuses (chat), voix, Instagram
 *   PLAY = start / stop du sequenceur   SAVE (maintenu) = sauvegarde du patch
 */

static void app_idle(void);
#define LCD_IDLE app_idle
#define CV_MAX (240u * 140u)
#include "platform.c"
#include "../gen/bank.h"
#include "../gen/face.h"
#include "../gen/dont_touch.h"

/* Les cinq teintes de l'interface sont des variables : le mode excuses change
 * toute la palette (rose), pas seulement le portrait. */
static uint16_t C_BG, C_DK, C_MD, C_AM, C_BRT;
/* le premier skin, celui du debut : fond bleu nuit, portrait bleu nuit, encre cyan clair */
static const uint16_t PAL[5] = {
    RGB(6,10,22),     /* fond */
    RGB(18,34,62),    /* portrait */
    RGB(46,104,170),  /* discret */
    RGB(88,170,255),  /* encre */
    RGB(210,236,255)  /* valeurs */
};
/* mode EXCUSES : tout l'ecran en rose, encre creme */
static const uint16_t PAL_CAT[5] = {
    RGB(72,16,44),    /* fond */
    RGB(126,36,74),   /* decor */
    RGB(198,84,132),  /* discret */
    RGB(255,146,190), /* encre */
    RGB(255,228,240)  /* valeurs */
};
static volatile int32_t gskin, gbg = 1, gcat;   /* 0 ZUK, 1 BEZ, 2 MUK ; gbg : portrait ; gcat : mode excuses */
static void apply_pal(void)
{
    const uint16_t *s = gcat ? PAL_CAT : PAL;
    C_BG = s[0]; C_DK = s[1]; C_MD = s[2]; C_AM = s[3]; C_BRT = s[4];
}
static void set_skin(int32_t k)
{
    if (k < 0) k = 0; else if (k > 2) k = 2;
    gskin = k;
    (void)k;
    apply_pal();
}

static uint32_t idle_ok;

/* ---------------------------------------------------------------- params */
enum { PG_MAIN = 0, PG_FX, PG_ENV, PG_LFO, PG_SET, PG_SEQ };
static volatile int32_t page = PG_MAIN;
static volatile int32_t mview;                  /* MAIN : 0 mix, 1 filtre */
static volatile int32_t fview;                  /* FX   : 0 mix, 1 algos */
static volatile int32_t lsel;                   /* LFO  : 0 = LFO 1, 1 = LFO 2 */
static volatile int32_t cur;

/* ---------------------------------------------------------------- sequenceur */
/* Un pas = un numero de note, 0 = silence. Le sequenceur suit le patch : chaque
 * slot a le sien (blob 2), et dix banques independantes existent a cote
 * (blob 3) pour reutiliser un riff sur n'importe quel son. */
static void sayt(const char *s);        /* defini plus bas, avec les patchs */
#define SEQ_MAX 128
#define SQ_SLOT 15                      /* un sequenceur par patch */
#define SQ_PRESET 10                    /* banque independante des patchs */
static uint8_t sq_note[SEQ_MAX];
static int32_t sq_len = 16;             /* 1 .. 128 pas, jamais zero */
static int32_t sq_pos;                  /* tete de lecture */
static int32_t sq_cur;                  /* pas en cours d'edition, 0 = pas 1 */
static int32_t sq_ms = 117;             /* duree d'un pas, ms (128 BPM en doubles-croches) */
static uint8_t sq_run, sq_dirty;
static uint8_t sq_last = 60;            /* derniere note touchee : point de depart de K3 */

struct sqone { uint32_t len, ms; uint8_t n[SEQ_MAX]; };
struct sqbank { uint32_t magic, cnt; struct sqone s[SQ_SLOT]; };
struct sqpre { uint32_t magic, cnt; struct sqone s[SQ_PRESET]; };
#define SQ_MAGIC 0x53455132u
#define SP_MAGIC 0x53505232u
static struct sqbank SQS;
static struct sqpre SQP;

static void sq_clamp(void)
{
    if (sq_len < 1) sq_len = 1;
    else if (sq_len > SEQ_MAX) sq_len = SEQ_MAX;
    if (sq_ms < 60) sq_ms = 60; else if (sq_ms > 400) sq_ms = 400;
    if (sq_cur < 0) sq_cur = 0;
    if (sq_cur >= sq_len) sq_cur = sq_len - 1;
    if (sq_pos < 0 || sq_pos >= sq_len) sq_pos = 0;
}

/* le sequenceur du patch courant */
static void sq_slot_store(int32_t i)
{
    if (i < 0 || i >= SQ_SLOT) return;
    SQS.magic = SQ_MAGIC; SQS.cnt = SQ_SLOT;
    SQS.s[i].len = (uint32_t)sq_len;
    SQS.s[i].ms = (uint32_t)sq_ms;
    memcpy(SQS.s[i].n, sq_note, SEQ_MAX);
    blob_save(2, &SQS, sizeof SQS);
    sq_dirty = 0;
}

static void sq_slot_load(int32_t i)
{
    if (i < 0 || i >= SQ_SLOT) i = 0;
    sq_len = 16; sq_ms = 117;
    memset(sq_note, 0, sizeof sq_note);
    if (SQS.magic == SQ_MAGIC && SQS.cnt == SQ_SLOT && SQS.s[i].len > 0 && SQS.s[i].len <= SEQ_MAX) {
        sq_len = (int32_t)SQS.s[i].len;
        sq_ms = (int32_t)SQS.s[i].ms;
        memcpy(sq_note, SQS.s[i].n, SEQ_MAX);
    }
    sq_cur = 0; sq_pos = 0;
    sq_clamp();
}

/* les dix banques independantes */
static void sq_pre_store(int32_t i)
{
    if (i < 0 || i >= SQ_PRESET) return;
    SQP.magic = SP_MAGIC; SQP.cnt = SQ_PRESET;
    SQP.s[i].len = (uint32_t)sq_len;
    SQP.s[i].ms = (uint32_t)sq_ms;
    memcpy(SQP.s[i].n, sq_note, SEQ_MAX);
    blob_save(3, &SQP, sizeof SQP);
}

static void sq_pre_load(int32_t i)
{
    if (i < 0 || i >= SQ_PRESET) return;
    if (SQP.magic != SP_MAGIC || SQP.cnt != SQ_PRESET || !SQP.s[i].len) { sayt("SLOT VIDE"); return; }
    sq_len = (int32_t)SQP.s[i].len;
    sq_ms = (int32_t)SQP.s[i].ms;
    memcpy(sq_note, SQP.s[i].n, SEQ_MAX);
    sq_cur = 0; sq_pos = 0;
    sq_clamp();
    sq_dirty = 1;
}

static void sq_clean(void)
{
    memset(sq_note, 0, sizeof sq_note);
    sq_cur = 0; sq_pos = 0; sq_run = 0;
    sq_dirty = 1;
}

static void sq_init(void)
{
    memset(&SQS, 0, sizeof SQS);
    memset(&SQP, 0, sizeof SQP);
    blob_load(2, &SQS, sizeof SQS);
    blob_load(3, &SQP, sizeof SQP);
    sq_slot_load(0);
}

/* le chat prend tout l'ecran, SAUF la page GLO : c'est la seule ou l'on peut
 * l'eteindre, donc elle doit rester lisible */
static int32_t catview(void) { return gcat && page != PG_SET; }

/* ---------------------------------------------------------------- menu du sequenceur */
/* K4 ouvre un ascenseur de fonctions. REC active celle qui est arretee devant
 * la fenetre, six secondes sans rien faire (ou un appui sur SEQ) le referment. */
#define MN_MAX 5
static const char *const MN[MN_MAX] = {"CLEAN", "A.I ME", "SAVE", "LOAD", "BPM"};
static const uint16_t MN_BPM[7] = {80, 100, 112, 128, 140, 160, 180};
static uint8_t smode;                   /* 0 ferme, 1 menu, 2 slot, 3 assistant */
static int32_t ssel;                    /* fonction arretee devant la fenetre */
static int32_t psel;                    /* slot 0..9 du menu SAVE / LOAD */
static uint8_t sq_act;                  /* 1 = SAVE, 0 = LOAD */
static uint32_t stime;                  /* derniere action : sortie apres 6 s */
static int32_t swiz;                    /* assistant A.I : 0 racine, 1 mode, 2 duree */
static int32_t wroot = 0, wmode = 0, wlen = 16;
#define SMENU_MS 6000u

static const int8_t SCM[4][7] = {
    {0, 2, 4, 5, 7, 9, 11},             /* majeur */
    {0, 2, 3, 5, 7, 8, 10},             /* mineur */
    {0, 2, 4, 7, 9, 0, 0},              /* pentatonique majeur */
    {0, 3, 5, 7, 10, 0, 0}              /* pentatonique mineur */
};
static const int8_t SCN[4] = {7, 7, 5, 5};
static const char *const MD[4] = {"MAJ", "MIN", "PENTA MAJ", "PENTA MIN"};

/* A.I ME! : une phrase tiree au sort dans la gamme demandee. La tonique tombe
 * sur le pas 1, quelques repos, et les degres ne sautent que de deux crans
 * pour que ca reste jouable. */
static void ai_gen(void)
{
    uint32_t sd = (uint32_t)(fm1_ms * 2654435761u) ^ 0x9E3779B9u;
    const int8_t *sc = SCM[wmode & 3];
    int32_t ns = SCN[wmode & 3], i, idx = 0;
    /* la fondamentale demandee tombe sur la premiere touche du clavier qui
     * porte ce nom (le clavier va de F3 = 53 a G5 = 79) */
    int32_t base = 53 + ((wroot + 7) % 12);

    memset(sq_note, 0, sizeof sq_note);
    sq_len = wlen;
    sq_clamp();
    for (i = 0; i < sq_len; i++) {
        int32_t n;
        sd = sd * 1664525u + 1013904223u;
        if (i) {
            if ((int32_t)((sd >> 16) % 100u) < 22) continue;         /* un repos */
            idx += (int32_t)((sd >> 8) % 5u) - 2;                    /* -2 .. +2 degres */
            if (idx < 0) idx = 0;
            if (idx > ns * 2 - 1) idx = ns * 2 - 1;
        }
        n = base + sc[idx % ns] + 12 * (idx / ns);
        if (n < 53) n = 53; else if (n > 79) n = 79;
        sq_note[i] = (uint8_t)n;
    }
    sq_note[0] = (uint8_t)base;
    sq_cur = 0; sq_pos = 0; sq_dirty = 1;
    sayt("A.I ME!");
}


struct patch {
    int32_t smp_lvl, syn_lvl, noi_lvl, cutoff;
    int32_t reso, ftype, fenv;
    int32_t alg;                        /* paire de formes d'ondes (0..7) */
    int32_t a1, d1, s1, r1;
    int32_t a2, d2, s2, r2;
    int32_t ntype;
    int32_t oct;                        /* transposition clavier, -2 .. +2 octaves */
    int32_t viol, dis, awar, rev;
    int32_t dtype, mtype, awtype, rtype;
    int32_t envsel;                     /* 0 = amp, 1 = filtre */
    int32_t intv;                       /* intervalle du 2e oscillateur du synthe */
    int32_t l1w, l1d, l1r, l1a;         /* LFO 1 : forme, destination, vitesse, profondeur */
    int32_t l2w, l2d, l2r, l2a;
};
static struct patch p;

/* ------------------------------------------------------------- patches */
/* Un slot porte le sample ET tous les reglages de toutes les pages. SAVE
 * ecrit le patch courant dans le slot ; l'encodeur PRESETS rappelle un patch
 * complet, pas seulement un changement de sample. Un blob = 4 Ko, largement
 * de quoi tenir les seize patches (88 octets piece). */
#define PT_MAGIC 0x494D5032u   /* bump : la structure a change (LFO) */
struct ptsave { uint32_t magic, ver, cnt; struct patch pt[NBANK]; };
static struct patch PT[NBANK];
static struct ptsave PTS;
#include "user_patch.h"                 /* le bank archive de l'utilisateur, s'il existe */
#if HAVE_USER_PATCH
static const struct patch USER_PT[NBANK] = USER_PATCH_LIST;
#endif

/* Les quinze noms de patchs. Tableau a part, PAS un champ de struct patch : le
 * bank archive de l'utilisateur (user_patch.h) est un dump binaire du tableau
 * de patchs, donc ajouter un champ le rendrait illisible au premier flash. */
static const char *const PN[NBANK] = {
    "Social Machine", "L.A 2027", "Van halen Belt", "Gateway to heaven",
    "Duke Lepen", "ToyFatty", "Disorder", "Laggy Saggy", "Grandma from grave",
    "SEEEEGA", "8 inches bit", "xylfoun", "bonbahtantpi", "End of the road",
    "Post Generic"
};
static char toast[16];
static uint32_t toast_t;

static void say(const char *s, int32_t n)
{
    int32_t i = 0;
    while (s[i] && i < 9) { toast[i] = s[i]; i++; }
    toast[i++] = ' ';
    toast[i++] = (char)('0' + (n / 10) % 10);
    toast[i++] = (char)('0' + n % 10);
    toast[i] = 0;
    toast_t = fm1_ms ? fm1_ms : 1u;
}

static void sayt(const char *s)
{
    int32_t i = 0;
    while (s[i] && i < 15) { toast[i] = s[i]; i++; }
    toast[i] = 0;
    toast_t = fm1_ms ? fm1_ms : 1u;
}

static void pt_defaults(void)
{
    uint32_t i;
#if HAVE_USER_PATCH
    /* les reglages de l'utilisateur sont la valeur d'origine : un flash, un
     * factory reset ou un blob efface les retrouve tels quels */
    memcpy(PT, USER_PT, sizeof PT);
    PTS.magic = PT_MAGIC; PTS.ver = 1; PTS.cnt = NBANK;
    return;
#endif
    for (i = 0; i < NBANK; i++) {
        struct patch *q = &PT[i];
        memset(q, 0, sizeof *q);
        q->smp_lvl = 255; q->syn_lvl = 0; q->noi_lvl = 0; q->cutoff = 128;
        q->reso = 40; q->ftype = 0; q->fenv = 0;
        q->alg = 0;
        q->a1 = 4; q->d1 = 60; q->s1 = 200; q->r1 = 40;
        q->a2 = 2; q->d2 = 50; q->s2 = 60; q->r2 = 50;
        q->ntype = 0; q->oct = 0;
        q->viol = 90; q->dis = 0; q->awar = 0; q->rev = 0;
        q->dtype = 2; q->mtype = 0; q->awtype = 1; q->rtype = 2;   /* BITS vit dans AWARE */
        q->envsel = 0;
        q->intv = 0;
        q->l1w = 0; q->l1d = 1; q->l1r = 184; q->l1a = 0;
        q->l2w = 1; q->l2d = 3; q->l2r = 96; q->l2a = 0;
    }
    PTS.magic = PT_MAGIC; PTS.ver = 1; PTS.cnt = NBANK;
}

static void pt_init(void)
{
    pt_defaults();
    if (blob_load(0, &PTS, sizeof PTS) == 0 && PTS.magic == PT_MAGIC && PTS.cnt == NBANK)
        memcpy(PT, PTS.pt, sizeof PT);
    PTS.magic = PT_MAGIC; PTS.ver = 1; PTS.cnt = NBANK;
}

/* reglages d'interface : skin + portrait, dans leur propre blob (1) pour ne pas
 * dependre du patch courant */
#define SET_MAGIC 0x53455431u
struct setsave { uint32_t magic; int32_t skin, bg; };
static struct setsave SETS;
static void set_store(void)
{
    SETS.magic = SET_MAGIC; SETS.skin = gskin; SETS.bg = gbg;
    blob_save(1, &SETS, sizeof SETS);
}
static void set_init(void)
{
    SETS.magic = SET_MAGIC; SETS.skin = 0; SETS.bg = 1;
    if (blob_load(1, &SETS, sizeof SETS) == 0 && SETS.magic == SET_MAGIC) {
        gskin = SETS.skin; gbg = SETS.bg;
    }
    set_skin(gskin);
}

static void pt_store(void)
{
    memcpy(PTS.pt, PT, sizeof PT);
    PTS.magic = PT_MAGIC; PTS.ver = 1; PTS.cnt = NBANK;
    blob_save(0, &PTS, sizeof PTS);
}

/* Factory reset : les seize slots reviennent a la valeur d'origine (celle du
 * firmware), les reglages globaux (portrait) ne bougent pas. */
static void pt_factory(void)
{
    pt_defaults();
    pt_store();
}

#define NV 4u
static struct {
    uint32_t pos, step;                 /* couche sample */
    uint32_t ph1, ph2, inc1, inc2;      /* oscillateurs */
    int32_t  ea, ef;                    /* enveloppes, Q8 : 32767 << 8 = plein */
    int32_t  sa, sf;                    /* etats ADSR */
    int32_t  y1, y2, y3, y4;            /* filtre : quatre poles */
    int32_t  nz, nz2;
    uint32_t age;                       /* ordre d'allocation, pour voler la plus ancienne */
    uint8_t  gate, note, src;           /* src : 0 clavier / MIDI, 1 sequenceur, 2 ecoute */
    uint16_t pit;                       /* enveloppe de hauteur : attaque qui tombe */
} v[NV];
static uint32_t ages, rndst = 0x1234567u;

/* echelle Moog : g tel que chaque pole soit a -3 dB a fc (30 Hz .. 16 kHz), Q15 */
static const uint16_t F_COEF[129] = {
    140u, 147u, 154u, 162u, 170u, 179u, 187u, 197u, 207u, 217u,
    228u, 239u, 251u, 264u, 277u, 291u, 306u, 321u, 337u, 354u,
    371u, 390u, 410u, 430u, 451u, 474u, 498u, 522u, 548u, 576u,
    605u, 635u, 666u, 699u, 734u, 771u, 809u, 849u, 891u, 935u,
    981u, 1030u, 1081u, 1134u, 1190u, 1249u, 1310u, 1375u, 1443u, 1513u,
    1588u, 1665u, 1747u, 1832u, 1921u, 2015u, 2113u, 2215u, 2322u, 2435u,
    2552u, 2675u, 2803u, 2937u, 3078u, 3224u, 3377u, 3537u, 3704u, 3879u,
    4061u, 4250u, 4448u, 4654u, 4869u, 5093u, 5326u, 5568u, 5820u, 6082u,
    6354u, 6636u, 6929u, 7233u, 7547u, 7873u, 8210u, 8559u, 8918u, 9289u,
    9672u, 10066u, 10471u, 10887u, 11314u, 11752u, 12200u, 12658u, 13125u, 13600u,
    14084u, 14576u, 15074u, 15577u, 16086u, 16598u, 17112u, 17628u, 18144u, 18658u,
    19170u, 19678u, 20181u, 20676u, 21163u, 21640u, 22105u, 22558u, 22997u, 23420u,
    23827u, 24216u, 24586u, 24936u, 25265u, 25572u, 25856u, 26116u, 26350u,
};

static const uint32_t INC_C9[12] = {
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};

static int32_t sineq(uint32_t ph)
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}
static int32_t soft(int32_t x)
{
    if (x > 16384) return 16384 + ((x - 16384) * 10922 >> 15);
    if (x < -16384) return -16384 + ((x + 16384) * 10922 >> 15);
    return x;
}

/* 0 sine, 1 triangle, 2 saw, 3 square, 4 pulse 25% */
static int32_t osc_wave(uint32_t ph, int32_t w)
{
    int32_t x;
    switch (w) {
    case 0: return sineq(ph);
    case 1:
        x = (int32_t)(ph >> 16);
        x = x < 16384 ? x : 32767 - x;
        return (x * 4) - 32768;
    case 2: return 2 * (int32_t)(ph >> 16) - 32767;
    case 3: return (ph & 0x80000000u) ? 32767 : -32767;
    default: return ((int32_t)(ph >> 16) < 8192) ? 32767 : -32767;
    }
}

/* Une paire de formes d'ondes, pas deux boutons separes : chaque algorithme
 * change LES DEUX oscillateurs, l'intervalle du second et le dosage FM. C'est
 * ce qui les rend vraiment differents a l'oreille. */
static const struct { uint8_t w1, w2; int8_t semi; uint8_t fm; const char *nm; } ALG[8] = {
    {2, 2,   0,  0, "SAW+SAW"},
    {2, 3,   0,  0, "SAW+SQR"},
    {3, 3,   0,  0, "SQR+SQR"},
    {1, 2,   0,  0, "TRI+SAW"},
    {0, 3,  12,  0, "SIN+SQR+"},
    {2, 4,   0, 34, "SAW+FM"},
    {3, 0, -12,  0, "SQR+SIN-"},
    {4, 4,   7,  0, "PUL+PUL"}
};
/* 2^(n/12) en Q15 pour n = -12 .. +12 */
static const uint16_t SEMI[25] = {
    16384, 17357, 18387, 19478, 20633, 21859, 23157, 24531, 25986, 27528, 29161, 30893, 32768,
    34714, 36773, 38956, 41268, 43720, 46316, 49067, 51974, 55065, 58337, 61805, 65468
};
/* demi-tons du 2e oscillateur : tierce mineure, quinte, septieme, octaves */
static const int8_t IVS[6] = {0, 3, 7, 10, 12, -12};


/* ---- LFO : deux modulateurs, six destinations ---- */
static const char *const LW[5] = {"SINE", "TRI", "SAW", "SQR", "RND"};
static const char *const LD[11] = {"OFF", "CUTOFF", "RESO", "PITCH", "SMP", "SIN",
                                   "NOISE", "VIOL", "DISOR", "AWARE", "REVERB"};
/* increment de phase par echantillon : 20 Hz (cran 0) a 0,05 Hz (cran 255),
 * echelle logarithmique — c'est la seule facon d'avoir les deux extremes */
static const uint32_t LINC[32] = {
    2921746, 2746005, 2494400, 2222903, 1952441, 1694477, 1455478, 1238778,
    1045638,  875931,  728624,  602122,  494521,  403787,  327880,  264842,
     212848,  170235,  135523,  107406,   84755,   66602,   52126,   40636,
      31557,   24417,   18823,   14460,   11070,    8447,    6424,    4870,
};

/* periode du LFO en ms pour l'affichage (20 Hz -> 50 ms, 0,05 Hz -> 20 s) */
static int32_t lfo_ms(int32_t k)
{
    uint32_t per = 0xFFFFFFFFu / LINC[(k >> 3) & 31];   /* echantillons par cycle */
    return (int32_t)(per * 1000u / 44100u);
}

/* ---------------------------------------------------------------- enveloppes */
#define ENV_FS ((int32_t)32767 << 8)

/* 0..255 -> millisecondes, quadratique : les temps courts restent utilisables
 * et la fin de course donne les tenues longues (attaque 3 s, release 6 s). */
static int32_t knob_ms(int32_t k, int32_t base, int32_t span)
{
    if (k < 0) k = 0;
    if (k > 255) k = 255;
    return base + (k * k * span) / 65025;
}

/* millisecondes -> increment par frame, Q8 */
static int32_t env_rate(int32_t ms)
{
    if (ms < 1) ms = 1;
    return 83883520 / (ms * 441);
}

static int32_t adsr(int32_t *val, int32_t *stage, int32_t gate,
                    int32_t ra, int32_t rd, int32_t sus, int32_t rr)
{
    if (gate) {
        if (*stage == 0 || *stage == 4) *stage = 1;
        if (*stage == 1) {
            *val += ra;
            if (*val >= ENV_FS) { *val = ENV_FS; *stage = 2; }
        } else if (*stage == 2) {
            *val -= rd;
            if (*val <= sus) { *val = sus; *stage = 3; }
        } else {
            *val = sus;
        }
    } else {
        if (*stage != 0 && *stage != 5) *stage = 5;
        if (*stage == 5) {
            *val -= rr;
            if (*val <= 0) { *val = 0; *stage = 0; }
        }
    }
    return *val;
}

/* ---------------------------------------------------------------- voix */
static void voice_on(uint32_t vi, uint32_t note, uint32_t src)
{
    const bank_t *b = &BANK[cur % NBANK];
    uint32_t inc_n, inc_s, inc_r;
    int32_t det, nn;
    if (note > 127u) return;
    nn = (int32_t)note + p.oct * 12;                    /* boutons OCT- / OCT+ */
    if (nn < 0) nn = 0; else if (nn > 127) nn = 127;
    inc_n = INC_C9[nn % 12u] >> (10u - nn / 12u);
    inc_s = inc_n >> 1;                                 /* le synthe une octave sous le sample */
    inc_r = INC_C9[b->root % 12u] >> (10u - b->root / 12u);
    v[vi].step = (uint32_t)(((uint64_t)inc_n << 15) / inc_r);
    v[vi].pos = 0;
    v[vi].ph1 = 0;
    v[vi].ph2 = 0x40000000u;
    v[vi].inc1 = inc_s;
    det = (int32_t)vi - 2;                              /* desaccord par voix : pas de battement carre */
    {
        /* l'intervalle remplace l'ecart fixe de la paire d'ondes : il reste
         * mesure depuis la meme fondamentale que le sample (le synthe est une
         * octave dessous), donc tout est accorde */
        int32_t sm = IVS[p.intv % 6];
        if (!sm) sm = ALG[p.alg & 7].semi;
        v[vi].inc2 = (uint32_t)(((int64_t)inc_s * SEMI[sm + 12] >> 15)
                                + ((int32_t)inc_s * det >> 9));
    }
    v[vi].pit = 2600u;                                  /* ~1,3 demi-ton qui retombe en 40 ms */
    v[vi].gate = 1;
    v[vi].note = (uint8_t)note;
    v[vi].src = (uint8_t)src;
    v[vi].sa = 0; v[vi].sf = 0;
    v[vi].ea = 0; v[vi].ef = 0;
    v[vi].y1 = 0; v[vi].y2 = 0; v[vi].y3 = 0; v[vi].y4 = 0;
    v[vi].age = ++ages;
}
static void voice_off(uint32_t vi) { v[vi].gate = 0; }
static void all_off(void) { uint32_t i; for (i = 0; i < NV; i++) v[i].gate = 0; }

/* relache seulement les voix du clavier qui jouent CETTE note : relacher une
 * touche ne doit jamais couper les autres notes, ni les pas du sequenceur */
static void note_off(uint32_t note)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (v[i].gate && !v[i].src && v[i].note == (uint8_t)note)
            v[i].gate = 0;
}

/* fin d'un pas de sequence : le pas precedent doit relacher, sinon les notes
 * s'empilent et le riff devient un bourdon de quatre voix */
static void seq_release(void)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (v[i].gate && v[i].src == 1u) v[i].gate = 0;
}

/* note d'ecoute (changement de preset) : elle ne doit jamais rester accrochee,
 * sinon elle tourne en boucle et vole une voix pour toujours */
static void prev_release(void)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (v[i].gate && v[i].src == 2u) v[i].gate = 0;
}

/* allocation : meme note deja tenue -> on la reprend ; sinon voix libre ;
 * sinon la plus basse en enveloppe (donc la moins audible), puis la plus ancienne */
static void play(uint32_t note, uint32_t src)
{
    uint32_t i, pick = 0;
    int32_t best_e = 0x7FFFFFFF;
    uint32_t best_a = 0xFFFFFFFFu;

    for (i = 0; i < NV; i++) {
        if (v[i].gate && v[i].src == (uint8_t)src && v[i].note == (uint8_t)note) {
            voice_on(i, note, src);
            return;
        }
    }
    for (i = 0; i < NV; i++) {
        if (v[i].ea < best_e || (v[i].ea == best_e && v[i].age < best_a)) {
            best_e = v[i].ea;
            best_a = v[i].age;
            pick = i;
        }
    }
    voice_on(pick, note, src);
}

static int32_t noise_gen(uint32_t vi, int32_t ty)
{
    int32_t w;
    rndst ^= rndst << 13; rndst ^= rndst >> 17; rndst ^= rndst << 5;
    w = (int32_t)(rndst >> 16) - 32768;
    if (ty == 0) return w;                                  /* blanc */
    if (ty == 1) {                                          /* rose */
        v[vi].nz2 += (w - v[vi].nz2) >> 5;
        return v[vi].nz2 * 3;
    }
    if (ty == 2) {                                          /* metal */
        if ((rndst & 0xFFu) < 24u) v[vi].nz = w;
        return v[vi].nz;
    }
    if (ty == 3) return (w >> 6) << 6;                      /* digital */
    if ((rndst & 0x3FFu) > 1010u) v[vi].nz = w;             /* crackle */
    return v[vi].nz >> 1;
}

/* ---------------------------------------------------------------- fx */
#define DBUF 4096u
static signed short dl[DBUF] __attribute__((section(".pool")));
static uint32_t dw;

/* GLITCH : une machine a tranches. On garde une demi-seconde de signal, et
 * toutes les quelques dizaines de millisecondes la tranche suivante decide de
 * ce qu'elle fait : stutter, marche arriere, saut de vitesse, crush, silence.
 * Le potard DISORDER regle a la fois la frequence des tranches et la violence
 * des modes choisis, donc a 0 on entend le son sec et a fond une machine. */
#define GLBUF 16384u
static int16_t gl_buf[GLBUF] __attribute__((section(".pool")));
static uint32_t gl_w, gl_len, gl_rd, gl_seed = 0x2A3Bu;
static int32_t gl_step = 65536, gl_dir = 1, gl_crush, gl_gate;
static uint32_t gl_rnd(void)
{
    gl_seed = gl_seed * 1103515245u + 12345u;
    return gl_seed >> 8;
}

/* compensation de niveau par algo (Q8), mesuree sur huit positions du bouton
 * VIOLENCE : sans elle les distos sortent 3 a 4 fois trop fort. Les circuits
 * etant non lineaires, la table suit la position. */
static const uint16_t DMK[7][8] = {
    {256, 256, 256, 256, 256, 256, 256, 256},   /* OFF   */
    { 44,  68,  56,  46,  68,  62,  53,  44},   /* RAT   */
    { 51,  62,  43,  31,  40,  34,  27,  21},   /* MUFF  */
    {171, 264, 234, 209, 262, 249, 227, 197},   /* TS9   */
    { 64, 134, 136, 195, 135, 134, 137, 192},   /* FUZZ  */
    { 23,  54,  48,  40,  64,  54,  49,  44},   /* RIOT  */
    {256, 249, 258, 273, 239, 249, 261, 270},   /* CRUSH */
};

/* ---- distorsions : six circuits, chacun avec sa topologie ---- */
static int32_t d_hp, d_lp, d_lp2, d_bp1, d_bp2;

/* passe-bas un pole, k en Q15 (k = 1 - exp(-2*pi*fc/fs)) */
static int32_t dlp(int32_t *st, int32_t x, int32_t k)
{
    *st += (int32_t)(((int64_t)k * (x - *st)) >> 15);
    return *st;
}

#define CLIPF(x, l) ((x) > (l) ? (l) : ((x) < -(l) ? -(l) : (x)))

static int32_t dist(int32_t x, int32_t ty, int32_t amt)
{
    int32_t y, g;
    if (ty == 0 || amt == 0) return x;
    if (ty == 1) {
        /* RAT : op-amp a gain enorme, diodes dures a la masse, filtre passe-bas
         * qui se ferme quand on pousse (c'est lui qui fait le grain du Rat) */
        g = 2 + (amt >> 3);                          /* x2 .. x33 */
        y = x - dlp(&d_hp, x, 900);                  /* ~60 Hz hors du clipper */
        y = CLIPF(y * g, 25000);
        y = dlp(&d_lp, y, 14000 - (amt << 4));       /* 6 kHz .. 1,2 kHz */
        y = dlp(&d_lp2, y, 14000 - (amt << 4));
        return y * 2;
    }
    if (ty == 2) {
        /* MUFF : deux etages de clipping doux en cascade, gras, creux medium */
        g = 3 + (amt >> 4);
        y = x - dlp(&d_hp, x, 700);                  /* ~50 Hz */
        y = soft(y * g);
        y = soft((y * (2 + (amt >> 5))) >> 1);
        {
            int32_t band = dlp(&d_bp1, y, 2600) - dlp(&d_bp2, y, 900);
            y = y - (band >> 1);                     /* creux vers 600-800 Hz */
        }
        return y * 2;
    }
    if (ty == 3) {
        /* TS9 : le grave est coupe AVANT de clipper (le son reste serre),
         * clip dissymetrique, et une part de son clair reste melangee */
        g = 4 + (amt >> 3);
        y = x - dlp(&d_hp, x, 2400);                 /* ~720 Hz */
        y = soft(y * g);
        if (y > 14000) y = 14000 + ((y - 14000) >> 2);
        if (y < -9000) y = -9000 + ((y + 9000) >> 2);
        return (y + x) >> 1;
    }
    if (ty == 4) {
        /* FUZZ : dissymetrique et affame — les petits signaux s'eteignent,
         * d'ou le cote crache et gate de la Fuzz Face */
        g = 6 + (amt >> 2);
        y = x * g;
        if (y > 21000) y = 21000;
        else if (y < -11000) y = -11000;
        if (y < 1500 && y > -1500) y >>= 2;
        return y;
    }
    if (ty == 5) {
        /* RIOT : deux etages, diodes LED (seuil haut : ca clippe plus tard et
         * plus dur, donc plus de dynamique), tone apres */
        g = 3 + (amt >> 4);
        y = x - dlp(&d_hp, x, 1500);                 /* ~450 Hz */
        y = soft(y * g);
        y = CLIPF(y * (2 + (amt >> 3)), 27000);
        y = dlp(&d_lp, y, 9000 + ((255 - amt) << 5));
        return y * 2;
    }
    {
        /* CRUSH : reduction de bits, arrondie (la troncature tuait le niveau) */
        int32_t b = (amt * 6) >> 8;
        if (!b) return x;
        return ((x + (1 << (b - 1))) >> b) << b;
    }
}


/* ---------------------------------------------------------------- reverb */
/* FDN a quatre lignes, un echantillon sur deux (22,05 kHz), d'apres le HALL du
 * firmware M-VAVE : deux allpasses diffusent la source, quatre lignes de
 * longueurs premieres entre elles tournent, melangees par une matrice de
 * Hadamard (chacune alimente les trois autres), amorties par un passe-bas.
 * La moitie du taux double la longueur des lignes a memoire egale et divise le
 * travail par deux ; la queue perd juste au-dessus de 10 kHz, comme une salle. */
#define RV_LA 547u
#define RV_LB 593u
#define RV_LC 673u
#define RV_LD 743u
#define RV_OA 0
#define RV_OB ((int32_t)RV_LA)
#define RV_OC ((int32_t)(RV_LA + RV_LB))
#define RV_OD ((int32_t)(RV_LA + RV_LB + RV_LC))
static int16_t rv_buf[RV_LA + RV_LB + RV_LC + RV_LD] __attribute__((section(".pool")));
static int16_t rv_ap[438] __attribute__((section(".pool")));
static uint16_t rv_i[4], rv_j[2];
static int32_t rv_lp[4];
static uint32_t rv_h;
static int32_t rv_prev, rv_dc, rv_dcl, rv_dcr;
/* shimmer : deux tetes de lecture qui remontent le temps (=> une octave au
 * dessus), fenetres triangulaires complementaires pour que le recollement ne
 * claque pas. Le resultat est reinjecte dans l'envoi de la reverb. */
static int16_t sh_buf[4096] __attribute__((section(".pool")));
static uint32_t sh_w;
static int32_t sh_d = 3584;
static int32_t sh_lp;   /* les coupe-continu sont en Q8 :
                                                  * en entier, le reste ne descend pas
                                                  * sous 512 et laisse une continue */
/* Chaque algo a sa topologie, pas seulement son temps de queue : c'est ce qui
 * les rend reconnaissables. ROOM est court, amorti, coupe le grave et ne tient
 * que sur ses reflexions precoces (boxy) ; PLATE est brillant et dense ;
 * HALL a un long pre-delai, des reflexions rares et une queue de 4,6 s ;
 * SHIMMER garde l'octave reinjectee. Le FDN tourne a 22,05 kHz (un echantillon
 * sur deux) : pre-delai et reflexions sont donc comptes dans cette horloge. */
struct rvcfg {
    uint16_t g[4];        /* gain par ligne pour un RT60 commun */
    uint16_t hp;          /* passe-haut dans la boucle, Q15 (0 = aucun) */
    uint16_t pre;         /* pre-delai, echantillons 22 kHz */
    uint16_t early;       /* gain des reflexions precoces, Q8 */
    uint16_t width;       /* largeur stereo, Q8 : 256 = normal */
    uint16_t trim;        /* correction de niveau, Q8 */
    uint8_t damp;         /* passe-bas d'amortissement, decalage */
};
static const struct rvcfg RVX[4] = {
    /* ROOM 0,8 s nominal : amorti, pre-delai 3 ms, reflexions fortes et etroites,
     * largeur 0,25 -> une boite, pas une salle. */
    { {26450, 25978, 25176, 24496},  555,  66, 210, 0x40, 256, 3 },
    /* PLATE 2,2 s : brillant, dense, coupe sous 70 Hz */
    { {30300, 30100, 29760, 29460},  921, 176,  70, 0xE0, 256, 2 },
    /* HALL 6,0 s nominal : pre-delai 30 ms, tres peu amorti (le sombre mange la
     * queue), largeur 1,33 pour que la queue deborde des deux cotes */
    { {31847, 31770, 31646, 31533},  371, 662,  40, 0x154,  92, 1 },
    /* SHIMMER 9,0 s : le moins amorti des quatre */
    { {32150, 32099, 32009, 31931},    0,  88,   0, 0x100, 100, 1 }
};
static const uint16_t RV_TAP[5] = {68, 126, 207, 304, 432};   /* 3,1 .. 19,6 ms */
#define RV_PRE 1024
static int16_t rv_pre[RV_PRE] __attribute__((section(".pool")));
static uint16_t rv_pw;
static int32_t rv_hp[4];
/* la reverb ne doit pas changer le niveau du patch : facteur mesure a chaque
 * palier (le mix sec+humide montait jusqu'a +8 dB a fond) */
static const uint16_t RVC[16] = {256, 252, 248, 252, 255, 241, 225, 232,
                                234, 236, 237, 241, 245, 232, 218, 204};

static uint32_t lph1, lph2, lsh1 = 48271u, lsh2 = 16807u;

/* la voix qui hurle (mode DONT TOUCH) : un one-shot en flash, lu a 22,05 kHz
 * donc un pas de 0,5, et melange par-dessus le moteur courant */
static uint32_t vc_pos = 0xFFFFFFFFu;
#define VC_END ((uint32_t)VC_TOUCH_LEN << 16)
static void vc_mix(int32_t *out, uint32_t n)
{
    uint32_t i;
    if (vc_pos >= VC_END) return;
    for (i = 0; i < n && vc_pos < VC_END; i++) {
        uint32_t p = vc_pos >> 16, fr = vc_pos & 0xFFFFu;
        int32_t a = vc_touch[p];
        int32_t b = vc_touch[p + 1u < VC_TOUCH_LEN ? p + 1u : p];
        int32_t s = (a + (((b - a) * (int32_t)fr) >> 16)) * 150 >> 8;
        out[2u * i] += s;
        out[2u * i + 1u] += s;
        vc_pos += 32768u;
    }
    if (vc_pos >= VC_END) vc_pos = 0xFFFFFFFFu;
}

/* une valeur de LFO par echantillon, -32768 .. +32767 */
static int32_t lfo_tick(uint32_t *ph, uint32_t inc, int32_t w, uint32_t *sh)
{
    uint32_t old = *ph;
    int32_t x;
    static int32_t shv;
    *ph += inc;
    if (w == 0) return sineq(*ph);
    if (w == 1) { x = (int32_t)(*ph >> 16); x = x < 16384 ? x : 32767 - x; return (x * 4) - 32768; }
    if (w == 2) return 2 * (int32_t)(*ph >> 16) - 32767;
    if (w == 3) return (*ph & 0x80000000u) ? 32767 : -32767;
    if (*ph < old) {                          /* echantillon bloque : une valeur par tour */
        *sh ^= *sh << 13; *sh ^= *sh >> 17; *sh ^= *sh << 5;
        shv = (int32_t)(*sh >> 16) - 32768;   /* bipolarise : sinon tout partait vers le haut */
    }
    return shv;
}
static void engine_audio(int32_t *out, uint32_t n)
{
    const bank_t *b = &BANK[cur % NBANK];
    int32_t smp = p.smp_lvl, syn = p.syn_lvl;
    int32_t alg = p.alg & 7, nty = p.ntype;
    int32_t o1w = ALG[alg].w1, o2w = ALG[alg].w2, fm = ALG[alg].fm;
    int32_t ty = p.dtype, amt0 = p.viol, mt = p.mtype, mam = p.dis, aw = p.awar, rvm = p.rev;
    int32_t ra1 = env_rate(knob_ms(p.a1, 1, 3000)), rd1 = env_rate(knob_ms(p.d1, 5, 4000));
    int32_t rr1 = env_rate(knob_ms(p.r1, 8, 3500));
    int32_t ra2 = env_rate(knob_ms(p.a2, 1, 3000)), rd2 = env_rate(knob_ms(p.d2, 5, 4000));
    int32_t rr2 = env_rate(knob_ms(p.r2, 8, 3500));
    int32_t s1 = (p.s1 * 32767 >> 8) << 8, s2 = (p.s2 * 32767 >> 8) << 8;
    int32_t reso = p.reso * 668;                    /* 0 .. 5.2 en Q15 : au-dela de ~4 le filtre s'auto-oscille */
    int32_t fenv = p.fenv, ftype = p.ftype;
    int32_t nz = (int32_t)(((int64_t)p.noi_lvl * p.noi_lvl * p.noi_lvl) / 65025);   /* cubique : 20 % = 0,8 % */
    int32_t rtype = p.rtype, awtype = p.awtype, rev = p.rev;   /* rev : cf. rvm modulable */
    uint32_t i;
    static uint32_t ph, hold, gph;
    static int32_t dc1, dc2, acc_hold, rv_sl, rv_sr, ddec, dhold, cutz;

    for (i = 0; i < n; i++) {
        uint32_t k;
        int32_t acc = 0, wet, dith;
        int32_t dcut = 0, dres = 0, dvio = 0, pmul = 32768, smul = 32768, ymul = 32768;
        int32_t ddis = 0, daw = 0, drev = 0, nmul = 32768;
        int32_t zz;
        for (zz = 0; zz < 2; zz++) {
            int32_t dv, da, dd;
            if (!zz) { dd = p.l1d; da = p.l1a; if (!dd || !da) continue;
                       dv = lfo_tick(&lph1, LINC[(p.l1r >> 3) & 31], (p.l1w % 5), &lsh1); }
            else     { dd = p.l2d; da = p.l2a; if (!dd || !da) continue;
                       dv = lfo_tick(&lph2, LINC[(p.l2r >> 3) & 31], (p.l2w % 5), &lsh2); }
            switch (dd) {
            case 1: dcut += (dv * da) >> 17; break;        /* +-64 crans de cutoff */
            case 2: dres += (dv * da) >> 19; break;        /* +-16 crans de reso */
            case 3: pmul += (dv * da) >> 12; break;        /* +-1 demi-ton */
            case 4: smul += (dv * da) >> 8; break;         /* tremolo */
            case 5: ymul += (dv * da) >> 8; break;
            case 6: nmul += (dv * da) >> 8; break;         /* tremolo du bruit */
            case 7: dvio += (dv * da) >> 16; break;        /* +-128 de violence */
            case 8: ddis += (dv * da) >> 16; break;        /* +-128 de disorder */
            case 9: daw += (dv * da) >> 16; break;         /* +-128 d'awareness */
            case 10: drev += (dv * da) >> 16; break;       /* +-128 de reverb */
            default: break;
            }
        }
        if (smul < 0) smul = 0; else if (smul > 65536) smul = 65536;
        if (ymul < 0) ymul = 0; else if (ymul > 65536) ymul = 65536;
        if (nmul < 0) nmul = 0; else if (nmul > 65536) nmul = 65536;
        mam += ddis; if (mam < 0) mam = 0; else if (mam > 255) mam = 255;
        aw  += daw;  if (aw  < 0) aw  = 0; else if (aw  > 255) aw  = 255;
        rvm += drev; if (rvm < 0) rvm = 0; else if (rvm > 255) rvm = 255;
        if (pmul < 20000) pmul = 20000; else if (pmul > 46000) pmul = 46000;
        rndst ^= rndst << 13; rndst ^= rndst >> 17; rndst ^= rndst << 5;
        dith = (int32_t)((rndst >> 20) & 0x7u) - 3;      /* +-3 en Q3 : graine de self-oscillation */
        for (k = 0; k < NV; k++) {
            int32_t o1, o2, s, m, f;
            int32_t ea = adsr(&v[k].ea, &v[k].sa, v[k].gate, ra1, rd1, s1, rr1);
            int32_t ef = adsr(&v[k].ef, &v[k].sf, v[k].gate, ra2, rd2, s2, rr2);
            if (!ea && !v[k].gate) continue;

            /* couche sample : boucle de sustain cuite dans le sample (b->loop) */
            s = 0;
            if (smp) {
                uint32_t pos = v[k].pos >> 16u, nx;
                if (pos < b->len) {
                    int32_t a0 = b->d[pos], a1, fr;
                    nx = pos + 1u;
                    if (nx >= b->len) nx = b->loop ? b->loop : pos;
                    a1 = b->d[nx];
                    fr = (int32_t)(v[k].pos & 0xFFFFu);
                    s = (int32_t)(((int64_t)(a0 + (((a1 - a0) * fr) >> 16)) * smp * smul) >> 23);
                    v[k].pos += v[k].step;
                    if (b->loop) {
                        while ((v[k].pos >> 16u) >= b->len)
                            v[k].pos -= (b->len - b->loop) << 16;
                    } else if ((v[k].pos >> 16u) >= b->len) {
                        v[k].pos = b->len << 16;
                    }
                }
            }

            /* couche synthese */
            o1 = osc_wave(v[k].ph1, o1w);
            o2 = osc_wave(v[k].ph2, o2w);
            if (fm) v[k].ph1 += (uint32_t)(int32_t)(((int64_t)v[k].inc1 * o2 >> 15) * fm >> 8);
            {
                uint32_t i1 = (uint32_t)(((int64_t)v[k].inc1 * pmul) >> 15);
                uint32_t i2 = (uint32_t)(((int64_t)v[k].inc2 * pmul) >> 15);
                if (v[k].pit) {                         /* la hauteur tombe : le coup de sub */
                    int32_t pv = (int32_t)v[k].pit;
                    i1 += (uint32_t)(((int32_t)(i1 >> 12) * pv) >> 3);
                    i2 += (uint32_t)(((int32_t)(i2 >> 12) * pv) >> 3);
                    v[k].pit = pv > 3 ? (uint16_t)(pv - 3) : 0;
                }
                v[k].ph1 += i1;
                v[k].ph2 += i2;
            }
            if (syn) {
                m = (o1 + o2) >> 1;
                /* Le drive etait (soft(m + m/2) * 3/2) : la somme des deux oscillateurs
                 * partait a 49 000 dans un coude fixe a 16 384, donc la distorsion
                 * pompait au rythme du battement du detune — ce qu'on entendait comme
                 * un LFO de saturation. Drive plus doux et sortie bornee. */
                m = soft(m + (m >> 2));
                if (m > 26000) m = 26000; else if (m < -26000) m = -26000;
                s += (int32_t)(((int64_t)m * syn * ymul) >> 23);
            }

            /* etage bruit : courbe quadratique, discret en debut de course */
            if (nz) s += (int32_t)(((int64_t)noise_gen(k, nty) * nz * nmul) >> 23);   /* nz : 0..255 */

            /* filtre echelle Moog 4 poles. Etats en Q3 (3 bits de resolution en
             * plus : sans ca, l'arrondi tue l'auto-oscillation). Le retour de
             * resonance est sature doucement : c'est lui qui fait le sifflement
             * crade quand on pousse RESO. */
            /* ef est en Q8 (0..32767<<8) et fenv 0..255 : il faut >>16 pour un
             * cutoff 0..128. Avec >>8 l'enveloppe poussait le cutoff a 128 des
             * la moindre valeur et le filtre semblait ne pas y repondre. */
            /* Le potard glisse (~12 ms) au lieu de sauter d'un cran a l'autre :
             * c'est ce qui enleve le zipper et l'aliasing quand on tourne vite.
             * L'enveloppe, elle, n'est pas lissee — sinon l'attaque du filtre
             * perdrait sa nervosite. */
            {
                int32_t kt = p.cutoff + dcut, ct, ci, cf, f0, f1;
                if (kt > 128) kt = 128; else if (kt < 0) kt = 0;
                cutz += ((kt << 8) - cutz) >> 10;
                ct = cutz + (((int32_t)(((int64_t)(ef >> 8) * fenv) >> 16)) << 8);
                if (ct < 0) ct = 0;
                else if (ct > (128 << 8)) ct = 128 << 8;
                ci = ct >> 8; cf = ct & 255;
                f0 = F_COEF[ci];
                f1 = F_COEF[ci < 128 ? ci + 1 : 128];
                f = f0 + (((f1 - f0) * cf) >> 8);
            }
            {
                int32_t rs = reso + (dres * 668);
                int32_t fb;
                if (rs < 0) rs = 0; else if (rs > 170340) rs = 170340;
                fb = (int32_t)(((int64_t)rs * v[k].y4) >> 15);   /* Q3, comme les etats */
                int32_t in;
                if (fb > 131072) fb = 131072; else if (fb < -131072) fb = -131072;   /* 16384 en Q0 */
                in = (s << 3) + dith - fb;
                v[k].y1 += (int32_t)(((int64_t)f * (in - v[k].y1)) >> 15);
                v[k].y2 += (int32_t)(((int64_t)f * (v[k].y1 - v[k].y2)) >> 15);
                v[k].y3 += (int32_t)(((int64_t)f * (v[k].y2 - v[k].y3)) >> 15);
                v[k].y4 += (int32_t)(((int64_t)f * (v[k].y3 - v[k].y4)) >> 15);
                if (v[k].y1 > 300000) v[k].y1 = 300000; else if (v[k].y1 < -300000) v[k].y1 = -300000;
                if (v[k].y2 > 300000) v[k].y2 = 300000; else if (v[k].y2 < -300000) v[k].y2 = -300000;
                if (v[k].y3 > 300000) v[k].y3 = 300000; else if (v[k].y3 < -300000) v[k].y3 = -300000;
                if (v[k].y4 > 300000) v[k].y4 = 300000; else if (v[k].y4 < -300000) v[k].y4 = -300000;
                if (ftype == 1) s = v[k].y2 >> 3;                       /* 12 dB */
                else if (ftype == 2) s = (v[k].y2 - v[k].y4) >> 3;      /* passe-bande */
                else if (ftype == 3) s = s - (v[k].y4 >> 3);            /* passe-haut */
                else s = v[k].y4 >> 3;                                  /* 24 dB */
            }

            acc += (s * (ea >> 8)) >> 15;
        }

        {
            int32_t amv = amt0 + dvio;              /* violence modulee par le LFO */
            int32_t ix, fr;
            if (amv < 0) amv = 0; else if (amv > 255) amv = 255;
            ix = (amv >> 5) > 7 ? 7 : (amv >> 5);
            fr = amv & 31;
            int32_t m0 = DMK[ty][ix];
            int32_t m1 = DMK[ty][ix < 7 ? ix + 1 : 7];
            int32_t mk = m0 + ((m1 - m0) * fr >> 5);
            /* A violence 0 la distorsion est contournee : le signal sort a son
             * niveau d'origine, donc la compensation doit valoir 1. Sans ca le
             * son tombait a 20 % des qu'on relachait la violence. */
            if (amv < 6) mk = 256 + ((mk - 256) * amv) / 6;
            acc = (dist(acc, ty, amv) * mk) >> 8;
        }

        wet = acc;
        if (mt == 1) {
            /* CHORUS : le balayage doit vivre. Avec un increment de 26 par
             * echantillon la sinusoide mettait une heure a faire un tour, donc
             * le chorus ne bougeait pas d'un poil. 70000 = 0,7 Hz. Le retard est
             * lu avec interpolation, sinon chaque pas du LFO fait un petit clic. */
            int32_t d, idx, fr, a0, a1;
            ph += 70000u + (uint32_t)mam * 120u;
            d = 380 + (int32_t)(((int64_t)(sineq(ph) + 32768) * 180) >> 16);
            idx = ((int32_t)dw - d) & (int32_t)(DBUF - 1);
            a0 = dl[idx];
            a1 = dl[(idx + 1) & (int32_t)(DBUF - 1)];
            fr = (int32_t)(dw - (uint32_t)d) & 0xFFFF;
            a1 = a0 + (((a1 - a0) * fr) >> 16);
            {   /* le taux de melange suit le potard disorder et part de ZERO : a
                 * disorder 0 on doit entendre le son sec, pas un chorus discret */
                int32_t mi = mam * 100;
                wet = (acc * (32768 - mi) >> 15) + (a1 * mi >> 15);
            }
        } else if (mt == 2) {                /* FLANGE */
            /* Comme le chorus : avec ph += 18 le balayage mettait une heure par
             * cycle, donc le flange etait un simple retard fixe et le potard
             * disorder ne pilotait rien. Ici mam regle la vitesse ET la
             * profondeur du balayage. */
            int32_t d, idx, w, dep, fb, mi;
            ph += 26000u + (uint32_t)mam * 500u;
            dep = 40 + ((mam * 260) >> 8);
            d = 24 + ((int32_t)(((int64_t)(sineq(ph) + 32768) * dep) >> 16));
            idx = (int32_t)(dw - (uint32_t)d) & (int32_t)(DBUF - 1);
            /* le retour part aussi de zero : a disorder 0 le flange ne doit pas
             * rester un peigne a 100 % de son mouille */
            fb = (mam * 23000) >> 8;
            w = acc + (dl[idx] * fb >> 15);
            if (w > 30000) w = 30000; else if (w < -30000) w = -30000;
            dl[dw] = (signed short)w;
            dw = (dw + 1u) & (DBUF - 1u);
            mi = mam * 100;
            wet = (acc * (32768 - mi) >> 15) + (w * mi >> 15);
        } else if (mt == 3) {                /* GLITCH : machine a tranches */
            int32_t out;
            gl_buf[gl_w & (GLBUF - 1u)] = (int16_t)acc;
            gl_w++;
            if (!gl_len) {
                uint32_t r = gl_rnd();
                int32_t inten = mam;                     /* 0 .. 255 */
                /* tranches courtes quand on pousse : 40 ms .. 180 ms */
                gl_len = 1500u + (r & 1023u) + (uint32_t)((255 - inten) * 14);
                r = gl_rnd();
                {
                    int32_t md = (int32_t)((r >> 3) % 8u);
                    if (inten < 60 && md > 1) md = (int32_t)(r & 1u);
                    else if (inten < 150 && md > 4) md = (int32_t)((r >> 5) & 3u);
                    gl_gate = 0; gl_crush = 0; gl_step = 65536; gl_dir = 1;
                    /* depart dans la demi-seconde precedente, jamais dans le futur */
                    gl_rd = ((gl_w - 2000u - (gl_rnd() % 12000u)) & (GLBUF - 1u)) << 16;
                    if (md == 2) gl_dir = -1;                     /* marche arriere */
                    else if (md == 3) gl_step = 98304;            /* 1,5x */
                    else if (md == 4) gl_step = 32768;            /* 0,5x */
                    else if (md == 5) gl_crush = 3 + (int32_t)((r >> 9) & 3u);
                    else if (md == 6) gl_gate = 1;                /* silence : le trou */
                }
            }
            out = gl_buf[(gl_rd >> 16) & (GLBUF - 1u)];
            if (gl_crush) out = ((out + (1 << (gl_crush - 1))) >> gl_crush) << gl_crush;
            if (gl_gate) out = 0;
            gl_rd = (uint32_t)((int32_t)gl_rd + gl_step * gl_dir);
            gl_len--;
            {   /* le sec reste present : a mi-course on entend le riff et ses debris.
                 * A disorder 0, mi = 0 : la machine est totalement hors circuit. */
                int32_t mi = mam * 100;
                wet = (acc * (32768 - mi) >> 15) + (out * mi >> 15);
            }
        }
        if (mt != 2) {
            dl[dw] = (signed short)acc;
            dw = (dw + 1u) & (DBUF - 1u);
        }

        /* AWARE : trois algos de destruction du signal */
        if (awtype == 1) {                       /* BITS : quantification + decimation */
            if (aw > 8) {
                /* 1 bit retire a 12 : a 8 bits la quantization seule ne
                 * s'entend pas sur un signal deja sature, il faut y ajouter
                 * l'echantillonnage bloque (le cote "vieux sampler") */
                int32_t sh = (aw * 12) >> 8;
                int32_t st = 1 + (aw >> 5);
                if (++ddec >= st) { ddec = 0; dhold = wet; }
                else wet = dhold;
                wet = (wet >> sh) << sh;
            }
        } else if (awtype == 2) {                /* GATE : hachage rythme */
            /* increment = 2^32 * f / 44100 : a 300 par echantillon le cycle
             * durait 24 000 secondes, donc la porte ne bougeait jamais */
            gph += (uint32_t)(97391 * (2 + ((aw * 22) >> 8)));
            if (!(gph & 0x80000000u)) wet = 0;
        } else if (aw > 24) {                    /* HOLD : echantillonneur bloque */
            uint32_t h = 1u + (aw >> 5);
            if (!hold) acc_hold = wet;
            if (++hold >= h) hold = 0;
            wet = acc_hold;
        }

        {
            int32_t t = wet - dc1 + ((dc2 * 32500) >> 15);
            dc1 = wet; dc2 = t; wet = t;
        }
        /* REVERB : envoi mono dans les lignes, retour stereo */
        if (!rvm) { rv_sl = 0; rv_sr = 0; rv_prev = 0; rv_dc = rv_dcl = rv_dcr = 0; }   /* pas de residu en sortie */
        if (rev) {
            rv_dc += ((wet << 8) - rv_dc) >> 9;          /* coupe-continu Q8 */
            int32_t snd = ((wet - (rv_dc >> 8)) * rvm) >> 8;   /* envoi 0..1 */
            if (rtype == 3) {                    /* SHIMMER : +1 octave dans la boucle */
                /* Fenetre de 2560 echantillons : plus elle est longue, moins le
                 * recollement des deux tetes s'entend (c'est le warble qui
                 * faisait "pas beau"). Le resultat est filtre avant d'etre
                 * reinjecte, sinon les aigus de l'octave s'empilent. */
                int32_t a, b, w1, d2, sm;
                if (sh_d < 1024 || sh_d > 3584) sh_d = 3584;
                a = sh_buf[(sh_w - (uint32_t)sh_d) & 4095u];
                d2 = 1024 + ((sh_d - 1024 + 1280) % 2560);
                b = sh_buf[(sh_w - (uint32_t)d2) & 4095u];
                w1 = ((sh_d - 1024) << 12) / 2560;          /* 0 .. 32768 */
                sm = (int32_t)((((int64_t)a * w1) + ((int64_t)b * (32768 - w1))) >> 15);
                sh_lp += (sm - sh_lp) >> 2;                 /* adoucit l'octave */
                snd += (snd >> 2) + ((sh_lp * 11) >> 5);
                snd = snd > 24000 ? 24000 : (snd < -24000 ? -24000 : snd);
                sh_d -= 1;
                if (sh_d < 1024) sh_d = 3584;
            }
            rv_h ^= 1u;
            if (!rv_h) {
                const struct rvcfg *cf = &RVX[rtype];
                int32_t x = (snd + rv_prev) >> 1, y, d0, d1, d2, d3, h0, h1, h2, h3;
                int32_t dp = cf->damp, inp, erl = 0, err = 0, mid, side;
                rv_prev = snd;
                /* pre-delai + source des reflexions precoces : une seule ligne,
                 * ecrite a l'horloge du FDN (22,05 kHz) */
                rv_pre[rv_pw & (RV_PRE - 1)] = (int16_t)x;
                inp = rv_pre[(uint32_t)(rv_pw - (int32_t)cf->pre) & (RV_PRE - 1)];
                if (cf->early) {
                    /* Reflexions precoces : cinq taps, polarites alternees, pannes
                     * opposees. C'est ce qui donne la boite (ROOM) et la densite
                     * (PLATE) ; le HALL n'en veut presque pas. */
                    int32_t e0 = rv_pre[(uint32_t)(rv_pw - (int32_t)RV_TAP[0]) & (RV_PRE - 1)];
                    int32_t e1 = rv_pre[(uint32_t)(rv_pw - (int32_t)RV_TAP[1]) & (RV_PRE - 1)];
                    int32_t e2 = rv_pre[(uint32_t)(rv_pw - (int32_t)RV_TAP[2]) & (RV_PRE - 1)];
                    int32_t e3 = rv_pre[(uint32_t)(rv_pw - (int32_t)RV_TAP[3]) & (RV_PRE - 1)];
                    int32_t e4 = rv_pre[(uint32_t)(rv_pw - (int32_t)RV_TAP[4]) & (RV_PRE - 1)];
                    int32_t g = cf->early;
                    erl = ((e0 + e2 - e3) * g) >> 8;
                    err = ((e1 + e3 - e0 - e4) * g) >> 8;
                }
                rv_pw++;
                x = inp;
                y = rv_ap[rv_j[0]] - ((x * 23170) >> 15);            /* allpass 0,707 */
                rv_ap[rv_j[0]] = (int16_t)(x + ((y * 23170) >> 15));
                if (++rv_j[0] >= 131u) rv_j[0] = 0;
                x = y;
                y = rv_ap[131 + rv_j[1]] - ((x * 23170) >> 15);
                rv_ap[131 + rv_j[1]] = (int16_t)(x + ((y * 23170) >> 15));
                if (++rv_j[1] >= 307u) rv_j[1] = 0;
                x = y;
                d0 = rv_buf[RV_OA + rv_i[0]];
                d1 = rv_buf[RV_OB + rv_i[1]];
                d2 = rv_buf[RV_OC + rv_i[2]];
                d3 = rv_buf[RV_OD + rv_i[3]];
                rv_lp[0] += (d0 - rv_lp[0]) >> dp; d0 = rv_lp[0];
                rv_lp[1] += (d1 - rv_lp[1]) >> dp; d1 = rv_lp[1];
                rv_lp[2] += (d2 - rv_lp[2]) >> dp; d2 = rv_lp[2];
                rv_lp[3] += (d3 - rv_lp[3]) >> dp; d3 = rv_lp[3];
                if (cf->hp) {                                       /* coupe-bas : le grave ne tourne pas dans la boucle */
                    rv_hp[0] += ((d0 - rv_hp[0]) * (int32_t)cf->hp) >> 15; d0 -= rv_hp[0];
                    rv_hp[1] += ((d1 - rv_hp[1]) * (int32_t)cf->hp) >> 15; d1 -= rv_hp[1];
                    rv_hp[2] += ((d2 - rv_hp[2]) * (int32_t)cf->hp) >> 15; d2 -= rv_hp[2];
                    rv_hp[3] += ((d3 - rv_hp[3]) * (int32_t)cf->hp) >> 15; d3 -= rv_hp[3];
                }
                h0 = (d0 + d1 + d2 + d3) >> 1;                      /* Hadamard 4x4 */
                h1 = (d0 - d1 + d2 - d3) >> 1;
                h2 = (d0 + d1 - d2 - d3) >> 1;
                h3 = (d0 - d1 - d2 + d3) >> 1;
                rv_buf[RV_OA + rv_i[0]] = (int16_t)(x + ((h0 * (int32_t)cf->g[0]) >> 15));
                rv_buf[RV_OB + rv_i[1]] = (int16_t)(x + ((h1 * (int32_t)cf->g[1]) >> 15));
                rv_buf[RV_OC + rv_i[2]] = (int16_t)(x + ((h2 * (int32_t)cf->g[2]) >> 15));
                rv_buf[RV_OD + rv_i[3]] = (int16_t)(x + ((h3 * (int32_t)cf->g[3]) >> 15));
                if (++rv_i[0] >= RV_LA) rv_i[0] = 0;
                if (++rv_i[1] >= RV_LB) rv_i[1] = 0;
                if (++rv_i[2] >= RV_LC) rv_i[2] = 0;
                if (++rv_i[3] >= RV_LD) rv_i[3] = 0;
                sh_buf[sh_w & 4095u] = (int16_t)x;
                sh_w++;
                rv_sl = (((d0 + d3) >> 1) * rvm >> 7) + erl;      /* retour : present sans noyer */
                rv_sr = (((d1 + d2) >> 1) * rvm >> 7) + err;
                /* largeur : Mid/Side, au-dela de 256 la queue deborde des cotes */
                mid = (rv_sl + rv_sr) >> 1;
                side = ((rv_sl - rv_sr) >> 1) * (int32_t)cf->width >> 8;
                rv_sl = (mid + side) * (int32_t)cf->trim >> 8;
                rv_sr = (mid - side) * (int32_t)cf->trim >> 8;
                rv_dcl += ((rv_sl << 8) - rv_dcl) >> 9; rv_sl -= rv_dcl >> 8;
                rv_dcr += ((rv_sr << 8) - rv_dcr) >> 9; rv_sr -= rv_dcr >> 8;
                /* plafond mou : a fond la queue depasserait la note et noierait le patch */
                if (rv_sl >  18000) rv_sl =  18000 + ((rv_sl - 18000) >> 4);
                if (rv_sl < -18000) rv_sl = -18000 + ((rv_sl + 18000) >> 4);
                if (rv_sr >  18000) rv_sr =  18000 + ((rv_sr - 18000) >> 4);
                if (rv_sr < -18000) rv_sr = -18000 + ((rv_sr + 18000) >> 4);
            }
        }
        wet = (wet * 211) >> 8;               /* marge avant le limiteur */
        wet = soft(wet);
        if (wet > 26000) wet = 26000; else if (wet < -26000) wet = -26000;
        {
            /* la compensation s'applique au mix complet : la reverb ne doit pas
             * faire monter ou descendre le niveau du patch */
            int32_t rj = rvm >> 4, rf = rvm & 15, rc;
            int32_t r0 = RVC[rj], r1 = RVC[rj < 15 ? rj + 1 : 15];
            rc = r0 + ((r1 - r0) * rf >> 4);
            rv_sl = (rv_sl * rc) >> 8;
            rv_sr = (rv_sr * rc) >> 8;
            wet = (wet * rc) >> 8;
        }
        out[2u * i] += (wet * (256 - (rvm >> 3)) >> 8) + rv_sl;   /* la reverb prend un peu la place du sec */
        out[2u * i + 1u] += wet + rv_sr;
    }
}

/* ---------------------------------------------------------------- mode EXCUSES */
/* Le synthe devient un petit sampler de chats : chaque touche lance un miaou.
 * Une dent de scie + du souffle passent dans un filtre a formant qui balaie
 * (le "mi" clair de l'attaque vers le "aou" grave), et la hauteur suit
 * l'enveloppe — c'est le contour montant/descendant qui fait entendre un chat
 * plutot qu'un bzz. Aucun sample : tout est calcule, donc chromatique d'office. */
static void cat_audio(int32_t *out, uint32_t n)
{
    uint32_t i, k;
    static int32_t lo[NV], ba[NV];
    static uint32_t cph[NV];
    int32_t ra = env_rate(8), rd = env_rate(300), rr = env_rate(90);
    for (i = 0; i < n; i++) {
        int32_t acc = 0;
        for (k = 0; k < NV; k++) {
            int32_t env, x, pm, fi, hi;
            uint32_t inc;
            if (!v[k].gate && !v[k].ea) continue;
            env = adsr(&v[k].ea, &v[k].sa, v[k].gate, ra, rd, 0, rr);
            if (env <= 0) continue;
            /* 0,85 au repos, 1,45 au pic : le miaou monte puis retombe */
            pm = 27852 + (((env >> 8) * 19748) >> 15);
            inc = (uint32_t)(((int64_t)v[k].inc1 * 2 * pm) >> 15);
            cph[k] += inc;
            x = osc_wave(cph[k], 2);
            rndst ^= rndst << 13; rndst ^= rndst >> 17; rndst ^= rndst << 5;
            x = (x + ((int32_t)((rndst >> 20) & 0x1FFu) - 255)) >> 1;   /* souffle */
            /* formant 500 Hz .. 4 kHz, serie du filtre a variable d'etat */
            fi = 55 + (((env >> 8) * 45) >> 15);
            if (fi < 40) fi = 40; else if (fi > 100) fi = 100;
            fi = F_COEF[fi];
            lo[k] += (fi * ba[k]) >> 15;
            hi = x - lo[k] - ((19660 * ba[k]) >> 15);
            ba[k] += (fi * hi) >> 15;
            if (lo[k] > 250000) lo[k] = 250000; else if (lo[k] < -250000) lo[k] = -250000;
            if (ba[k] > 250000) ba[k] = 250000; else if (ba[k] < -250000) ba[k] = -250000;
            acc += ((ba[k] >> 1) * (env >> 8)) >> 15;
        }
        acc = (acc * 211) >> 8;
        if (acc > 22000) acc = 22000; else if (acc < -22000) acc = -22000;
        out[2u * i] += acc;
        out[2u * i + 1u] += acc;
    }
}

static void app_audio(int32_t *out, uint32_t n)
{
    if (gcat) cat_audio(out, n);
    else engine_audio(out, n);
    vc_mix(out, n);
}

/* ---------------------------------------------------------------- ecran */
static const char *const DT[7] = {"OFF", "RAT", "MUFF", "TS9", "FUZZ", "RIOT", "CRUSH"};
static const char *const MT[4] = {"OFF", "CHORUS", "FLANGE", "GLITCH"};
static const char *const AT[3] = {"HOLD", "BITS", "GATE"};
static const char *const RT[4] = {"ROOM", "PLATE", "HALL", "SHIMMR"};
static const char *const FT[4] = {"LP24", "LP12", "BP", "HP"};
static const char *const IV[6] = {"OFF", "3RD", "5TH", "7TH", "OCT+", "OCT-"};
static const char *const NZF[5] = {"WHT", "PNK", "MET", "DIG", "CRK"};   /* pied de page : 8 px/char, 28 max */
static const char *const PG[4] = {"MAIN", "FX", "ENV", "LFO"};
static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static int32_t slen(const char *s)
{
    int32_t n = 0;
    while (s[n]) n++;
    return n;
}

/* trois caracteres, aligne a droite du champ (l'encre de FONT_L finit a 236) */
static void num3(char *d, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    d[0] = (char)('0' + (v / 100) % 10);
    d[1] = (char)('0' + (v / 10) % 10);
    d[2] = (char)('0' + v % 10);
    d[3] = 0;
    if (d[0] == '0') d[0] = ' ';
    if (d[0] == ' ' && d[1] == '0') d[1] = ' ';
}

static void num4(char *d, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 9999) v = 9999;
    d[0] = (char)('0' + (v / 1000) % 10);
    d[1] = (char)('0' + (v / 100) % 10);
    d[2] = (char)('0' + (v / 10) % 10);
    d[3] = (char)('0' + v % 10);
    d[4] = 0;
    if (d[0] == '0') d[0] = ' ';
    if (d[0] == ' ' && d[1] == '0') d[1] = ' ';
    if (d[1] == ' ' && d[2] == '0') d[2] = ' ';
}

/* ligne de niveau : libelle + jauge + valeur en pourcentage */
/* texte lisible par-dessus le portrait : une ombre pleine d'un pixel, puis l'encre.
 * Sans ca les points de tramage viennent manger les jambages des lettres. */
static void tx(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    int32_t dx, dy;
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++)
            if (dx || dy) cv_text(x + dx, y + dy, f, s, C_BG);
    cv_text(x, y, f, s, c);
}

static void rowp(int32_t y, const char *lab, int32_t val, int32_t max)
{
    char nb[4];
    int32_t v = max > 0 ? (val * 100 + max / 2) / max : 0;
    num3(nb, v);
    tx(6, y + 9, &FONT_S, lab, C_AM);
    /* un rail dessine, pas un aplat sombre : un rectangle plein trouait le portrait
     * a l'endroit des yeux */
    cv_rect(72, y + 12, 68, 1, C_MD);
    cv_rect(72, y + 21, 68, 1, C_MD);
    cv_rect(72, y + 12, 1, 10, C_MD);
    cv_rect(139, y + 12, 1, 10, C_MD);
    if (v > 0) cv_rect(74, y + 14, (v * 64) / 100, 6, C_AM);
    tx(184, y + 1, &FONT_L, nb, C_BRT);
}

/* duree en quatre caracteres : "85ms" sous 100 ms, sinon "1.8s" */
static void tfrm(char *d, int32_t ms)
{
    if (ms < 0) ms = 0;
    if (ms < 100) {
        d[0] = (char)('0' + (ms / 10) % 10);
        d[1] = (char)('0' + ms % 10);
        d[2] = 'm'; d[3] = 's'; d[4] = 0;
        if (d[0] == '0') d[0] = ' ';
    } else {
        int32_t t = (ms + 50) / 100;
        if (t > 99) t = 99;
        d[0] = (char)('0' + t / 10);
        d[1] = '.';
        d[2] = (char)('0' + t % 10);
        d[3] = 's'; d[4] = 0;
    }
}

/* ligne de temps : libelle + jauge + duree */
static void rowt(int32_t y, const char *lab, int32_t ms, int32_t max)
{
    char nb[5];
    int32_t v = max > 0 ? (ms * 100 + max / 2) / max : 0;
    tfrm(nb, ms);
    tx(6, y + 9, &FONT_S, lab, C_AM);
    /* un rail dessine, pas un aplat sombre : un rectangle plein trouait le portrait
     * a l'endroit des yeux */
    cv_rect(72, y + 12, 68, 1, C_MD);
    cv_rect(72, y + 21, 68, 1, C_MD);
    cv_rect(72, y + 12, 1, 10, C_MD);
    cv_rect(139, y + 12, 1, 10, C_MD);
    if (v > 0) cv_rect(74, y + 14, (v * 64) / 100, 6, C_AM);
    tx(168, y + 1, &FONT_L, nb, C_BRT);
}

/* ligne de choix : libelle + nom de l'algo, aligne a droite */
static void rows(int32_t y, const char *lab, const char *val)
{
    int32_t n = slen(val);
    tx(6, y + 9, &FONT_S, lab, C_AM);
    tx(236 - ((n - 1) * 16 + 20), y + 1, &FONT_L, val, C_BRT);
}

/* meme ligne, mais deux textes en FONT_S : pour les valeurs longues ou en
 * minuscules (@blonde_engie ne tient pas en FONT_L a droite d'un libelle) */
static void rows2(int32_t y, const char *lab, const char *val)
{
    tx(6, y + 9, &FONT_S, lab, C_AM);
    tx(232 - text_w(&FONT_S, val), y + 9, &FONT_S, val, C_BRT);
}

/* ---- gros chiffres a sept segments : le grand nombre du sequenceur ---- */
static void seg7(int32_t x, int32_t y, int32_t w, int32_t h, int32_t d, uint16_t c)
{
    static const uint8_t SD[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    int32_t t = h / 8, hh = h / 2;
    uint8_t b;
    if (t < 2) t = 2;
    if (d < 0) d = 0; else if (d > 9) d = 9;
    b = SD[d];
    if (b & 1)  cv_rect(x + t, y, w - 2 * t, t, c);                        /* haut */
    if (b & 2)  cv_rect(x + w - t, y + t, t, hh - t, c);                   /* haut-droit */
    if (b & 4)  cv_rect(x + w - t, y + hh, t, hh - t, c);                  /* bas-droit */
    if (b & 8)  cv_rect(x + t, y + h - t, w - 2 * t, t, c);                /* bas */
    if (b & 16) cv_rect(x, y + hh, t, hh - t, c);                          /* bas-gauche */
    if (b & 32) cv_rect(x, y + t, t, hh - t, c);                           /* haut-gauche */
    if (b & 64) cv_rect(x + t, y + hh - t / 2, w - 2 * t, t, c);           /* milieu */
}

/* un nombre entier centre sur x, sans zeros de tete */
static void segn(int32_t x, int32_t y, int32_t w, int32_t h, int32_t v, int32_t gap, uint16_t c)
{
    char d[4];
    int32_t n = 0, i, tot;
    if (v < 0) v = 0;
    if (v > 999) v = 999;
    if (v >= 100) d[n++] = (char)(v / 100);
    if (v >= 10) d[n++] = (char)((v / 10) % 10);
    d[n++] = (char)(v % 10);
    tot = n * w + (n - 1) * gap;
    x -= tot / 2;
    for (i = 0; i < n; i++) seg7(x + i * (w + gap), y, w, h, d[i], c);
}

/* nom de note : 53 = F3, 60 = C4 */
static void noten(char *d, int32_t n)
{
    int32_t i = 0, o;
    if (n < 0) n = 0; else if (n > 127) n = 127;
    d[i++] = NN[n % 12][0];
    if (NN[n % 12][1]) d[i++] = NN[n % 12][1];
    o = n / 12 - 1;
    if (o < 0) o = 0;
    d[i++] = (char)('0' + o % 10);
    d[i] = 0;
}

/* ---- primitives du dessin du chat ---- */
static int32_t isqrt32(int32_t v)
{
    int32_t r = 0, b = 1 << 15;
    if (v <= 0) return 0;
    while (b) {
        int32_t t = r + b;
        if (t * t <= v) r = t;
        b >>= 1;
    }
    return r;
}

static void fill_ellipse(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c)
{
    int32_t y;
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    for (y = -ry; y <= ry; y++) {
        int32_t hw = (isqrt32(ry * ry - y * y) * rx) / ry;
        cv_rect(cx - hw, cy + y, hw * 2 + 1, 1, c);
    }
}

static void fill_ear(int32_t cx, int32_t y0, int32_t w, int32_t h, uint16_t c)
{
    int32_t i;
    for (i = 0; i < h; i++) {
        int32_t ww = 2 + (w * i) / h;
        cv_rect(cx - ww / 2, y0 + i, ww, 1, c);
    }
}

static void fill_heart(int32_t cx, int32_t cy, int32_t s, uint16_t c)
{
    int32_t i;
    fill_ellipse(cx - s / 2, cy, s / 2, s / 2, c);
    fill_ellipse(cx + s / 2, cy, s / 2, s / 2, c);
    for (i = 0; i <= s; i++) cv_rect(cx - s + i, cy + i / 2, (s - i) * 2, 1, c);
}

/* --- region A : onglets, vue, nom (0..60) --- */
/* Portrait de fond : un filigrane qui se deteriore a mesure qu'on pousse la
 * violence, le disorder et l'awareness. Les pixels ronges passent en ambre
 * vif — le visage brule au lieu de disparaitre betement. */
static int32_t burn(void)
{
    int32_t v = p.viol > p.dis ? p.viol : p.dis;
    if (p.awar > v) v = p.awar;
    /* le plus sale des trois compteurs, pas leur moyenne : sinon pousser la
     * violence a fond ne suffisait pas a detruire le visage */
    /* le patch par defaut est deja a 90 de violence : le visage reste jeune
     * jusque-la, et se detruit sur la fin de course */
    if (v <= 96) return 0;
    return (v - 96) * 255 / 159;
}

static void face_band(int32_t y0, int32_t h)
{
    int32_t lvl = burn(), x, y;
    if (!gbg) return;
    /* courbe quadratique : la mutation prend le dessus en fin de course, et a
     * 255 il ne reste plus un pixel du visage d'origine */
    int32_t l2 = (lvl * lvl) / 255;
    const uint8_t *const *SK = FACE;
    for (y = 0; y < h; y++) {
        int32_t gy = y0 + y;
        if (gy >= FACE_H) break;
        for (x = 0; x < 240; x++) {
            uint32_t hp = (uint32_t)x * 73856093u ^ (uint32_t)gy * 19349663u;
            int32_t sel = (int32_t)((hp >> 9) & 255u);
            const uint8_t *src;
            int32_t v;
            if (sel >= lvl) src = SK[0];
            else if (sel >= l2) src = SK[1];
            else src = SK[2];
            v = src[gy * FACE_STRIDE + (x >> 3)] >> (7 - (x & 7)) & 1;
            if (!v) continue;
            /* le canvas range ses pixels deja permutes (swap16 dans gfx.c) :
             * ecrire C_DK brut sortait le portrait en vert sur la dalle */
            cv_px[y * 240 + x] = (uint16_t)((C_DK >> 8) | (C_DK << 8));
        }
    }
}

static void draw_head(void)
{
    const char *hero;
    char nb[8];
    int32_t x = 10, i;
    uint32_t k = cur % NBANK + 1u;
    cv_begin(240, 60, C_BG);
    if (catview()) {
        /* mode excuses : plus d'onglets ni de portrait, la machine est devenue
         * un sampler de chats. Le titre tient la place du reste. */
        tx(6, 4, &FONT_S, "EXCUSES", C_AM);
        tx(234 - text_w(&FONT_S, "CAT SAMPLER"), 4, &FONT_S, "CAT SAMPLER", C_MD);
        cv_rect(0, 21, 240, 1, C_DK);
        if (text_w(&FONT_L, "MIAOU") <= 224) tx(6, 26, &FONT_L, "MIAOU", C_BRT);
        cv_rect(0, 57, 240, 1, C_DK);
        cv_blit(0, 0);
        return;
    }
    face_band(0, 60);
    for (i = 0; i < 4; i++) {
        int32_t w = text_w(&FONT_S, PG[i]);
        if (page == i && page != PG_SEQ) {
            cv_rect(x - 3, 1, w + 6, 18, C_AM);
            tx(x, 3, &FONT_S, PG[i], C_BG);
        } else {
            tx(x, 3, &FONT_S, PG[i], C_MD);
        }
        x += w + 12;
    }
    /* quelle vue de la page, en pastille contour (pas un onglet). SET et SEQ
     * sont des pages a part entiere : elles n'ont pas de place dans la barre. */
    if (page == PG_SET || page == PG_SEQ) {
        const char *tag = page == PG_SET ? "SET" : "SEQ";
        int32_t w = text_w(&FONT_S, tag);
        cv_rect(x + 2, 1, w + 6, 1, C_AM);
        cv_rect(x + 2, 18, w + 6, 1, C_AM);
        cv_rect(x + 2, 1, 1, 18, C_AM);
        cv_rect(x + 2 + w + 5, 1, 1, 18, C_AM);
        tx(x + 5, 3, &FONT_S, tag, C_AM);
    } else if (page != PG_ENV) {
        const char *tag = page == PG_MAIN ? (mview ? "FILT" : "MIX")
                        : page == PG_LFO ? (lsel ? "2/2" : "1/2")
                                          : (fview ? "2/2" : "1/2");   /* deux vues */
        int32_t w = text_w(&FONT_S, tag);
        cv_rect(x + 2, 1, w + 6, 1, C_MD);
        cv_rect(x + 2, 18, w + 6, 1, C_MD);
        cv_rect(x + 2, 1, 1, 18, C_MD);
        cv_rect(x + 2 + w + 5, 1, 1, 18, C_MD);
        tx(x + 5, 3, &FONT_S, tag, C_AM);
    }
    nb[0] = (char)('0' + k / 10u);
    nb[1] = (char)('0' + k % 10u);
    nb[2] = '/';
    nb[3] = (char)('0' + (NBANK / 10u) % 10u);
    nb[4] = (char)('0' + NBANK % 10u);
    nb[5] = 0;
    tx(234 - text_w(&FONT_S, nb), 3, &FONT_S, nb, C_MD);
    cv_rect(0, 21, 240, 1, C_DK);
    if (page == PG_MAIN) hero = PN[cur % NBANK];
    else if (page == PG_FX) hero = fview ? "ALGOS" : DT[p.dtype % 7];
    else if (page == PG_LFO) hero = lsel ? "LFO 2" : "LFO 1";
    else if (page == PG_SET) hero = "SETTINGS";
    else if (page == PG_SEQ) hero = "SEQUENCER";
    else hero = p.envsel ? "FILT ENV" : "AMP ENV";
    if (text_w(&FONT_L, hero) <= 224) tx(6, 24, &FONT_L, hero, C_BRT);
    else tx(6, 32, &FONT_S, hero, C_BRT);
    cv_rect(0, 57, 240, 1, C_DK);
    cv_blit(0, 0);
}

/* --- region B : les quatre reglages de la vue (60..200) --- */
/* SAVE s'arme en laissant le bouton appuye : trois secondes avec le compte a
 * rebours a l'ecran, et le patch part en flash. Un appui court n'ecrit rien. */
static uint8_t sv_hold;
static int32_t sv_left;
static uint32_t rst_t;                  /* factory reset arme, 3 s pour confirmer */
static uint32_t cat_t;                  /* instant du dernier miaou : anime la gueule */
static uint32_t cat_draw;               /* derniere image de l'animation */
static uint32_t ginst_t;                /* affichage Instagram, 5 s */
#define GINST_MS 5000u

/* --- scene du mode excuses : un chat, une gueule qui s'ouvre, des coeurs --- */
static void draw_cat_body(void)
{
    int32_t el = 0, i;
    if (cat_t) {
        el = (int32_t)(fm1_ms - cat_t);
        if (el > 900) el = 0;                  /* animation finie */
    }
    fill_ear(84, 4, 36, 28, C_DK);
    fill_ear(156, 4, 36, 28, C_DK);
    fill_ear(84, 10, 18, 16, C_MD);
    fill_ear(156, 10, 18, 16, C_MD);
    fill_ellipse(120, 68, 52, 44, C_DK);
    /* yeux : deux amandes claires avec une pupille sombre */
    fill_ellipse(101, 60, 9, 12, C_BRT);
    fill_ellipse(139, 60, 9, 12, C_BRT);
    fill_ellipse(102, 61, 4, 7, C_BG);
    fill_ellipse(140, 61, 4, 7, C_BG);
    cv_rect(99, 54, 3, 3, C_BRT);
    cv_rect(137, 54, 3, 3, C_BRT);
    /* nez */
    cv_rect(118, 78, 5, 1, C_AM);
    cv_rect(119, 79, 3, 1, C_AM);
    cv_rect(120, 80, 1, 1, C_AM);
    if (el > 0 && el < 620) {                  /* gueule ouverte */
        fill_ellipse(120, 93, 13, 14, C_BG);
        fill_ellipse(120, 100, 7, 5, C_AM);
    } else {
        cv_line(120, 81, 112, 88, C_BG);
        cv_line(112, 88, 120, 91, C_BG);
        cv_line(120, 91, 128, 88, C_BG);
        cv_line(128, 88, 120, 81, C_BG);
    }
    /* moustaches */
    for (i = 0; i < 3; i++) {
        cv_line(66, 84 + i * 9, 94, 86 + i * 7, C_MD);
        cv_line(174, 84 + i * 9, 146, 86 + i * 7, C_MD);
    }
    /* petits coeurs qui sortent de la gueule et s'ecartent en montant */
    for (i = 0; i < 3; i++) {
        int32_t e = el - i * 60;
        if (e <= 0 || e > 620) continue;
        fill_heart(120 + (i - 1) * (14 + e / 12), 96 - e / 7,
                   7 + e / 120, C_BRT);
    }
}

/* --- page sequenceur : le grand nombre au centre, rien d'autre --- */
static void draw_seq_body(void)
{
    char buf[16];
    char nn[4];
    int32_t i;
    segn(120, 4, 44, 62, sq_len, 10, C_AM);
    tx(120 - text_w(&FONT_S, "STEPS") / 2, 70, &FONT_S, "STEPS", C_MD);
    buf[0] = 'P'; buf[1] = 'A'; buf[2] = 'S'; buf[3] = ' ';
    buf[4] = (char)('0' + ((sq_cur + 1) / 100) % 10);
    buf[5] = (char)('0' + ((sq_cur + 1) / 10) % 10);
    buf[6] = (char)('0' + (sq_cur + 1) % 10);
    buf[7] = '/';
    buf[8] = (char)('0' + (sq_len / 100) % 10);
    buf[9] = (char)('0' + (sq_len / 10) % 10);
    buf[10] = (char)('0' + sq_len % 10);
    buf[11] = 0;
    if (sq_len > 0) tx(6, 92, &FONT_S, buf, C_AM);
    if (sq_note[sq_cur]) {
        noten(nn, sq_note[sq_cur]);
        tx(150, 92, &FONT_S, nn, C_BRT);
    } else {
        tx(150, 92, &FONT_S, "REST", C_MD);
    }
    /* rail des pas : 232 px pour 128 pas, curseur d'edition et tete de lecture */
    cv_rect(4, 112, 232, 1, C_MD);
    cv_rect(4, 123, 232, 1, C_MD);
    cv_rect(4, 112, 1, 12, C_MD);
    cv_rect(235, 112, 1, 12, C_MD);
    if (sq_len > 0) {
        int32_t cw = 231 / sq_len;
        if (cw < 2) cw = 2;
        cv_rect(4 + (sq_cur * 231) / sq_len, 114, cw, 8, C_AM);
        for (i = 8; i < sq_len; i += 8) cv_rect(4 + (i * 231) / sq_len, 120, 1, 3, C_MD);
        if (sq_run) cv_rect(4 + (sq_pos * 231) / sq_len, 111, 2, 14, C_BRT);
    }
}

/* --- le menu du sequenceur : un ascenseur horizontal au milieu de l'ecran --- */
static void draw_smenu(void)
{
    char vb[12];
    const char *val = vb;
    int32_t i;

    cv_rect(0, 22, 240, 86, C_BG);              /* le bandeau mange le grand chiffre */
    cv_rect(0, 22, 240, 1, C_AM);
    cv_rect(0, 107, 240, 1, C_AM);

    if (smode == 1) {
        val = MN[ssel];
        tx(4, 8, &FONT_S, "MENU", C_MD);
        tx(206, 8, &FONT_S, "K4", C_MD);
        tx(120 - text_w(&FONT_L, val) / 2, 36, &FONT_L, val, C_BRT);
        tx(6, 44, &FONT_S, "<", C_MD);
        tx(230, 44, &FONT_S, ">", C_MD);
        for (i = 0; i < MN_MAX; i++)                 /* un cran par fonction */
            cv_rect(120 - (MN_MAX * 10) / 2 + i * 10, 82, 6, 6, i == ssel ? C_BRT : C_MD);
    } else if (smode == 2) {
        val = sq_act ? "SAVE" : "LOAD";
        tx(6, 8, &FONT_S, val, C_MD);
        tx(200, 8, &FONT_S, "SLOT", C_MD);
        vb[0] = (char)('0' + (psel + 1) / 10);
        vb[1] = (char)('0' + (psel + 1) % 10);
        vb[2] = 0;
        tx(120 - text_w(&FONT_L, vb) / 2, 36, &FONT_L, vb, C_BRT);
        tx(6, 44, &FONT_S, "<", C_MD);
        tx(230, 44, &FONT_S, ">", C_MD);
        for (i = 0; i < SQ_PRESET; i++)
            cv_rect(120 - (SQ_PRESET * 10) / 2 + i * 10, 82, 6, 6, i == psel ? C_BRT : C_MD);
    } else {
        tx(6, 8, &FONT_S, "A.I ME", C_MD);
        vb[0] = (char)('0' + (swiz + 1)); vb[1] = '/'; vb[2] = '3'; vb[3] = 0;
        tx(206, 8, &FONT_S, vb, C_MD);
        if (swiz == 0) {
            val = NN[wroot % 12];
            tx(120 - text_w(&FONT_S, "FONDAMENTALE") / 2, 82, &FONT_S, "FONDAMENTALE", C_MD);
        } else if (swiz == 1) {
            val = MD[wmode & 3];
            tx(120 - text_w(&FONT_S, "MODE") / 2, 82, &FONT_S, "MODE", C_MD);
        } else {
            vb[0] = (char)('0' + (wlen / 100) % 10);
            vb[1] = (char)('0' + (wlen / 10) % 10);
            vb[2] = (char)('0' + wlen % 10);
            vb[3] = 0;
            if (vb[0] == '0') { vb[0] = vb[1]; vb[1] = vb[2]; vb[2] = 0; }
            tx(120 - text_w(&FONT_S, "DUREE EN PAS") / 2, 82, &FONT_S, "DUREE EN PAS", C_MD);
        }
        tx(120 - text_w(&FONT_L, val) / 2, 36, &FONT_L, val, C_BRT);
    }
    tx(120 - text_w(&FONT_S, "REC = OK  6S OU SEQ = SORTIE") / 2, 112,
       &FONT_S, "REC = OK  6S OU SEQ = SORTIE", C_AM);
}

/* REC dans le menu : active la fonction arretee devant la fenetre */
static void smenu_ok(void)
{
    stime = fm1_ms ? fm1_ms : 1u;
    if (smode == 1) {
        if (ssel == 0) {
            sq_clean();
            smode = 0;
            sayt("SEQ CLEAN");
        } else if (ssel == 1) {
            smode = 3; swiz = 0; wroot = 0; wmode = 0; wlen = 16;
        } else if (ssel == 2) {
            smode = 2; psel = 0; sq_act = 1;
        } else if (ssel == 3) {
            smode = 2; psel = 0; sq_act = 0;
        } else {
            /* BPM : on avance dans la liste, sans sortir du menu */
            int32_t i, best = 0, d, bd = 9999, bpm = 15000 / sq_ms;
            for (i = 0; i < 7; i++) {
                d = MN_BPM[i] - bpm;
                if (d < 0) d = -d;
                if (d < bd) { bd = d; best = i; }
            }
            best = (best + 1) % 7;
            sq_ms = 15000 / (int32_t)MN_BPM[best];
            sq_dirty = 1;
        }
    } else if (smode == 2) {
        if (sq_act) { sq_pre_store(psel); say("SEQ", psel); }
        else sq_pre_load(psel);
        smode = 0;
    } else {
        if (swiz < 2) swiz++;
        else { ai_gen(); smode = 0; }
    }
}

static void draw_body(void)
{
    cv_begin(240, 140, C_BG);
    if (catview()) draw_cat_body();
    else if (page != PG_SEQ) face_band(60, 140);   /* page sequenceur : vide et net */
    if (catview()) {
        /* rien d'autre : la machine est un chat */
    } else if (page == PG_SEQ) {
        draw_seq_body();
        if (smode) draw_smenu();
    } else if (page == PG_MAIN && !mview) {
        rowp(2, "SMP", p.smp_lvl, 255);
        rowp(37, "SIN", p.syn_lvl, 255);
        rowp(72, "NOISE", p.noi_lvl, 255);
        rows(107, "INTV", IV[p.intv % 6]);
    } else if (page == PG_MAIN) {
        rowp(2, "CUTOFF", p.cutoff, 128);
        rowp(37, "RESO", p.reso, 255);
        rowp(72, "ENV AMT", p.fenv, 255);
        rows(107, "TYPE", FT[p.ftype % 4]);
    } else if (page == PG_FX && !fview) {
        rowp(2, "VIOLENCE", p.viol, 255);
        rowp(37, "DISORDER", p.dis, 255);
        rowp(72, "AWARE", p.awar, 255);
        rowp(107, "REVERB", p.rev, 255);
    } else if (page == PG_FX) {
        rows(2, "VIOLENCE", DT[p.dtype % 7]);
        rows(37, "DISORDER", MT[p.mtype % 4]);
        rows(72, "AWARE", AT[p.awtype % 3]);
        rows(107, "REVERB", RT[p.rtype % 4]);
    } else if (page == PG_SET) {
        rows2(2, "PORTRAIT", gbg ? "ON" : "OFF");
        rows2(37, "EXCUSES", gcat ? "ON" : "OFF");
        rows2(72, "DONT TOUCH", "TURN K3");
        rows2(107, "LIKE ME", "@blonde_engie");
    } else if (page == PG_LFO) {
        int32_t w = lsel ? p.l2w : p.l1w, d = lsel ? p.l2d : p.l1d;
        int32_t r = lsel ? p.l2r : p.l1r, a = lsel ? p.l2a : p.l1a;
        rows(2, "WAVE", LW[w % 5]);
        rows(37, "DEST", LD[d % 11]);
        rowt(72, "PERIOD", lfo_ms(r), 20000);
        rowp(107, "DEPTH", a, 255);
    } else {
        rowt(2, "ATTACK", knob_ms(p.envsel ? p.a2 : p.a1, 1, 3000), 3001);
        rowt(37, "DECAY", knob_ms(p.envsel ? p.d2 : p.d1, 5, 4000), 4005);
        rowp(72, "SUSTAIN", p.envsel ? p.s2 : p.s1, 255);
        rowt(107, "RELEASE", knob_ms(p.envsel ? p.r2 : p.r1, 8, 3500), 3508);
    }
    if (sv_hold) {                       /* compte a rebours de sauvegarde */
        char d[2];
        d[0] = (char)('0' + (sv_left % 10)); d[1] = 0;
        cv_rect(86, 24, 68, 74, C_AM);
        tx(99, 30, &FONT_L, d, C_BG);
        tx(86 + (68 - text_w(&FONT_S, "HOLD SAVE")) / 2, 70, &FONT_S, "HOLD SAVE", C_BG);
    }
    if (rst_t && page == PG_SET) {       /* confirmation du factory reset */
        int32_t w = text_w(&FONT_S, "RESET ? SAVE");
        cv_rect(120 - w / 2 - 8, 100, w + 16, 24, C_AM);
        cv_text(120 - w / 2, 104, &FONT_S, "RESET ? SAVE", C_BG);
    }
    if (toast_t) {
        int32_t tw = text_w(&FONT_S, toast);
        cv_rect(120 - tw / 2 - 9, 92, tw + 18, 26, C_AM);
        cv_text(120 - tw / 2, 97, &FONT_S, toast, C_BG);
    }
    if (ginst_t) {                       /* knob 4 : la carte Instagram */
        int32_t w = text_w(&FONT_L, "@blonde_engie");
        cv_rect(0, 0, 240, 140, C_BG);
        tx(6, 8, &FONT_S, "PLEASE LIKE ME", C_AM);
        tx(6, 24, &FONT_S, "I'M SO ADHD FRAGILE", C_AM);
        tx((240 - w) / 2, 56, &FONT_L, "@blonde_engie", C_BRT);
        tx(6, 112, &FONT_S, "INSTAGRAM", C_MD);
        tx(232 - text_w(&FONT_S, "FOLLOW ME"), 112, &FONT_S, "FOLLOW ME", C_MD);
    }
    cv_blit(0, 60);
}

/* --- region C : pas du riff + etat secondaire (200..240) --- */
static char *scat(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    return d;
}

static void draw_foot(int32_t step)
{
    static char h[48];
    const char *hint;
    char *q = h;
    int32_t i;
    cv_begin(240, 40, C_BG);
    if (!catview()) face_band(200, 40);
    for (i = 0; i < 32; i++) {
        int32_t x = 4 + i * 7;
        cv_rect(x, 2, 6, 6, (i == step) ? C_BRT : C_DK);
    }
    /* la transposition ne s'affiche que la ou elle compte : sur SEQ et SET la
     * ligne a besoin de toute sa largeur pour ses raccourcis */
    if (p.oct && !catview() && page != PG_SEQ && page != PG_SET) {
        q = scat(q, "OCT");
        q = scat(q, p.oct > 0 ? "+" : "-");
        *q++ = (char)('0' + (p.oct > 0 ? p.oct : -p.oct));
        q = scat(q, " ");
    }
    if (catview()) {
        q = scat(q, "MIAOU  GLO K2 = OFF");
    } else if (page == PG_MAIN) {
        q = scat(q, (char *)ALG[p.alg & 7].nm);
        q = scat(q, " ");
        q = scat(q, FT[p.ftype % 4]);
        q = scat(q, " NSE ");
        q = scat(q, NZF[p.ntype % 5]);
    } else if (page == PG_FX) {
        q = scat(q, "SEQ DIST  LFO ");
        q = scat(q, MT[p.mtype % 4]);
    } else if (page == PG_LFO) {
        q = scat(q, "2 LFO  DEST ");
        q = scat(q, LD[(lsel ? p.l2d : p.l1d) % 11]);
    } else if (page == PG_SEQ) {
        q = scat(q, "LEN PAS NOTE MENU = K1..K4");
    } else if (page == PG_SET) {
        q = scat(q, "SAVE 3S = RESET " APP_VER);
    } else {
        q = scat(q, "ENV = AMP / FILTER");
    }
    *q = 0;
    hint = h;
    tx(6, 18, &FONT_S, hint, C_MD);
    cv_blit(0, 200);
}

/* ---------------------------------------------------------------- entree */
/* --- archive du bank ---------------------------------------------------
 * Le patch bank vit dans un blob de flash qu'une mise a jour ne touche pas,
 * mais rien ne le sauvegarde ailleurs : une demande de dump (Note On canal 16,
 * note 120, velocite = index de bloc) renvoie 16 octets du blob, un octet a la
 * fois en deux CC (124 = quatre bits hauts, 125 = quatre bits bas).
 * tools/fm1_patch.py collecte le tout et ecrit firmware/gen/user_patch.h, qui
 * devient la valeur d'origine : un flash ne peut plus perdre les reglages. */
static volatile int32_t dump_at = -1;      /* octet courant, -1 = inactif */
static volatile int32_t dump_end;
static void midi_in(void)
{
    uint8_t st, d1, d2;
    while (midi_get(&st, &d1, &d2)) {
        uint32_t ty = st & 0xF0u;
        if (ty == 0x90u && d1 == 120u && (st & 0x0Fu) == 0x0Fu) {
            dump_at = (int32_t)d2 * 32;                  /* demande de bloc */
            dump_end = dump_at + 32;
            if (dump_end > (int32_t)sizeof PTS) dump_end = (int32_t)sizeof PTS;
        } else if (ty == 0x90u && d2) play(d1, 0);
        else if (ty == 0x80u || ty == 0x90u) note_off(d1);
    }
}
/* un octet par tour de boucle : le ring USB (4 messages) ne deborde pas */
static void dump_tick(void)
{
    const uint8_t *b = (const uint8_t *)&PTS;
    if (dump_at < 0 || dump_at >= dump_end) { dump_at = -1; return; }
    midi_send(0xBFu, 124u, (uint32_t)(b[dump_at] >> 4));
    midi_send(0xBFu, 125u, (uint32_t)(b[dump_at] & 15u));
    dump_at++;
}
static void app_idle(void) { midi_in(); dump_tick(); }

/* les LED disent ce qui existe : page courante allumee franche, boutons qui
 * ont un role sur cette page en lueur faible */
static void leds(void)
{
    fm1_led_key(BTN_HOME, page == PG_MAIN);
    fm1_led_key(BTN_FX, page == PG_FX);
    fm1_led_key(BTN_ENV, page == PG_ENV);
    fm1_led_key_glow(BTN_ENV, 1);          /* la page ENV a toujours du contenu */
    fm1_led_key_glow(BTN_HOME, 1);
    fm1_led_key_glow(BTN_FX, 1);
    fm1_led_key_glow(BTN_REC, 1);
    fm1_led_key(BTN_SAVE, 1);              /* SAVE reste allume en permanence */
    fm1_led_key(BTN_SEQ, page == PG_SEQ);
    fm1_led_key_glow(BTN_SEQ, 1);          /* le sequenceur existe toujours : veilleuse */
    fm1_led_key(BTN_GLO, page == PG_SET);
    fm1_led_key_glow(BTN_GLO, page == PG_SET);
    /* le bouton LFO reste en veilleuse en permanence : on doit voir d'un coup
     * d'oeil qu'il y a deux modulateurs disponibles, sans ouvrir la page */
    fm1_led_key_glow(BTN_LFO, 1);
}

static void defaults(void)
{
    pt_init();
    set_init();
    sq_init();
    p = PT[cur % NBANK];
}

static void app_main(void)
{
    uint32_t t_step = 0, prev = 0, k, rel, t_prev = 0, sv_t = 0;
    uint8_t held[27] = {0}, da = 1, db = 1, dc = 1, dd = 1, last_page = 0, last_step = 255;
    int32_t fpos = 0;

    defaults();
    cur = 0;
    leds();
    draw_head(); draw_body(); draw_foot(0);

    for (;;) {
        uint32_t keys, down, up, ev;
        platform_poll();

        /* sequenceur : un pas toutes les sq_ms, la tete reboucle sur LEN */
        if (sq_run && sq_len > 0) {
            if ((int32_t)(fm1_ms - t_step) >= sq_ms) {
                t_step += (uint32_t)sq_ms;
                if ((int32_t)(fm1_ms - t_step) > 500) t_step = fm1_ms;   /* pas de rattrapage en rafale */
                sq_pos++;
                if (sq_pos >= sq_len) sq_pos = 0;
                seq_release();
                if (sq_note[sq_pos]) play(sq_note[sq_pos], 1);
                if (page == PG_SEQ) { da = 1; db = 1; }
                dc = 1;
            }
        }

        if (t_prev && (int32_t)(fm1_ms - t_prev) > 380) { prev_release(); t_prev = 0; }

        keys = fm1_in.notes;
        down = keys & ~prev; up = prev & ~keys; prev = keys;
        for (k = 0; k < 27u; k++) {
            if (down >> k & 1u) {
                held[k] = (uint8_t)(53u + k);
                play(held[k], 0);
                if (page == PG_SEQ && sq_len > 0) {
                    /* sur la page sequenceur, une touche ecrit le pas courant et
                     * avance le curseur : c'est tout le geste d'edition */
                    sq_note[sq_cur] = held[k];
                    sq_last = held[k];
                    sq_cur++;
                    if (sq_cur >= sq_len) sq_cur = 0;
                    sq_dirty = 1;
                    da = db = 1;
                }
                if (catview()) {
                    cat_t = fm1_ms ? fm1_ms : 1u;
                    cat_draw = cat_t;
                    da = db = 1;
                }
            }
            if (up >> k & 1u) note_off(held[k]);
        }

        ev = fm1_input_edges(&rel);
        if (ev & (1u << BTN_HOME)) {
            if (page != PG_MAIN) { page = PG_MAIN; mview = 0; }
            else mview ^= 1;
            da = db = 1;
        }
        if (ev & (1u << BTN_FX)) {
            if (page != PG_FX) { page = PG_FX; fview = 0; }
            else fview ^= 1;
            da = db = 1;
        }
        if (ev & (1u << BTN_ENV)) {
            if (page != PG_ENV) { page = PG_ENV; p.envsel = 0; }
            else p.envsel ^= 1;
            da = db = 1;
        }
        if (ev & (1u << BTN_PLAY)) {
            /* START / STOP : lance et arrete la lecture du sequenceur */
            int32_t has = 0, i2;
            for (i2 = 0; i2 < sq_len; i2++) if (sq_note[i2]) { has = 1; break; }
            if (sq_run) { sq_run = 0; seq_release(); }
            else if (has) {
                sq_run = 1; sq_pos = 0; t_step = fm1_ms;
                seq_release();
                if (sq_note[0]) play(sq_note[0], 1u);
            } else sayt("SEQ VIDE");
            da = db = dc = 1;
        }
        if (ev & (1u << BTN_REC)) {
            if (page == PG_SEQ && smode) {
                smenu_ok();                      /* le menu : REC active la fonction */
                da = db = dc = 1;
            } else {                             /* rappel : on jette les modifs */
                all_off(); p = PT[cur % NBANK];
                sq_run = 0;
                sq_slot_load((int32_t)(cur % NBANK));
                say("RECALL", (int32_t)(cur % NBANK));
                da = db = dc = 1;
            }
        }
        if (ev & (1u << BTN_SAVE)) {
            if (page == PG_SEQ) {                /* sur la page SEQ, SAVE ecrit la sequence */
                sq_slot_store((int32_t)(cur % NBANK));
                smode = 0;
                sayt("SEQ SAVED");
                db = 1;
            } else if (page == PG_SET) {
                /* sur la page GLO, SAVE confirme (ou arme) le factory reset */
                if (rst_t) {
                    all_off();
                    pt_factory();
                    p = PT[cur % NBANK];
                    rst_t = 0;
                    sayt("FACTORY");
                    page = PG_MAIN; mview = 0;
                    da = db = dc = 1;
                } else {
                    rst_t = fm1_ms ? fm1_ms : 1u;    /* la ligne FACTORY passe a SAVE ? */
                    db = 1;
                }
            } else {
                sv_hold = 1; sv_left = 3;
                sv_t = fm1_ms ? fm1_ms : 1u;
                db = 1;
            }
        }
        if (ev & (1u << BTN_OCT_DOWN)) { if (p.oct > -2) p.oct--; da = db = dc = 1; }
        if (ev & (1u << BTN_OCT_UP))   { if (p.oct <  2) p.oct++; da = db = dc = 1; }
        if (ev & (1u << BTN_SEQ))  {
            /* la touche sequenceur ouvre la page, un second appui la referme.
             * Menu ouvert : elle le referme d'abord (c'est la sortie annoncee). */
            if (smode) {
                smode = 0;
            } else {
                page = (page == PG_SEQ) ? PG_MAIN : PG_SEQ;
                if (page == PG_MAIN) mview = 0;
            }
            da = db = dc = 1;
        }
        if (ev & (1u << BTN_GLO)) {
            page = (page == PG_SET) ? PG_MAIN : PG_SET;
            if (page == PG_MAIN) mview = 0;
            da = db = dc = 1;
        }
        if (ev & (1u << BTN_LFO)) {
            if (page != PG_LFO) { page = PG_LFO; lsel = 0; }
            else lsel ^= 1;
            da = db = dc = 1;
        }

        /* encodeurs : quatre reglages par vue, deux choix de forme d'onde */
        /* le menu du sequenceur avale K1..K3 : sinon on tourne un reglage
         * invisible derriere le bandeau */
        if (smode && page == PG_SEQ) {
            int32_t kk = fm1_enc_take(ENC_KNOB1) + fm1_enc_take(ENC_KNOB2) + fm1_enc_take(ENC_KNOB3);
            if (kk) stime = fm1_ms ? fm1_ms : 1u;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_PRESETS)) != 0) {
            int32_t t = (int32_t)(cur % NBANK) + (int32_t)k;
            while (t < 0) t += (int32_t)NBANK;
            if (sq_dirty) sq_slot_store((int32_t)(cur % NBANK));   /* sauver AVANT de changer de slot */
            cur = (uint32_t)t % NBANK;
            all_off();                       /* pas de note de l'ancien patch */
            p = PT[cur % NBANK];             /* tout le patch, pas que le sample */
            sq_run = 0;
            sq_slot_load((int32_t)(cur % NBANK));   /* le sequenceur suit le patch */
            play(60u, 2u);                   /* note d'ecoute */
            t_prev = fm1_ms;
            page = PG_MAIN; mview = 0;       /* on revient toujours sur MAIN */
            da = db = 1;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_KNOB1)) != 0) {
            int32_t t;
            if (page == PG_MAIN) { t = (mview ? p.cutoff : p.smp_lvl) + (int32_t)k * (mview ? 3 : 8); if (mview) { p.cutoff = t < 0 ? 0 : t > 128 ? 128 : t; } else { p.smp_lvl = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_FX) { t = (fview ? p.dtype : p.viol) + (int32_t)k * (fview ? 1 : 8); if (fview) { p.dtype = (t % 7 + 7) % 7; } else { p.viol = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_LFO) { t = (lsel ? p.l2w : p.l1w) + (int32_t)k; t = (t % 5 + 5) % 5; if (lsel) p.l2w = t; else p.l1w = t; }
            else if (page == PG_SEQ) {
                /* longueur : de 1 a 128 pas, jamais zero (un sequenceur vide
                 * n'a pas de pas a editer) */
                t = sq_len + (int32_t)k;
                if (t < 1) t = 1; else if (t > SEQ_MAX) t = SEQ_MAX;
                if (t != sq_len) { sq_len = t; sq_dirty = 1; sq_clamp(); }
            }
            else if (page == PG_SET) { gbg = gbg ? 0 : 1; set_store(); dc = 1; }
            else { t = (p.envsel ? p.a2 : p.a1) + (int32_t)k * 5; t = t < 0 ? 0 : t > 255 ? 255 : t; if (p.envsel) p.a2 = t; else p.a1 = t; }
            da = db = 1;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_KNOB2)) != 0) {
            int32_t t;
            if (page == PG_MAIN) { t = (mview ? p.reso : p.syn_lvl) + (int32_t)k * 8; if (mview) { p.reso = t < 0 ? 0 : t > 255 ? 255 : t; } else { p.syn_lvl = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_FX) { t = (fview ? p.mtype : p.dis) + (int32_t)k * (fview ? 1 : 8); if (fview) { p.mtype = (t % 4 + 4) % 4; } else { p.dis = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_LFO) { t = (lsel ? p.l2d : p.l1d) + (int32_t)k; t = (t % 11 + 11) % 11; if (lsel) p.l2d = t; else p.l1d = t; }
            else if (page == PG_SEQ) {
                t = sq_cur + (int32_t)k;
                while (t < 0) t += sq_len;
                sq_cur = t % sq_len;
            }
            else if (page == PG_SET) {
                /* mode excuses : tout l'ecran en rose et le synthe en chats */
                gcat = gcat ? 0 : 1;
                apply_pal();
                all_off();
                da = db = dc = 1;
            }
            else { t = (p.envsel ? p.d2 : p.d1) + (int32_t)k * 3; t = t < 0 ? 0 : t > 255 ? 255 : t; if (p.envsel) p.d2 = t; else p.d1 = t; }
            da = db = 1;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_KNOB3)) != 0) {
            int32_t t;
            if (page == PG_MAIN) { t = (mview ? p.fenv : p.noi_lvl) + (int32_t)k * 8; if (mview) { p.fenv = t < 0 ? 0 : t > 255 ? 255 : t; } else { p.noi_lvl = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_FX) { t = (fview ? p.awtype : p.awar) + (int32_t)k * (fview ? 1 : 8); if (fview) { p.awtype = (t % 3 + 3) % 3; } else { p.awar = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_LFO) { t = (lsel ? p.l2r : p.l1r) + (int32_t)k * 8; t = t < 0 ? 0 : t > 255 ? 255 : t; if (lsel) p.l2r = t; else p.l1r = t; }
            else if (page == PG_SEQ) {
                /* la hauteur du pas courant, meme sur un pas qu'on n'a jamais
                 * joue : on part de la derniere note utilisee, pas d'une note
                 * arbitraire, et on l'entend tout de suite. 0 = silence. */
                int32_t v;
                sq_clamp();
                v = sq_note[sq_cur] ? (int32_t)sq_note[sq_cur] - 52 : (int32_t)sq_last - 52;
                v += (int32_t)k;
                while (v < 0) v += 28;
                v %= 28;
                sq_note[sq_cur] = (uint8_t)(v ? v + 52 : 0);
                if (v) {
                    sq_last = (uint8_t)(v + 52);
                    play(sq_last, 2u);
                    t_prev = fm1_ms;
                }
                sq_dirty = 1;
            }
            else if (page == PG_SET) {        /* DONT TOUCH : la voix qui hurle */
                vc_pos = 0;
                da = db = 1;
            }
            else { t = (p.envsel ? p.s2 : p.s1) + (int32_t)k * 5; t = t < 0 ? 0 : t > 255 ? 255 : t; if (p.envsel) p.s2 = t; else p.s1 = t; }
            da = db = 1;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_KNOB4)) != 0) {
            int32_t t;
            if (page == PG_MAIN) { t = (mview ? p.ftype : p.intv) + (int32_t)k; if (mview) { p.ftype = (t % 4 + 4) % 4; } else { p.intv = (t % 6 + 6) % 6; } }
            else if (page == PG_FX) { t = (fview ? p.rtype : p.rev) + (int32_t)k * (fview ? 1 : 8); if (fview) { p.rtype = (t % 4 + 4) % 4; } else { p.rev = t < 0 ? 0 : t > 255 ? 255 : t; } }
            else if (page == PG_LFO) { t = (lsel ? p.l2a : p.l1a) + (int32_t)k * 8; t = t < 0 ? 0 : t > 255 ? 255 : t; if (lsel) p.l2a = t; else p.l1a = t; }
            else if (page == PG_SEQ) {
                /* knob 4 : l'ascenseur de fonctions du sequenceur. Le cran qui
                 * ouvre le menu ne sert qu'a l'ouvrir ; les suivants roulent. */
                int32_t kk = (int32_t)k;
                if (!smode) {
                    smode = 1; ssel = 0;
                    kk = kk > 0 ? kk - 1 : kk + 1;
                }
                if (smode == 1) { ssel = (ssel + kk) % MN_MAX; if (ssel < 0) ssel += MN_MAX; }
                else if (smode == 2) { psel = (psel + kk) % SQ_PRESET; if (psel < 0) psel += SQ_PRESET; }
                else if (swiz == 0) { wroot = (wroot + kk) % 12; if (wroot < 0) wroot += 12; }
                else if (swiz == 1) { wmode = (wmode + kk) % 4; if (wmode < 0) wmode += 4; }
                else { wlen += kk * 2; if (wlen < 4) wlen = 4; else if (wlen > 64) wlen = 64; }
                stime = fm1_ms ? fm1_ms : 1u;
            }
            else if (page == PG_SET) {        /* LIKE ME : la carte Instagram */
                ginst_t = fm1_ms ? fm1_ms : 1u;
                da = db = 1;
            }
            else { t = (p.envsel ? p.r2 : p.r1) + (int32_t)k * 4; t = t < 0 ? 0 : t > 255 ? 255 : t; if (p.envsel) p.r2 = t; else p.r1 = t; }
            da = db = 1;
        }
        if ((k = (uint32_t)fm1_enc_take(ENC_ALGORITHM)) != 0) {
            if (page == PG_MAIN && !mview) { int32_t t = p.alg + (int32_t)k; p.alg = (t % 8 + 8) % 8; db = 1; dc = 1; }
        }


        dump_tick();                    /* archive du bank : deux CC par octet */
        if (sv_hold) {
            uint32_t el = fm1_ms - sv_t;
            int32_t left = 3 - (int32_t)(el / 1000u);
            if (left < 0) left = 0;
            if (left != sv_left) { sv_left = left; db = 1; }
            if (rel & (1u << BTN_SAVE)) {           /* relache trop tot : rien */
                sv_hold = 0;
                sayt("SAVE ANNUL");
                db = 1;
            } else if (el >= 3000u) {
                sv_hold = 0;
                PT[cur % NBANK] = p;
                pt_store();
                sq_slot_store((int32_t)(cur % NBANK));   /* le sequenceur part avec le patch */
                say("SAVED", (int32_t)(cur % NBANK));
                page = PG_MAIN; mview = 0;
                da = db = dc = 1;
            }
        }
        if (rst_t && (uint32_t)(fm1_ms - rst_t) > 3000u) { rst_t = 0; db = 1; }
        /* menu du sequenceur : six secondes sans rien faire et il se referme */
        if (smode && (uint32_t)(fm1_ms - stime) >= SMENU_MS) { smode = 0; db = 1; }
        midi_in();
        if (toast_t) {                      /* la confirmation reste 1,3 s */
            if (fm1_ms - toast_t < 1300u) db = 1;
            else { toast_t = 0; db = 1; }
        }
        if (ginst_t && (uint32_t)(fm1_ms - ginst_t) >= GINST_MS) { ginst_t = 0; db = 1; }
        /* animation du chat : on redessine a 12 images/s, pas a chaque tour de
         * boucle (un remplissage de bande plein ecran coute trop). La derniere
         * image referme la gueule, sinon elle resterait ouverte pour toujours. */
        if (catview() && cat_t) {
            uint32_t el = fm1_ms - cat_t;
            if (el >= 900u) { cat_t = 0; da = db = 1; }
            else if ((uint32_t)(fm1_ms - cat_draw) >= 80u) { cat_draw = fm1_ms; da = db = 1; }
        }
        if (page != (int32_t)last_page) {
            if (last_page == PG_SEQ) {
                smode = 0;
                if (sq_dirty) sq_slot_store((int32_t)(cur % NBANK));   /* on n'ecrit la flash qu'en quittant */
            }
            last_page = (uint8_t)page; da = db = dc = 1; leds();   /* dc : le pied change de texte */
        }
        fpos = (page == PG_SEQ && sq_len > 0) ? (sq_pos * 32) / sq_len : sq_pos;
        if (fpos != last_step) { last_step = (uint8_t)fpos; dc = 1; }

        fm1_led_key(BTN_PLAY, sq_run);
        if (sq_run && (int32_t)(fm1_ms - t_step) > 1200) { t_step = fm1_ms; }   /* horloge saine */
        idle_ok = 1;
        if (da) { da = 0; draw_head(); }
        if (db) { db = 0; draw_body(); }
        if (dc || dd) { dc = dd = 0; draw_foot(fpos); }
        idle_ok = 0;
    }
}
