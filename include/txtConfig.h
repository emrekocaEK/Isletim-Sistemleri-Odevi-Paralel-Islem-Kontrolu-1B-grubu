#ifndef TXTCONFIG_H
#define TXTCONFIG_H

#include <stddef.h>

#define TXT_MAX_TAMPON  16
#define TXT_MAX_ISCI    64
#define TXT_AD_UZUNLUK  32

/* Is parcacigi rolleri: uretici, tuketici veya ara tampon aktaricisi (orn. B>C3>A). */
typedef enum {
    TXT_ROL_URETICI  = 0,
    TXT_ROL_TUKETICI = 1,
    TXT_ROL_AKTARICI = 2
} TxtIsciRolu;

/* Paylasilan tampon tanimi (orn. A[22], B[12]). */
typedef struct {
    char ad[TXT_AD_UZUNLUK];
    int  kapasite;
} TxtTampon;

/* Tek bir is parcaciginin baglanti ve zamanlama bilgileri. */
typedef struct {
    char        ad[TXT_AD_UZUNLUK];
    TxtIsciRolu rol;
    char        giris_tamponu[TXT_AD_UZUNLUK];
    char        cikis_tamponu[TXT_AD_UZUNLUK];
    int         aralik_ms;
} TxtIsci;

/* .txt dosyasindan okunan tum senaryo verileri. */
typedef struct txtConfig {
    int       sure_sn;
    int       tampon_sayisi;
    TxtTampon tamponlar[TXT_MAX_TAMPON];
    int       isci_sayisi;
    TxtIsci   isciler[TXT_MAX_ISCI];
} txtConfig;

/* Dosya yolunu alip txtConfig yapisini doldurur; basarida 0, hatada -1 doner. */
int txtConfig_yukle(txtConfig *cfg, const char *dosya_yolu, char *hata, size_t hata_uz);

/* Verilen tampon adinin indeksini dondurur; bulunamazsa -1. */
int txtConfig_tampon_bul(const txtConfig *cfg, const char *ad);

#endif /* TXTCONFIG_H */