#include "txtConfig.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// dosya okuma işlemlerini bu yapıda gerçekleştiriyoruz sınıf benzetimi yaptım modüler hale getirmek için .h ında bakabilirsiniz
// boşlukları temizliyoruz
static char *bosluk_kirp(char *s) {
    while (*s && isspace((unsigned char)*s)) {
        s++;
    }
    size_t uz = strlen(s);
    while (uz > 0 && isspace((unsigned char)s[uz - 1])) {
        s[--uz] = '\0';
    }
    return s;
}

// yorum satırlarını silme yanlışlıkla almasın diye yazdık
static void yorum_temizle(char *satir) {
    char *p = strstr(satir, "//");
    if (p) {
        *p = '\0';
    }
    p = strchr(satir, '#');
    if (p) {
        *p = '\0';
    }
}

// Is parcacigi kaydini bulur veya yoksa yeni kayit acar. 
static TxtIsci *isci_bul_veya_ekle(txtConfig *cfg, const char *ad) {
    for (int i = 0; i < cfg->isci_sayisi; i++) {
        if (strcmp(cfg->isciler[i].ad, ad) == 0) {
            return &cfg->isciler[i];
        }
    }
    if (cfg->isci_sayisi >= TXT_MAX_ISCI) {
        return NULL;
    }
    TxtIsci *w = &cfg->isciler[cfg->isci_sayisi++];
    memset(w, 0, sizeof(*w));
    snprintf(w->ad, sizeof(w->ad), "%s", ad);
    w->aralik_ms = 10;
    return w;
}

// Tampon satirini cozer: A[22], B[12]
static int tampon_coz(txtConfig *cfg, const char *satir) {
    const char *sol = strchr(satir, '[');
    const char *sag = strchr(satir, ']');
    if (!sol || !sag || sag <= sol + 1 || *(sag + 1) != '\0') {
        return -1;
    }

    size_t ham_ad_uz = (size_t)(sol - satir);
    if (ham_ad_uz == 0 || ham_ad_uz >= TXT_AD_UZUNLUK || cfg->tampon_sayisi >= TXT_MAX_TAMPON) {
        return -1;
    }

    char ad_buf[TXT_AD_UZUNLUK];
    memcpy(ad_buf, satir, ham_ad_uz);
    ad_buf[ham_ad_uz] = '\0';
    char *ad = bosluk_kirp(ad_buf);
    if (!*ad) {
        return -1;
    }

    // Ayni isimle birden fazla tampon tanimlanmasini engelle
    if (txtConfig_tampon_bul(cfg, ad) >= 0) {
        return -1;
    }

    char sayi_buf[32];
    size_t s_uz = (size_t)(sag - sol - 1);
    if (s_uz >= sizeof(sayi_buf)) {
        return -1;
    }
    memcpy(sayi_buf, sol + 1, s_uz);
    sayi_buf[s_uz] = '\0';
    char *sayi = bosluk_kirp(sayi_buf);

    char *son = NULL;
    long kap = strtol(sayi, &son, 10);
    if (son == sayi || *son != '\0' || kap <= 0) {
        return -1;
    }

    TxtTampon *t = &cfg->tamponlar[cfg->tampon_sayisi++];
    snprintf(t->ad, sizeof(t->ad), "%s", ad);
    t->kapasite = (int)kap;
    return 0;
}

