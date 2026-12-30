/*
 * mbedtls_config_gfm.h – Konfiguration von Mbed TLS 4.1 LTS (TF-PSA-Crypto 1.1) für gFM Core.
 *
 * Eingebunden über -DTF_PSA_CRYPTO_CONFIG_FILE='"mbedtls_config_gfm.h"'; ersetzt psa/crypto_config.h vollständig.
 * Gebaut wird nur der Krypto-Teil (tf-psa-crypto/), nie TLS oder X.509.
 *
 * Zweck (Lizenzmodul):
 *   M1  öffentliche RSA-Schlüssel (PEM, SPKI oder PKCS#1) lesen, RS256 (PKCS#1 v1.5 mit SHA-256) prüfen,
 *       SHA-256 für Maschinenkennung und Speicher-Prüfsummen.
 *   M2  HMAC-SHA256 für signierte Adressen (Upgrade, Lizenzportal) mit dem Adressschlüssel der Aktivierung.
 *   M3  dazu ECDSA P-256 für Geräteschlüssel (wird dann hier ergänzt).
 *
 * Bewusst nicht enthalten:
 *   - kein Netz, kein TLS, kein Dateisystem (kein MBEDTLS_FS_IO, kein PSA-Schlüsselspeicher auf Platte);
 *   - kein eigener Zufallsgenerator: MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG, gFM Core liefert
 *     mbedtls_psa_external_get_random() aus dem Zufall des Systems;
 *   - kein Threading in Mbed TLS: gFM Core ruft Mbed TLS nur unter einem eigenen Mutex auf;
 *   - keine Selbsttests, keine Zeitfunktionen.
 */
#ifndef GFM_MBEDTLS_CONFIG_H
#define GFM_MBEDTLS_CONFIG_H

#define TF_PSA_CRYPTO_CONFIG_VERSION 0x01000000

/* ---- Verfahren --------------------------------------------------------------------------------- */
#define PSA_WANT_ALG_RSA_PKCS1V15_SIGN 1
#define PSA_WANT_ALG_SHA_256 1
#define PSA_WANT_KEY_TYPE_RSA_PUBLIC_KEY 1
#define PSA_WANT_ALG_HMAC 1
#define PSA_WANT_KEY_TYPE_HMAC 1

/* ---- Bausteine --------------------------------------------------------------------------------- */
#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG
#define MBEDTLS_PSA_KEY_STORE_DYNAMIC

#define MBEDTLS_MD_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_ASN1_PARSE_C

/* Plattformschicht mit den Standardfunktionen der C-Bibliothek. Nötig, weil Mbed TLS unter MinGW eigene
 * snprintf-Hüllen einschaltet (crypto_adjust_config_support.h), die MBEDTLS_PLATFORM_C voraussetzen. */
#define MBEDTLS_PLATFORM_C

/* RSA-Schlüssel bis 8192 Bit (der Server verlangt mindestens 3072, gFM Core prüft das selbst). */
#define MBEDTLS_MPI_MAX_SIZE 1024

#endif /* GFM_MBEDTLS_CONFIG_H */
