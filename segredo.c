/* segredo.c: senha, Argon2id e XChaCha20-Poly1305 (etapa 3).
 *
 * Use o Monocypher (monocypher/monocypher.h): crypto_argon2,
 * crypto_aead_lock, crypto_aead_unlock e crypto_wipe. Os parâmetros do
 * Argon2id estão no enunciado. Peças prontas para adaptar em
 * apoio/senha.c, apoio/aleatorio.c, apoio/cripto.c e
 * apoio/exemplos_mono.c. Teste com:  make etapa3
 */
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

#define SAL_BYTES    16
#define NONCE_BYTES  24
#define CHAVE_BYTES  32
#define TAG_BYTES    16

/* Argon2id: parâmetros fixos do enunciado. Com outros números, a mesma
   senha dá outra chave e o cofre não abre o arquivo de outro programa. */
#define ARGON2_BLOCOS  19456   /* blocos de 1 KiB: 19 MiB */
#define ARGON2_PASSADAS 2
#define ARGON2_FAIXAS   1

/* Peças internas                                                      */

/* Enche buf com n bytes imprevisíveis do kernel (getrandom); 0 ok, -1
   erro. Nunca usa rand(). Se falhar, quem chama não pode seguir com um
   sal ou nonce zerado. */
static int bytes_aleatorios(uint8_t *buf, size_t n) {
    size_t lidos = 0;
    while (lidos < n) {                /* getrandom pode entregar menos */
        ssize_t r = getrandom(buf + lidos, n - lidos, 0);
        if (r < 0) return -1;
        lidos += (size_t)r;
    }
    return 0;
}

/* Senha + sal de 16 bytes -> chave de 32 bytes (Argon2id); 0 ok, -1 se
   faltar memória. */
static int derivar_chave(const char *senha, const uint8_t sal[SAL_BYTES],
                         uint8_t chave[CHAVE_BYTES]) {
    crypto_argon2_config cfg = {
        .algorithm = CRYPTO_ARGON2_ID,
        .nb_blocks = ARGON2_BLOCOS,
        .nb_passes = ARGON2_PASSADAS,
        .nb_lanes  = ARGON2_FAIXAS,
    };
    crypto_argon2_inputs ent = {
        .pass      = (const uint8_t *)senha,
        .pass_size = (uint32_t)strlen(senha),
        .salt      = sal,
        .salt_size = SAL_BYTES,
    };
    size_t tam_area = (size_t)cfg.nb_blocks * 1024;
    void *area = malloc(tam_area);     /* 19 MiB: no heap, não na pilha */
    if (area == NULL) return -1;
    crypto_argon2(chave, CHAVE_BYTES, area, cfg, ent,
                  crypto_argon2_no_extras);
    crypto_wipe(area, tam_area);       /* a área foi misturada com a senha */
    free(area);
    return 0;
}

/* saida precisa de 2n + 1 posições. */
static void para_hex(const uint8_t *b, size_t n, char *saida) {
    static const char dig[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        saida[2 * i]     = dig[b[i] >> 4];
        saida[2 * i + 1] = dig[b[i] & 0x0f];
    }
    saida[2 * n] = '\0';
}

static int valor_hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;                         /* maiúscula também é erro */
}

/* Lê exatamente n bytes de s (2n dígitos); 0 ok, -1 erro. */
static int de_hex(const char *s, uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int alto = valor_hex(s[2 * i]);
        int baixo = alto < 0 ? -1 : valor_hex(s[2 * i + 1]);
        if (baixo < 0) return -1;
        b[i] = (uint8_t)(alto << 4 | baixo);
    }
    return s[2 * n] == '\0' ? 0 : -1;
}

/* 1 se s só tem dígitos 0-9a-f; *digitos recebe o comprimento. */
static int so_hex(const char *s, size_t *digitos) {
    size_t n = 0;
    for (; s[n] != '\0'; n++)
        if (valor_hex(s[n]) < 0) return 0;
    *digitos = n;
    return 1;
}


/* Interface de segredo.h                                              */


