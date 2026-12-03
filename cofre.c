#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arquivo.h"
#include "dict.h"
#include "segredo.h"

#define ARQUIVO "safe.json"

enum {
    OK           = 0,
    ERRO_USO     = 1,
    ERRO_CHAVE   = 2,
    ERRO_SENHA   = 3,
    ERRO_ARQUIVO = 4
};

typedef enum {
    OP_INVALIDA = 0,
    OP_GET,
    OP_ADD,
    OP_SET,
    OP_REMOVE
} Operacao;

typedef struct {
    Operacao op;
    int safe;
    const char *chave;
    const char *valor;
} Comando;

static int parse_args(int argc, char **argv, Comando *cmd) {
    memset(cmd, 0, sizeof(*cmd));
    if (argc < 3) return -1;

    if (strcmp(argv[1], "--get") == 0) {
        if (argc != 3) return -1;
        cmd->op = OP_GET;
        cmd->chave = argv[2];
        return 0;
    }
    if (strcmp(argv[1], "--remove") == 0) {
        if (argc != 3) return -1;
        cmd->op = OP_REMOVE;
        cmd->chave = argv[2];
        return 0;
    }
    if (strcmp(argv[1], "--set") == 0) {
        if (argc != 4) return -1;
        cmd->op = OP_SET;
        cmd->chave = argv[2];
        cmd->valor = argv[3];
        return 0;
    }
    if (strcmp(argv[1], "--add") == 0) {
        if (argc == 4) {
            cmd->op = OP_ADD;
            cmd->safe = 0;
            cmd->chave = argv[2];
            cmd->valor = argv[3];
            return 0;
        }
        if (argc == 5 && strcmp(argv[2], "--safe") == 0) {
            cmd->op = OP_ADD;
            cmd->safe = 1;
            cmd->chave = argv[3];
            cmd->valor = argv[4];
            return 0;
        }
        return -1;
    }

    return -1;
}

int main(int argc, char **argv) {
    Comando cmd;
    if (parse_args(argc, argv, &cmd) != 0) {
        fprintf(stderr, "cofre: argumentos invalidos\n");
        return ERRO_USO;
    }

    Dict *d = dict_criar(16);
    if (!d) {
        fprintf(stderr, "cofre: falha de memoria\n");
        return ERRO_ARQUIVO;
    }

    if (arquivo_carregar(ARQUIVO, d) != 0) {
        fprintf(stderr, "cofre: arquivo invalido\n");
        dict_destruir(d);
        return ERRO_ARQUIVO;
    }

    const Entrada *existente = dict_buscar(d, cmd.chave);
    int status = OK;

    if (cmd.op == OP_ADD) {
        if (existente != NULL) {
            fprintf(stderr, "cofre: chave ja existe\n");
            status = ERRO_CHAVE;
        } else if (cmd.safe) {
            fprintf(stderr, "cofre: --safe nao implementado na etapa 2\n");
            status = ERRO_USO;
        } else {
            Entrada nova = {
                .safe = 0,
                .valor = (char *)cmd.valor,
                .sal = NULL,
                .nonce = NULL
            };
            if (dict_inserir(d, cmd.chave, &nova) < 0) {
                fprintf(stderr, "cofre: falha ao inserir\n");
                status = ERRO_ARQUIVO;
            } else if (arquivo_salvar(ARQUIVO, d) != 0) {
                fprintf(stderr, "cofre: falha ao salvar\n");
                status = ERRO_ARQUIVO;
            } else {
                printf("%s\n", cmd.chave);
            }
        }
    } else if (cmd.op == OP_GET) {
        if (existente == NULL) {
            fprintf(stderr, "cofre: chave inexistente\n");
            status = ERRO_CHAVE;
        } else if (existente->safe) {
            fprintf(stderr, "cofre: entrada segura nao implementada na etapa 2\n");
            status = ERRO_SENHA;
        } else {
            printf("%s\n", existente->valor ? existente->valor : "");
        }
    } else if (cmd.op == OP_SET) {
        if (existente == NULL) {
            fprintf(stderr, "cofre: chave inexistente\n");
            status = ERRO_CHAVE;
        } else if (existente->safe) {
            fprintf(stderr, "cofre: entrada segura nao implementada na etapa 2\n");
            status = ERRO_SENHA;
        } else {
            Entrada atualizada = {
                .safe = 0,
                .valor = (char *)cmd.valor,
                .sal = NULL,
                .nonce = NULL
            };
            if (dict_inserir(d, cmd.chave, &atualizada) < 0) {
                fprintf(stderr, "cofre: falha ao atualizar\n");
                status = ERRO_ARQUIVO;
            } else if (arquivo_salvar(ARQUIVO, d) != 0) {
                fprintf(stderr, "cofre: falha ao salvar\n");
                status = ERRO_ARQUIVO;
            } else {
                printf("%s\n", cmd.chave);
            }
        }
    } else if (cmd.op == OP_REMOVE) {
        if (existente == NULL) {
            fprintf(stderr, "cofre: chave inexistente\n");
            status = ERRO_CHAVE;
        } else if (existente->safe) {
            fprintf(stderr, "cofre: entrada segura nao implementada na etapa 2\n");
            status = ERRO_SENHA;
        } else {
            if (!dict_remover(d, cmd.chave)) {
                fprintf(stderr, "cofre: falha ao remover\n");
                status = ERRO_ARQUIVO;
            } else if (arquivo_salvar(ARQUIVO, d) != 0) {
                fprintf(stderr, "cofre: falha ao salvar\n");
                status = ERRO_ARQUIVO;
            } else {
                printf("%s\n", cmd.chave);
            }
        }
    }

    dict_destruir(d);
    return status;
}