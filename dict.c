/* dict.c: a tabela hash do grupo (etapa 1).
 *
 * Implemente aqui todas as funções de dict.h. Escolha a função hash e o
 * tratamento de colisões (encadeamento ou endereçamento aberto) com a
 * ajuda de algoritmos_hash.html e cenarios.html, e justifique no
 * RELATORIO.md. Teste com:  make etapa1   (ou make etapa1 SAN=1)
 */
#include <stdlib.h>
#include <string.h>
#include "dict.h"

/* Cada nó guarda a chave duplicada, a struct Entrada e o ponteiro para o próximo */
typedef struct No No;
struct No {
    char *chave;
    Entrada entrada;
    No *prox;
};

/* Estrutura interna da tabela hash (tipo opaco) */
struct Dict {
    No **baldes;
    size_t m; /* quantidade de baldes (capacidade) */
    size_t n; /* total de pares armazenados */
};

/*Funções Auxiliares internas*/

/* Pré-hash djb2 para strings */
static size_t hash_djb2(const char *str) {
    size_t hash = 5381;
    int c;
    while ((c = (unsigned char)*str++)) {
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
    }
    return hash;
}

/* Duplicação segura em C11 puro: evita warnings com -std=c11 */
static char *duplica_str(const char *s) {
    if (s == NULL) return NULL;
    size_t len = strlen(s);
    char *copia = (char *) malloc(len + 1);
    if (copia != NULL) {
        memcpy(copia, s, len + 1);
    }
    return copia;
}

/* Libera as strings dinâmicas de uma Entrada e zera os ponteiros */
static void limpa_campos_entrada(Entrada *e) {
    if (e == NULL) return;
    free(e->valor);
    free(e->sal);
    free(e->nonce);
    e->valor = NULL;
    e->sal = NULL;
    e->nonce = NULL;
}

/* Redimensiona a tabela dobrando os baldes e reespalhando os nós */
static int dict_redimensionar(Dict *d) {
    size_t novo_m = d->m * 2;
    No **novos_baldes = (No **) calloc(novo_m, sizeof(No *));
    if (novos_baldes == NULL) return 0; /* Falha de alocação */

    for (size_t i = 0; i < d->m; i++) {
        No *atual = d->baldes[i];
        while (atual != NULL) {
            No *prox = atual->prox;
            size_t novo_idx = hash_djb2(atual->chave) % novo_m;

            /* Insere na cabeça da lista do novo balde */
            atual->prox = novos_baldes[novo_idx];
            novos_baldes[novo_idx] = atual;

            atual = prox;
        }
    }

    free(d->baldes);
    d->baldes = novos_baldes;
    d->m = novo_m;
    return 1;
}

/*Funções da interface*/

Dict *dict_criar(size_t capacidade) {
    Dict *d = (Dict *) malloc(sizeof(Dict));
    if (d == NULL) return NULL;

    /* Capacidade 0 ou negativa inicia com tamanho padrão 16 */
    d->m = (capacidade > 0) ? capacidade : 16;
    d->n = 0;

    d->baldes = (No **) calloc(d->m, sizeof(No *));
    if (d->baldes == NULL) {
        free(d);
        return NULL;
    }

    return d;
}

void dict_destruir(Dict *d) {
    if (d == NULL) return;

    for (size_t i = 0; i < d->m; i++) {
        No *atual = d->baldes[i];
        while (atual != NULL) {
            No *temp = atual;
            atual = atual->prox;

            free(temp->chave);
            limpa_campos_entrada(&temp->entrada);
            free(temp);
        }
    }

    free(d->baldes);
    free(d);
}

size_t dict_tamanho(const Dict *d) {
    if (d == NULL) return 0;
    return d->n;
}

double dict_carga(const Dict *d) {
    if (d == NULL || d->m == 0) return 0.0;
    return (double)d->n / (double)d->m;
}

int dict_inserir(Dict *d, const char *chave, const Entrada *e) {
    if (d == NULL || chave == NULL || e == NULL) return -1;

    size_t idx = hash_djb2(chave) % d->m;
    No *atual = d->baldes[idx];

    /* Caso 1: Chave já existe -> Atualiza valor e retorna 0 sem redimensionar */
    while (atual != NULL) {
        if (strcmp(atual->chave, chave) == 0) {
            char *novo_v = duplica_str(e->valor);
            char *novo_s = duplica_str(e->sal);
            char *novo_n = duplica_str(e->nonce);

            if ((e->valor && !novo_v) || (e->sal && !novo_s) || (e->nonce && !novo_n)) {
                free(novo_v);
                free(novo_s);
                free(novo_n);
                return -1;
            }

            limpa_campos_entrada(&atual->entrada);
            atual->entrada.safe = e->safe;
            atual->entrada.valor = novo_v;
            atual->entrada.sal = novo_s;
            atual->entrada.nonce = novo_n;
            return 0; /* 0 = atualizou existente */
        }
        atual = atual->prox;
    }

    /* Caso 2: Chave nova -> Dobra a tabela se o fator de carga atingir 1.0 */
    if (dict_carga(d) >= 1.0) {
        if (dict_redimensionar(d)) {
            idx = hash_djb2(chave) % d->m; /* Recalcula o índice com a nova capacidade */
        }
    }

    No *novo = (No *) malloc(sizeof(No));
    if (novo == NULL) return -1;

    novo->chave = duplica_str(chave);
    novo->entrada.safe = e->safe;
    novo->entrada.valor = duplica_str(e->valor);
    novo->entrada.sal = duplica_str(e->sal);
    novo->entrada.nonce = duplica_str(e->nonce);

    if (!novo->chave || 
        (e->valor && !novo->entrada.valor) || 
        (e->sal && !novo->entrada.sal) || 
        (e->nonce && !novo->entrada.nonce)) {
        free(novo->chave);
        limpa_campos_entrada(&novo->entrada);
        free(novo);
        return -1;
    }

    novo->prox = d->baldes[idx];
    d->baldes[idx] = novo;
    d->n++;

    return 1; /* 1 = chave nova inserida */
}

const Entrada *dict_buscar(const Dict *d, const char *chave) {
    if (d == NULL || chave == NULL) return NULL;

    size_t idx = hash_djb2(chave) % d->m;
    No *atual = d->baldes[idx];

    while (atual != NULL) {
        if (strcmp(atual->chave, chave) == 0) {
            return &atual->entrada;
        }
        atual = atual->prox;
    }

    return NULL;
}

int dict_remover(Dict *d, const char *chave) {
    if (d == NULL || chave == NULL || d->n == 0) return 0;

    size_t idx = hash_djb2(chave) % d->m;
    No *atual = d->baldes[idx];
    No *anterior = NULL;

    while (atual != NULL) {
        if (strcmp(atual->chave, chave) == 0) {
            if (anterior == NULL) {
                d->baldes[idx] = atual->prox;
            } else {
                anterior->prox = atual->prox;
            }

            free(atual->chave);
            limpa_campos_entrada(&atual->entrada);
            free(atual);

            d->n--;
            return 1; /* 1 = removeu com sucesso */
        }
        anterior = atual;
        atual = atual->prox;
    }

    return 0; /* 0 = chave inexistente */
}

void dict_percorrer(const Dict *d, void (*visitar)(const char *chave, const Entrada *e, void *ctx), void *ctx) {
    if (d == NULL || visitar == NULL) return;

    for (size_t i = 0; i < d->m; i++) {
        No *atual = d->baldes[i];
        while (atual != NULL) {
            visitar(atual->chave, &atual->entrada, ctx);
            atual = atual->prox;
        }
    }
}
