/* cofre.c: o programa (etapas 2 e 3).
 *
 *   ./cofre --get CHAVE
 *   ./cofre --add [--safe] CHAVE VALOR
 *   ./cofre --set CHAVE VALOR
 *   ./cofre --remove CHAVE
 *
 * Na saída padrão, só a resposta: o valor no --get, a chave nos outros.
 * O "senha: " e as mensagens de erro vão para a saída de erro.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arquivo.h"
#include "dict.h"
#include "monocypher.h"
#include "segredo.h"

#define ARQUIVO "safe.json"

enum {
    OK           = 0,   /* deu certo                                  */
    ERRO_USO     = 1,   /* operação desconhecida, argumentos errados  */
    ERRO_CHAVE   = 2,   /* --add de chave que existe; demais, ausente */
    ERRO_SENHA   = 3,   /* senha incorreta ou entrada adulterada      */
    ERRO_ARQUIVO = 4    /* safe.json fora do formato                  */
};

/* Pede a senha (stdin) e decifra a entrada segura. Devolve o texto em
   claro (malloc) ou NULL, com *codigo = ERRO_ARQUIVO (entrada mal
   formada), ERRO_USO (não veio senha) ou ERRO_SENHA. A senha fica em
   senha; quem chama apaga. */
static char *abrir_segura(const char *chave, const Entrada *e, char *senha, int *codigo) {
    if (!segredo_entrada_valida(e)) { *codigo = ERRO_ARQUIVO; return NULL; }
    if (segredo_ler_senha(senha, SEGREDO_MAX_SENHA) != 0) { *codigo = ERRO_USO; return NULL; }
    char *claro = segredo_decifrar(senha, chave, e);
    if (claro == NULL) *codigo = ERRO_SENHA;
    return claro;
}

static int cifrar_e_inserir(Dict *d, const char *senha, const char *chave, const char *valor) {
    Entrada nova;
    if (segredo_cifrar(senha, chave, valor, &nova) != 0) return -1;
    int r = dict_inserir(d, chave, &nova);
    free(nova.valor); free(nova.sal); free(nova.nonce);
    return r < 0 ? -1 : 0;
}

int main(int argc, char **argv) {
    int codigo = OK;
    char senha[SEGREDO_MAX_SENHA] = "";
    Dict *d = NULL;

    /* 1. argumentos */
    if (argc < 3) return ERRO_USO;
    const char *op = argv[1];
    int seguro = 0, esperados;
    if (strcmp(op, "--get") == 0 || strcmp(op, "--remove") == 0) esperados = 3;
    else if (strcmp(op, "--set") == 0) esperados = 4;
    else if (strcmp(op, "--add") == 0) {
        seguro = strcmp(argv[2], "--safe") == 0;
        esperados = seguro ? 5 : 4;
    } else return ERRO_USO;
    if (argc != esperados) return ERRO_USO;
    const char *chave = argv[esperados == 5 ? 3 : 2];
    const char *valor = esperados == 5 ? argv[4] : esperados == 4 ? argv[3] : NULL;

    /* 2. carregar */
    d = dict_criar(16);
    if (d == NULL) return ERRO_USO;
    if (arquivo_carregar(ARQUIVO, d) != 0) { dict_destruir(d); return ERRO_ARQUIVO; }

    /* 3. a chave existe? */
    const Entrada *e = dict_buscar(d, chave);
    int existe = e != NULL;
    if (strcmp(op, "--add") == 0 ? existe : !existe) { dict_destruir(d); return ERRO_CHAVE; }

    int mudou = 0;
    if (strcmp(op, "--add") == 0) {
        if (!seguro) {
            Entrada novo = { 0, (char *)valor, NULL, NULL };
            mudou = dict_inserir(d, chave, &novo) >= 0;
        } else if (segredo_ler_senha(senha, sizeof senha) != 0) codigo = ERRO_USO;
        else mudou = cifrar_e_inserir(d, senha, chave, valor) == 0;
        if (!mudou && codigo == OK) codigo = ERRO_USO;
    } else if (!e->safe) {
        if (strcmp(op, "--get") == 0) printf("%s\n", e->valor);
        else if (strcmp(op, "--set") == 0) {
            Entrada novo = { 0, (char *)valor, NULL, NULL };
            mudou = dict_inserir(d, chave, &novo) >= 0;
        } else mudou = dict_remover(d, chave);
    } else {
        /* 4. entrada segura: senha e decifrar antes de ler, trocar ou remover */
        char *claro = abrir_segura(chave, e, senha, &codigo);
        if (claro != NULL) {
            if (strcmp(op, "--get") == 0) printf("%s\n", claro);
            else if (strcmp(op, "--set") == 0) mudou = cifrar_e_inserir(d, senha, chave, valor) == 0;
            else mudou = dict_remover(d, chave);
            crypto_wipe(claro, strlen(claro));
            free(claro);
        }
    }

    /* 5. gravar se algo mudou */
    if (mudou) {
        if (arquivo_salvar(ARQUIVO, d) != 0) codigo = ERRO_ARQUIVO;
        else if (strcmp(op, "--get") != 0) printf("%s\n", chave);
    }

    /* 6. apagar a senha e liberar */
    crypto_wipe(senha, sizeof senha);
    dict_destruir(d);
    return codigo;
}