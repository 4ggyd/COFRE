#include "arquivo.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *s;
    size_t pos;
} Parser;

static void pular_ws(Parser *p) {
    while (p->s[p->pos] != '\0' &&
           (p->s[p->pos] == ' ' || p->s[p->pos] == '\n' ||
            p->s[p->pos] == '\r' || p->s[p->pos] == '\t')) {
        p->pos++;
    }
}

static int consumir_char(Parser *p, char esperado) {
    pular_ws(p);
    if (p->s[p->pos] != esperado) return -1;
    p->pos++;
    return 0;
}

static int eh_hex_minusculo(const char *s, size_t tam_exato, int par_minimo) {
    if (!s) return 0;
    size_t len = strlen(s);
    if (tam_exato > 0 && len != tam_exato) return 0;
    if (par_minimo > 0) {
        if (len < (size_t)par_minimo || (len % 2) != 0) return 0;
    }
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        int ok_dig = (c >= '0' && c <= '9');
        int ok_hex = (c >= 'a' && c <= 'f');
        if (!ok_dig && !ok_hex) return 0;
    }
    return 1;
}

static int ler_string_json(Parser *p, char **out) {
    pular_ws(p);
    if (p->s[p->pos] != '"') return -1;
    p->pos++;

    size_t cap = 64;
    size_t len = 0;
    char *buf = malloc(cap);
    if (!buf) return -1;

    while (p->s[p->pos] != '\0') {
        char c = p->s[p->pos++];
        if (c == '"') {
            buf[len] = '\0';
            *out = buf;
            return 0;
        }
        if (c == '\\') {
            char esc = p->s[p->pos++];
            if (esc == '\0') {
                free(buf);
                return -1;
            }
            if (esc == '"' || esc == '\\') {
                c = esc;
            } else if (esc == 'n') {
                c = '\n';
            } else if (esc == 'r') {
                c = '\r';
            } else if (esc == 't') {
                c = '\t';
            } else {
                free(buf);
                return -1;
            }
        } else if ((unsigned char)c < 0x20) {
            free(buf);
            return -1;
        }

        if (len + 2 > cap) {
            cap *= 2;
            char *novo = realloc(buf, cap);
            if (!novo) {
                free(buf);
                return -1;
            }
            buf = novo;
        }
        buf[len++] = c;
    }

    free(buf);
    return -1;
}

static int ler_bool_json(Parser *p, int *out) {
    pular_ws(p);
    if (strncmp(p->s + p->pos, "true", 4) == 0) {
        p->pos += 4;
        *out = 1;
        return 0;
    }
    if (strncmp(p->s + p->pos, "false", 5) == 0) {
        p->pos += 5;
        *out = 0;
        return 0;
    }
    return -1;
}

