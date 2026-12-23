/* Généré par outils/experts/export_experts.py : disposition des poids dans le pack. */
#pragma once
#include <stdint.h>
#define TR_VOCAB 1024
#define TR_T 64
#define TR_D 96
#define TR_L 3
#define TR_H 4
#define TR_HD 24
#define TR_F 192
#define ORBE_ENGRAM_D 96
#define ORBE_ENGRAM_TABLE_SIZE 4096
#define ORBE_ENGRAM_NGRAM 3
#define ORBE_ENGRAM_VOCAB 1024
typedef struct {
    float TR_WTE_SCALE[1024];
    float TR_WPE_SCALE[64];
    float TR_LN1G_0_SCALE;
    float TR_LN1B_0_SCALE;
    float TR_WQ_0_SCALE[96];
    float TR_WK_0_SCALE[96];
    float TR_WV_0_SCALE[96];
    float TR_WO_0_SCALE[96];
    float TR_LN2G_0_SCALE;
    float TR_LN2B_0_SCALE;
    float TR_W1_0_SCALE[96];
    float TR_B1_0_SCALE;
    float TR_W2_0_SCALE[192];
    float TR_B2_0_SCALE;
    float TR_LN1G_1_SCALE;
    float TR_LN1B_1_SCALE;
    float TR_WQ_1_SCALE[96];
    float TR_WK_1_SCALE[96];
    float TR_WV_1_SCALE[96];
    float TR_WO_1_SCALE[96];
    float TR_LN2G_1_SCALE;
    float TR_LN2B_1_SCALE;
    float TR_W1_1_SCALE[96];
    float TR_B1_1_SCALE;
    float TR_W2_1_SCALE[192];
    float TR_B2_1_SCALE;
    float TR_LN1G_2_SCALE;
    float TR_LN1B_2_SCALE;
    float TR_WQ_2_SCALE[96];
    float TR_WK_2_SCALE[96];
    float TR_WV_2_SCALE[96];
    float TR_WO_2_SCALE[96];
    float TR_LN2G_2_SCALE;
    float TR_LN2B_2_SCALE;
    float TR_W1_2_SCALE[96];
    float TR_B1_2_SCALE;
    float TR_W2_2_SCALE[192];
    float TR_B2_2_SCALE;
    float TR_LNFG_SCALE;
    float TR_LNFB_SCALE;
    int8_t TR_WTE[98304];
    int8_t TR_WPE[6144];
    int8_t TR_LN1G_0[96];
    int8_t TR_LN1B_0[96];
    int8_t TR_WQ_0[9216];
    int8_t TR_WK_0[9216];
    int8_t TR_WV_0[9216];
    int8_t TR_WO_0[9216];
    int8_t TR_LN2G_0[96];
    int8_t TR_LN2B_0[96];
    int8_t TR_W1_0[18432];
    int8_t TR_B1_0[192];
    int8_t TR_W2_0[18432];
    int8_t TR_B2_0[96];
    int8_t TR_LN1G_1[96];
    int8_t TR_LN1B_1[96];
    int8_t TR_WQ_1[9216];
    int8_t TR_WK_1[9216];
    int8_t TR_WV_1[9216];
    int8_t TR_WO_1[9216];
    int8_t TR_LN2G_1[96];
    int8_t TR_LN2B_1[96];
    int8_t TR_W1_1[18432];
    int8_t TR_B1_1[192];
    int8_t TR_W2_1[18432];
    int8_t TR_B2_1[96];
    int8_t TR_LN1G_2[96];
    int8_t TR_LN1B_2[96];
    int8_t TR_WQ_2[9216];
    int8_t TR_WK_2[9216];
    int8_t TR_WV_2[9216];
    int8_t TR_WO_2[9216];
    int8_t TR_LN2G_2[96];
    int8_t TR_LN2B_2[96];
    int8_t TR_W1_2[18432];
    int8_t TR_B1_2[192];
    int8_t TR_W2_2[18432];
    int8_t TR_B2_2[96];
    int8_t TR_LNFG[96];
    int8_t TR_LNFB[96];
} tr_poids_t;
_Static_assert(sizeof(tr_poids_t) == 340336, "disposition du pack");
extern const tr_poids_t *tr_p;
#define TR_WTE_SCALE (tr_p->TR_WTE_SCALE)
#define TR_WPE_SCALE (tr_p->TR_WPE_SCALE)
#define TR_LN1G_0_SCALE (tr_p->TR_LN1G_0_SCALE)
#define TR_LN1B_0_SCALE (tr_p->TR_LN1B_0_SCALE)
#define TR_WQ_0_SCALE (tr_p->TR_WQ_0_SCALE)
#define TR_WK_0_SCALE (tr_p->TR_WK_0_SCALE)
#define TR_WV_0_SCALE (tr_p->TR_WV_0_SCALE)
#define TR_WO_0_SCALE (tr_p->TR_WO_0_SCALE)
#define TR_LN2G_0_SCALE (tr_p->TR_LN2G_0_SCALE)
#define TR_LN2B_0_SCALE (tr_p->TR_LN2B_0_SCALE)
#define TR_W1_0_SCALE (tr_p->TR_W1_0_SCALE)
#define TR_B1_0_SCALE (tr_p->TR_B1_0_SCALE)
#define TR_W2_0_SCALE (tr_p->TR_W2_0_SCALE)
#define TR_B2_0_SCALE (tr_p->TR_B2_0_SCALE)
#define TR_LN1G_1_SCALE (tr_p->TR_LN1G_1_SCALE)
#define TR_LN1B_1_SCALE (tr_p->TR_LN1B_1_SCALE)
#define TR_WQ_1_SCALE (tr_p->TR_WQ_1_SCALE)
#define TR_WK_1_SCALE (tr_p->TR_WK_1_SCALE)
#define TR_WV_1_SCALE (tr_p->TR_WV_1_SCALE)
#define TR_WO_1_SCALE (tr_p->TR_WO_1_SCALE)
#define TR_LN2G_1_SCALE (tr_p->TR_LN2G_1_SCALE)
#define TR_LN2B_1_SCALE (tr_p->TR_LN2B_1_SCALE)
#define TR_W1_1_SCALE (tr_p->TR_W1_1_SCALE)
#define TR_B1_1_SCALE (tr_p->TR_B1_1_SCALE)
#define TR_W2_1_SCALE (tr_p->TR_W2_1_SCALE)
#define TR_B2_1_SCALE (tr_p->TR_B2_1_SCALE)
#define TR_LN1G_2_SCALE (tr_p->TR_LN1G_2_SCALE)
#define TR_LN1B_2_SCALE (tr_p->TR_LN1B_2_SCALE)
#define TR_WQ_2_SCALE (tr_p->TR_WQ_2_SCALE)
#define TR_WK_2_SCALE (tr_p->TR_WK_2_SCALE)
#define TR_WV_2_SCALE (tr_p->TR_WV_2_SCALE)
#define TR_WO_2_SCALE (tr_p->TR_WO_2_SCALE)
#define TR_LN2G_2_SCALE (tr_p->TR_LN2G_2_SCALE)
#define TR_LN2B_2_SCALE (tr_p->TR_LN2B_2_SCALE)
#define TR_W1_2_SCALE (tr_p->TR_W1_2_SCALE)
#define TR_B1_2_SCALE (tr_p->TR_B1_2_SCALE)
#define TR_W2_2_SCALE (tr_p->TR_W2_2_SCALE)
#define TR_B2_2_SCALE (tr_p->TR_B2_2_SCALE)
#define TR_LNFG_SCALE (tr_p->TR_LNFG_SCALE)
#define TR_LNFB_SCALE (tr_p->TR_LNFB_SCALE)
#define TR_WTE (tr_p->TR_WTE)
#define TR_WPE (tr_p->TR_WPE)
#define TR_LN1G_0 (tr_p->TR_LN1G_0)
#define TR_LN1B_0 (tr_p->TR_LN1B_0)
#define TR_WQ_0 (tr_p->TR_WQ_0)
#define TR_WK_0 (tr_p->TR_WK_0)
#define TR_WV_0 (tr_p->TR_WV_0)
#define TR_WO_0 (tr_p->TR_WO_0)
#define TR_LN2G_0 (tr_p->TR_LN2G_0)
#define TR_LN2B_0 (tr_p->TR_LN2B_0)
#define TR_W1_0 (tr_p->TR_W1_0)
#define TR_B1_0 (tr_p->TR_B1_0)
#define TR_W2_0 (tr_p->TR_W2_0)
#define TR_B2_0 (tr_p->TR_B2_0)
#define TR_LN1G_1 (tr_p->TR_LN1G_1)
#define TR_LN1B_1 (tr_p->TR_LN1B_1)
#define TR_WQ_1 (tr_p->TR_WQ_1)
#define TR_WK_1 (tr_p->TR_WK_1)
#define TR_WV_1 (tr_p->TR_WV_1)
#define TR_WO_1 (tr_p->TR_WO_1)
#define TR_LN2G_1 (tr_p->TR_LN2G_1)
#define TR_LN2B_1 (tr_p->TR_LN2B_1)
#define TR_W1_1 (tr_p->TR_W1_1)
#define TR_B1_1 (tr_p->TR_B1_1)
#define TR_W2_1 (tr_p->TR_W2_1)
#define TR_B2_1 (tr_p->TR_B2_1)
#define TR_LN1G_2 (tr_p->TR_LN1G_2)
#define TR_LN1B_2 (tr_p->TR_LN1B_2)
#define TR_WQ_2 (tr_p->TR_WQ_2)
#define TR_WK_2 (tr_p->TR_WK_2)
#define TR_WV_2 (tr_p->TR_WV_2)
#define TR_WO_2 (tr_p->TR_WO_2)
#define TR_LN2G_2 (tr_p->TR_LN2G_2)
#define TR_LN2B_2 (tr_p->TR_LN2B_2)
#define TR_W1_2 (tr_p->TR_W1_2)
#define TR_B1_2 (tr_p->TR_B1_2)
#define TR_W2_2 (tr_p->TR_W2_2)
#define TR_B2_2 (tr_p->TR_B2_2)
#define TR_LNFG (tr_p->TR_LNFG)
#define TR_LNFB (tr_p->TR_LNFB)
typedef struct {
    float ORBE_ENGRAM_SCALE_TABLE;
    float ORBE_ENGRAM_SCALE_GATE_W;
    float ORBE_ENGRAM_SCALE_GATE_B;
    float ORBE_ENGRAM_SCALE_PROJ;
    int8_t ORBE_ENGRAM_TABLE[393216];
    int8_t ORBE_ENGRAM_GATE_W[9216];
    int8_t ORBE_ENGRAM_GATE_B[96];
    int8_t ORBE_ENGRAM_PROJ[9216];
} eng_poids_t;
_Static_assert(sizeof(eng_poids_t) == 411760, "disposition du pack");
extern const eng_poids_t *eng_p;
#define ORBE_ENGRAM_SCALE_TABLE (eng_p->ORBE_ENGRAM_SCALE_TABLE)
#define ORBE_ENGRAM_SCALE_GATE_W (eng_p->ORBE_ENGRAM_SCALE_GATE_W)
#define ORBE_ENGRAM_SCALE_GATE_B (eng_p->ORBE_ENGRAM_SCALE_GATE_B)
#define ORBE_ENGRAM_SCALE_PROJ (eng_p->ORBE_ENGRAM_SCALE_PROJ)
#define ORBE_ENGRAM_TABLE (eng_p->ORBE_ENGRAM_TABLE)
#define ORBE_ENGRAM_GATE_W (eng_p->ORBE_ENGRAM_GATE_W)
#define ORBE_ENGRAM_GATE_B (eng_p->ORBE_ENGRAM_GATE_B)
#define ORBE_ENGRAM_PROJ (eng_p->ORBE_ENGRAM_PROJ)