int segredo_ler_senha(char *senha, size_t tam) {
    if (senha == NULL || tam == 0) return -1;
    fputs("senha: ", stderr);
    fflush(stderr);
    struct termios antes, sem_eco;
    int tty = isatty(STDIN_FILENO)
              && tcgetattr(STDIN_FILENO, &antes) == 0;
    if (tty) {
        sem_eco = antes;
        sem_eco.c_lflag &= ~(tcflag_t)ECHO;        /* desliga o eco */
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &sem_eco);
    }
    char *ok = fgets(senha, (int)tam, stdin);      /* linha inteira */
    if (tty) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &antes); /* religa o eco */
        fputc('\n', stderr);       /* o Enter não apareceu na tela */
    }
    if (ok == NULL) {
        senha[0] = '\0';
        return -1;
    }
    senha[strcspn(senha, "\n")] = '\0';
    return 0;
}

int segredo_cifrar(const char *senha, const char *chave,
                   const char *claro, Entrada *e) {
    if (senha == NULL || chave == NULL || claro == NULL || e == NULL)
        return -1;
    size_t n = strlen(claro);
    if (n > SIZE_MAX / 4) return -1;               /* tamanhos sem estouro */

    uint8_t sal[SAL_BYTES], nonce[NONCE_BYTES], k[CHAVE_BYTES];
    uint8_t *cif = malloc(n + TAG_BYTES);          /* cifrado + tag */
    char *sal_hex = malloc(2 * SAL_BYTES + 1);
    char *nonce_hex = malloc(2 * NONCE_BYTES + 1);
    char *val_hex = malloc(2 * (n + TAG_BYTES) + 1);

    int ok = cif != NULL && sal_hex != NULL && nonce_hex != NULL
             && val_hex != NULL
             && bytes_aleatorios(sal, sizeof sal) == 0       /* novos a  */
             && bytes_aleatorios(nonce, sizeof nonce) == 0   /* cada vez */
             && derivar_chave(senha, sal, k) == 0;
    if (ok) {
        /* o nome da chave é o dado associado: entra na tag, sem ser
           cifrado. A tag vai logo depois do cifrado (cif + n). */
        crypto_aead_lock(cif, cif + n, k, nonce,
                         (const uint8_t *)chave, strlen(chave),
                         (const uint8_t *)claro, n);
        para_hex(sal, sizeof sal, sal_hex);
        para_hex(nonce, sizeof nonce, nonce_hex);
        para_hex(cif, n + TAG_BYTES, val_hex);
    }
    crypto_wipe(k, sizeof k);
    free(cif);

    if (!ok) {
        free(sal_hex);
        free(nonce_hex);
        free(val_hex);
        return -1;
    }
    e->safe = 1;
    e->sal = sal_hex;
    e->nonce = nonce_hex;
    e->valor = val_hex;
    return 0;
}

int segredo_entrada_valida(const Entrada *e) {
    size_t d;
    return e != NULL && e->safe
           && e->sal != NULL && so_hex(e->sal, &d) && d == 2 * SAL_BYTES
           && e->nonce != NULL && so_hex(e->nonce, &d)
           && d == 2 * NONCE_BYTES
           && e->valor != NULL && so_hex(e->valor, &d)
           && d % 2 == 0 && d >= 2 * TAG_BYTES;
}

char *segredo_decifrar(const char *senha, const char *chave,
                       const Entrada *e) {
    if (senha == NULL || chave == NULL || !segredo_entrada_valida(e))
        return NULL;
    size_t n = strlen(e->valor) / 2 - TAG_BYTES;   /* bytes do texto */

    uint8_t sal[SAL_BYTES], nonce[NONCE_BYTES], k[CHAVE_BYTES];
    uint8_t *cif = malloc(n + TAG_BYTES);          /* cifrado + tag */
    char *claro = malloc(n + 1);                   /* +1: o '\0' */
    char *res = NULL;

    if (cif != NULL && claro != NULL
        && de_hex(e->sal, sal, sizeof sal) == 0
        && de_hex(e->nonce, nonce, sizeof nonce) == 0
        && de_hex(e->valor, cif, n + TAG_BYTES) == 0
        && derivar_chave(senha, sal, k) == 0) {
        /* 0 só se a tag confere: senha, sal, nonce, cifrado e nome da
           chave (dado associado) têm de estar todos certos */
        if (crypto_aead_unlock((uint8_t *)claro, cif + n, k, nonce,
                               (const uint8_t *)chave, strlen(chave),
                               cif, n) == 0) {
            claro[n] = '\0';       /* o cifrado não guarda o '\0' */
            res = claro;
            claro = NULL;
        }
    }
    crypto_wipe(k, sizeof k);
    free(cif);
    if (claro != NULL) {
        crypto_wipe(claro, n + 1);
        free(claro);
    }
    return res;
}
