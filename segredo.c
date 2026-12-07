#define _DEFAULT_SOURCE        /* getrandom, termios e isatty */
#include "segredo.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>
#include "monocypher.h"

#define TAM_SAL   16
#define TAM_NONCE 24
#define TAM_TAG   16
#define TAM_CHAVE 32

/* --- Peças adaptadas de apoio/aleatorio.c --- */
static int bytes_aleatorios(uint8_t *buf, size_t n) {
    size_t lidos = 0;
    while (lidos < n) {
        ssize_t r = getrandom(buf + lidos, n - lidos, 0);
        if (r < 0) return -1;
        lidos += (size_t)r;
    }
    return 0;
}

/* --- Peças adaptadas de apoio/cripto.c --- */
static int derivar_chave(const char *senha, const uint8_t sal[TAM_SAL],
                         uint8_t chave[TAM_CHAVE]) {
    crypto_argon2_config cfg = {
        .algorithm = CRYPTO_ARGON2_ID,
        .nb_blocks = 19456,      /* 19 MiB, em blocos de 1 KiB */
        .nb_passes = 2,
        .nb_lanes  = 1,
    };
    crypto_argon2_inputs ent = {
        .pass = (const uint8_t *)senha,
        .pass_size = (uint32_t)strlen(senha),
        .salt = sal,
        .salt_size = TAM_SAL,
    };
    void *area = malloc((size_t)cfg.nb_blocks * 1024);
    if (area == NULL) return -1;
    crypto_argon2(chave, TAM_CHAVE, area, cfg, ent, crypto_argon2_no_extras);
    free(area);
    return 0;
}

/* --- Conversão Hexadecimal --- */
static char *bytes_para_hex(const uint8_t *buf, size_t n) {
    static const char digitos[] = "0123456789abcdef";
    char *hex = malloc(n * 2 + 1);
    if (!hex) return NULL;
    for (size_t i = 0; i < n; i++) {
        hex[i * 2]     = digitos[(buf[i] >> 4) & 0x0F];
        hex[i * 2 + 1] = digitos[buf[i] & 0x0F];
    }
    hex[n * 2] = '\0';
    return hex;
}

static int hex_para_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int hex_para_bytes(const char *hex, uint8_t *buf, size_t n) {
    if (!hex || strlen(hex) != n * 2) return -1;
    for (size_t i = 0; i < n; i++) {
        int hi = hex_para_nibble(hex[i * 2]);
        int lo = hex_para_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return -1;
        buf[i] = (uint8_t)((hi << 4) | lo);
    }
    return 0;
}

/* --- Interface pública de segredo.h --- */

int segredo_ler_senha(char *senha, size_t tam) {
    if (!senha || tam == 0) return -1;
    fputs("senha: ", stderr);
    fflush(stderr);
    struct termios antes, sem_eco;
    int tty = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &antes) == 0;
    if (tty) {
        sem_eco = antes;
        sem_eco.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &sem_eco);
    }
    char *ok = fgets(senha, (int)tam, stdin);
    if (tty) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &antes);
        fputc('\n', stderr);
    }
    if (ok == NULL) return -1;
    senha[strcspn(senha, "\n")] = '\0';
    return 0;
}

int segredo_cifrar(const char *senha, const char *chave,
                   const char *claro, Entrada *e) {
    if (!senha || !chave || !claro || !e) return -1;

    uint8_t sal[TAM_SAL], nonce[TAM_NONCE], k[TAM_CHAVE];
    if (bytes_aleatorios(sal, TAM_SAL) != 0 ||
        bytes_aleatorios(nonce, TAM_NONCE) != 0 ||
        derivar_chave(senha, sal, k) != 0) {
        return -1;
    }

    size_t n = strlen(claro);
    /* Grava cifrado (n bytes) seguido da tag (16 bytes) */
    uint8_t *pacote = malloc(n + TAM_TAG);
    if (!pacote) {
        crypto_wipe(k, sizeof k);
        return -1;
    }

    crypto_aead_lock(pacote, pacote + n, k, nonce,
                     (const uint8_t *)chave, strlen(chave),
                     (const uint8_t *)claro, n);
    crypto_wipe(k, sizeof k);

    char *sal_hex   = bytes_para_hex(sal, TAM_SAL);
    char *nonce_hex = bytes_para_hex(nonce, TAM_NONCE);
    char *valor_hex = bytes_para_hex(pacote, n + TAM_TAG);
    free(pacote);

    if (!sal_hex || !nonce_hex || !valor_hex) {
        free(sal_hex);
        free(nonce_hex);
        free(valor_hex);
        return -1;
    }

    e->safe  = 1;
    e->sal   = sal_hex;
    e->nonce = nonce_hex;
    e->valor = valor_hex;
    return 0;
}

char *segredo_decifrar(const char *senha, const char *chave,
                       const Entrada *e) {
    if (!senha || !chave || !e || !e->safe || !e->sal || !e->nonce || !e->valor) {
        return NULL;
    }

    size_t hex_len = strlen(e->valor);
    if (hex_len < TAM_TAG * 2 || hex_len % 2 != 0) return NULL;

    size_t total_bytes = hex_len / 2;
    size_t n = total_bytes - TAM_TAG;

    uint8_t sal[TAM_SAL], nonce[TAM_NONCE];
    if (hex_para_bytes(e->sal, sal, TAM_SAL) != 0 ||
        hex_para_bytes(e->nonce, nonce, TAM_NONCE) != 0) {
        return NULL;
    }

    uint8_t *pacote = malloc(total_bytes);
    if (!pacote) return NULL;
    if (hex_para_bytes(e->valor, pacote, total_bytes) != 0) {
        free(pacote);
        return NULL;
    }

    uint8_t k[TAM_CHAVE];
    if (derivar_chave(senha, sal, k) != 0) {
        free(pacote);
        return NULL;
    }

    char *claro = malloc(n + 1);
    if (!claro) {
        crypto_wipe(k, sizeof k);
        free(pacote);
        return NULL;
    }

    int r = crypto_aead_unlock((uint8_t *)claro, pacote + n, k, nonce,
                               (const uint8_t *)chave, strlen(chave),
                               pacote, n);
    crypto_wipe(k, sizeof k);
    free(pacote);

    if (r != 0) {
        crypto_wipe(claro, n + 1);
        free(claro);
        return NULL;
    }

    claro[n] = '\0';
    return claro;
}