static char *ler_arquivo_inteiro(const char *nome) {
    FILE *f = fopen(nome, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long tamanho = ftell(f);
    if (tamanho < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char *buf = malloc((size_t)tamanho + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }

    size_t lidos = fread(buf, 1, (size_t)tamanho, f);
    int err = ferror(f);
    fclose(f);

    if (err || lidos != (size_t)tamanho) {
        free(buf);
        return NULL;
    }
    buf[lidos] = '\0';
    return buf;
}

static void liberar_entrada_temp(Entrada *e) {
    free(e->valor);
    free(e->sal);
    free(e->nonce);
    e->valor = NULL;
    e->sal = NULL;
    e->nonce = NULL;
}

static int ler_objeto_entrada(Parser *p, Entrada *ent) {
    memset(ent, 0, sizeof(*ent));
    int tem_safe = 0;
    int tem_valor = 0;

    if (consumir_char(p, '{') != 0) goto erro;
    pular_ws(p);

    if (p->s[p->pos] == '}') {
        p->pos++;
        goto erro;
    }

    while (1) {
        char *campo = NULL;
        if (ler_string_json(p, &campo) != 0) goto erro;
        if (consumir_char(p, ':') != 0) {
            free(campo);
            goto erro;
        }

        if (strcmp(campo, "safe") == 0) {
            if (ler_bool_json(p, &ent->safe) != 0) {
                free(campo);
                goto erro;
            }
            tem_safe = 1;
        } else if (strcmp(campo, "valor") == 0) {
            free(ent->valor);
            ent->valor = NULL;
            if (ler_string_json(p, &ent->valor) != 0) {
                free(campo);
                goto erro;
            }
            tem_valor = 1;
        } else if (strcmp(campo, "sal") == 0) {
            free(ent->sal);
            ent->sal = NULL;
            if (ler_string_json(p, &ent->sal) != 0) {
                free(campo);
                goto erro;
            }
        } else if (strcmp(campo, "nonce") == 0) {
            free(ent->nonce);
            ent->nonce = NULL;
            if (ler_string_json(p, &ent->nonce) != 0) {
                free(campo);
                goto erro;
            }
        } else {
            free(campo);
            goto erro;
        }

        free(campo);
        pular_ws(p);
        if (p->s[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->s[p->pos] == '}') {
            p->pos++;
            break;
        }
        goto erro;
    }

    if (!tem_safe || !tem_valor) goto erro;

    if (ent->safe) {
        if (!eh_hex_minusculo(ent->sal, 32, 0)) goto erro;
        if (!eh_hex_minusculo(ent->nonce, 48, 0)) goto erro;
        if (!eh_hex_minusculo(ent->valor, 0, 32)) goto erro;
    } else {
        free(ent->sal);
        free(ent->nonce);
        ent->sal = NULL;
        ent->nonce = NULL;
    }

    return 0;

erro:
    liberar_entrada_temp(ent);
    return -1;
}

int arquivo_carregar(const char *nome, Dict *d) {
    if (!nome || !d) return -1;

    FILE *teste = fopen(nome, "rb");
    if (!teste) {
        if (errno == ENOENT) return 0;
        return -1;
    }
    fclose(teste);

    char *conteudo = ler_arquivo_inteiro(nome);
    if (!conteudo) return -1;

    Parser p = { .s = conteudo, .pos = 0 };
    if (consumir_char(&p, '{') != 0) {
        free(conteudo);
        return -1;
    }

    pular_ws(&p);
    if (p.s[p.pos] == '}') {
        p.pos++;
        pular_ws(&p);
        int ok = (p.s[p.pos] == '\0');
        free(conteudo);
        return ok ? 0 : -1;
    }

    while (1) {
        char *chave = NULL;
        if (ler_string_json(&p, &chave) != 0) {
            free(conteudo);
            return -1;
        }
        if (consumir_char(&p, ':') != 0) {
            free(chave);
            free(conteudo);
            return -1;
        }

        Entrada ent;
        if (ler_objeto_entrada(&p, &ent) != 0) {
            free(chave);
            free(conteudo);
            return -1;
        }

        int ins = dict_inserir(d, chave, &ent);
        free(chave);
        liberar_entrada_temp(&ent);
        if (ins < 0) {
            free(conteudo);
            return -1;
        }

        pular_ws(&p);
        if (p.s[p.pos] == ',') {
            p.pos++;
            continue;
        }
        if (p.s[p.pos] == '}') {
            p.pos++;
            break;
        }
        free(conteudo);
        return -1;
    }

    pular_ws(&p);
    int fim_ok = (p.s[p.pos] == '\0');
    free(conteudo);
    return fim_ok ? 0 : -1;
}

typedef struct {
    FILE *f;
    int erro;
    int primeira;
} GravadorCtx;

static void imprimir_escapado(FILE *f, const char *s) {
    fputc('"', f);
    for (const char *p = s; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            fputc('\\', f);
            fputc(*p, f);
        } else if (*p == '\n') {
            fputs("\\n", f);
        } else if (*p == '\r') {
            fputs("\\r", f);
        } else if (*p == '\t') {
            fputs("\\t", f);
        } else {
            fputc(*p, f);
        }
    }
    fputc('"', f);
}

static void visitar_entrada(const char *chave, const Entrada *e, void *ctx) {
    GravadorCtx *g = ctx;
    if (g->erro) return;

    if (!g->primeira) {
        if (fputs(",\n", g->f) == EOF) {
            g->erro = 1;
            return;
        }
    }
    g->primeira = 0;

    if (fputs("  ", g->f) == EOF) { g->erro = 1; return; }
    imprimir_escapado(g->f, chave);
    if (fputs(": {\n", g->f) == EOF) { g->erro = 1; return; }

    if (fprintf(g->f, "    \"safe\": %s,\n", e->safe ? "true" : "false") < 0) {
        g->erro = 1;
        return;
    }

    if (e->safe) {
        if (e->sal) {
            if (fputs("    \"sal\": ", g->f) == EOF) { g->erro = 1; return; }
            imprimir_escapado(g->f, e->sal);
            if (fputs(",\n", g->f) == EOF) { g->erro = 1; return; }
        }
        if (e->nonce) {
            if (fputs("    \"nonce\": ", g->f) == EOF) { g->erro = 1; return; }
            imprimir_escapado(g->f, e->nonce);
            if (fputs(",\n", g->f) == EOF) { g->erro = 1; return; }
        }
    }

    if (fputs("    \"valor\": ", g->f) == EOF) { g->erro = 1; return; }
    imprimir_escapado(g->f, e->valor ? e->valor : "");
    if (fputs("\n  }", g->f) == EOF) { g->erro = 1; return; }

    if (ferror(g->f)) g->erro = 1;
}

int arquivo_salvar(const char *nome, const Dict *d) {
    if (!nome || !d) return -1;

    size_t n = strlen(nome);
    char *tmp = malloc(n + 5);
    if (!tmp) return -1;
    snprintf(tmp, n + 5, "%s.tmp", nome);

    FILE *f = fopen(tmp, "wb");
    if (!f) {
        free(tmp);
        return -1;
    }

    GravadorCtx ctx = { .f = f, .erro = 0, .primeira = 1 };
    if (fputs("{\n", f) == EOF) {
        ctx.erro = 1;
    } else {
        dict_percorrer(d, visitar_entrada, &ctx);
        if (!ctx.erro) {
            if (!ctx.primeira && fputc('\n', f) == EOF) ctx.erro = 1;
            if (!ctx.erro && fputs("}\n", f) == EOF) ctx.erro = 1;
        }
    }

    if (fflush(f) != 0) ctx.erro = 1;
    if (fclose(f) != 0) ctx.erro = 1;

    if (ctx.erro) {
        remove(tmp);
        free(tmp);
        return -1;
    }

    if (rename(tmp, nome) != 0) {
        remove(tmp);
        free(tmp);
        return -1;
    }

    free(tmp);
    return 0;
}