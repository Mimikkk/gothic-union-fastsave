#pragma once
// One source for two engines: Gothic II Night of the Raven 2.6 (also Archolos) and Gothic I 1.08k_mod.
//   ENG(a, b)       a for Gothic II, b for Gothic I: addresses and places of fields. Comments have the numbers of Gothic II
//   ENGINE_G1       1 = this is the build for Gothic I
// cargo xtask engine looks up the counterpart of an address or field.
#ifdef ZFSL_G1
#define ENGINE_G1 1
#define ENG(g2, g1) g1
#define GOTHIC_ENGINE Gothic_I_Classic
#define OUR_ENGINE Engine_G1
#define ENGINE_TAG "g1"
#else
#define ENGINE_G1 0
#define ENG(g2, g1) g2
#define GOTHIC_ENGINE Gothic_II_Addon
#define OUR_ENGINE Engine_G2A
#define ENGINE_TAG "g2a"
#endif