// Baglanti satirini cozer: P1>A, A>C1, B>C3>A
static int rota_coz(txtConfig *cfg, const char *satir) {
    char parca[3][TXT_AD_UZUNLUK];
    int adet = 0;
    const char *cur = satir;

    for (;;) {
        if (adet >= 3) {
            return -1;
        }
        const char *ok = strchr(cur, '>');
        size_t uz = ok ? (size_t)(ok - cur) : strlen(cur);
        if (uz == 0 || uz >= TXT_AD_UZUNLUK) {
            return -1;
        }
        char gecici[TXT_AD_UZUNLUK];
        memcpy(gecici, cur, uz);
        gecici[uz] = '\0';
        char *temiz = bosluk_kirp(gecici);
        if (!*temiz) {
            return -1;
        }
        snprintf(parca[adet], sizeof(parca[adet]), "%s", temiz);
        adet++;
        if (!ok) {
            break;
        }
        cur = ok + 1;
        if (*cur == '\0') {
            return -1;
        }
    }

    if (adet == 2) {
        if (parca[0][0] == 'P') {
            TxtIsci *w = isci_bul_veya_ekle(cfg, parca[0]);
            if (!w) {
                return -1;
            }
            w->rol = TXT_ROL_URETICI;
            snprintf(w->cikis_tamponu, sizeof(w->cikis_tamponu), "%s", parca[1]);
            return 0;
        }
        if (parca[1][0] == 'C') {
            TxtIsci *w = isci_bul_veya_ekle(cfg, parca[1]);
            if (!w) {
                return -1;
            }
            w->rol = TXT_ROL_TUKETICI;
            snprintf(w->giris_tamponu, sizeof(w->giris_tamponu), "%s", parca[0]);
            return 0;
        }
        return -1;
    }

    if (adet == 3) {
        TxtIsci *w = isci_bul_veya_ekle(cfg, parca[1]);
        if (!w) {
            return -1;
        }
        w->rol = TXT_ROL_AKTARICI;
        snprintf(w->giris_tamponu, sizeof(w->giris_tamponu), "%s", parca[0]);
        snprintf(w->cikis_tamponu, sizeof(w->cikis_tamponu), "%s", parca[2]);
        return 0;
    }

    return -1;
}
// üstteki metotları birleştirerek artık txt dosyasını uygun hale getiriyoruz.
int txtConfig_yukle(txtConfig *cfg, const char *dosya_yolu, char *hata, size_t hata_uz) {
    if (!cfg || !dosya_yolu) {
        return -1;
    }

    memset(cfg, 0, sizeof(*cfg));
    FILE *fp = fopen(dosya_yolu, "r");
    if (!fp) {
        if (hata && hata_uz) {
            snprintf(hata, hata_uz, "Dosya acilamadi: %s", dosya_yolu);
        }
        return -1;
    }

    char buf[512];
    int satir_no = 0;
    while (fgets(buf, sizeof(buf), fp)) {
        satir_no++;
        yorum_temizle(buf);
        char *satir = bosluk_kirp(buf);
        if (!*satir) {
            continue;
        }

        if (strncmp(satir, "t:", 2) == 0) {
            char *son = NULL;
            long sn = strtol(satir + 2, &son, 10);
            if (son == satir + 2 || *son != '\0' || sn <= 0) {
                if (hata && hata_uz) {
                    snprintf(hata, hata_uz, "Satir %d: gecersiz sure", satir_no);
                }
                fclose(fp);
                return -1;
            }
            cfg->sure_sn = (int)sn;
            continue;
        }

        if (strchr(satir, '[') && strchr(satir, ']')) {
            if (tampon_coz(cfg, satir) != 0) {
                if (hata && hata_uz) {
                    snprintf(hata, hata_uz, "Satir %d: tampon tanimi hatali", satir_no);
                }
                fclose(fp);
                return -1;
            }
            continue;
        }

        if (strchr(satir, '>')) {
            if (rota_coz(cfg, satir) != 0) {
                if (hata && hata_uz) {
                    snprintf(hata, hata_uz, "Satir %d: rota tanimi hatali", satir_no);
                }
                fclose(fp);
                return -1;
            }
            continue;
        }

        char *iki_nokta = strchr(satir, ':');
        if (iki_nokta) {
            *iki_nokta = '\0';
            char *ad = bosluk_kirp(satir);
            char *deger = bosluk_kirp(iki_nokta + 1);
            char *son = NULL;
            long ms = strtol(deger, &son, 10);
            if (!*ad || son == deger || *son != '\0' || ms < 0) {
                if (hata && hata_uz) {
                    snprintf(hata, hata_uz, "Satir %d: aralik degeri hatali", satir_no);
                }
                fclose(fp);
                return -1;
            }
            TxtIsci *w = isci_bul_veya_ekle(cfg, ad);
            if (!w) {
                if (hata && hata_uz) {
                    snprintf(hata, hata_uz, "Satir %d: is parcacigi siniri asildi", satir_no);
                }
                fclose(fp);
                return -1;
            }
            w->aralik_ms = (int)ms;
            continue;
        }

        if (hata && hata_uz) {
            snprintf(hata, hata_uz, "Satir %d: taninmayan satir: %s", satir_no, satir);
        }
        fclose(fp);
        return -1;
    }

    fclose(fp);

    if (cfg->sure_sn <= 0) {
        if (hata && hata_uz) {
            snprintf(hata, hata_uz, "Gecerli bir calisma suresi (t:...) belirtilmedi");
        }
        return -1;
    }

    if (cfg->tampon_sayisi <= 0) {
        if (hata && hata_uz) {
            snprintf(hata, hata_uz, "En az bir tampon tanimlanmali");
        }
        return -1;
    }

    if (cfg->isci_sayisi < 3) {
        if (hata && hata_uz) {
            snprintf(hata, hata_uz, "En az 3 is parcacigi gerekli");
        }
        return -1;
    }

    // Tum is parcaciklarinin gecerli rota ve tanimli tamponlara sahip oldugunu dogrula
    for (int i = 0; i < cfg->isci_sayisi; i++) {
        const TxtIsci *w = &cfg->isciler[i];
        int giris_gerekli = (w->rol == TXT_ROL_TUKETICI || w->rol == TXT_ROL_AKTARICI);
        int cikis_gerekli = (w->rol == TXT_ROL_URETICI || w->rol == TXT_ROL_AKTARICI);

        if (giris_gerekli &&
            (!w->giris_tamponu[0] || txtConfig_tampon_bul(cfg, w->giris_tamponu) < 0)) {
            if (hata && hata_uz) {
                snprintf(hata, hata_uz, "%s icin gecerli giris tamponu tanimlanmamis", w->ad);
            }
            return -1;
        }
        if (cikis_gerekli &&
            (!w->cikis_tamponu[0] || txtConfig_tampon_bul(cfg, w->cikis_tamponu) < 0)) {
            if (hata && hata_uz) {
                snprintf(hata, hata_uz, "%s icin gecerli cikis tamponu tanimlanmamis", w->ad);
            }
            return -1;
        }
    }

    return 0;
}

int txtConfig_tampon_bul(const txtConfig *cfg, const char *ad) {
    if (!cfg || !ad) {
        return -1;
    }
    for (int i = 0; i < cfg->tampon_sayisi; i++) {
        if (strcmp(cfg->tamponlar[i].ad, ad) == 0) {
            return i;
        }
    }
    return -1;
}