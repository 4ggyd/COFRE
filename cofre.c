#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arquivo.h"
#include "dict.h"
#include "segredo.h"
#include "monocypher.h"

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
            if (strcmp(argv[2], "--safe") == 0) return -1;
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

static void liberar_entrada_alocada(Entrada *e) {
    if (!e) return;
    free(e->valor);
    free(e->sal);
    free(e->nonce);
    e->valor = NULL;
    e->sal = NULL;
    e->nonce = NULL;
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
    char senha[SEGREDO_MAX_SENHA];
    memset(senha, 0, sizeof(senha));

    if (cmd.op == OP_ADD) {
        if (existente != NULL) {
            fprintf(stderr, "cofre: chave ja existe\n");
            status = ERRO_CHAVE;
        } else if (cmd.safe) {
            if (segredo_ler_senha(senha, sizeof(senha)) != 0 || senha[0] == '\0') {
                fprintf(stderr, "cofre: senha invalida\n");
                status = ERRO_SENHA;
            } else {
                Entrada nova = {0};
                if (segredo_cifrar(senha, cmd.chave, cmd.valor, &nova) != 0) {
                    fprintf(stderr, "cofre: falha ao cifrar\n");
                    status = ERRO_ARQUIVO;
                } else {
                    if (dict_inserir(d, cmd.chave, &nova) < 0) {
                        fprintf(stderr, "cofre: falha ao inserir\n");
                        status = ERRO_ARQUIVO;
                    } else if (arquivo_salvar(ARQUIVO, d) != 0) {
                        fprintf(stderr, "cofre: falha ao salvar\n");
                        status = ERRO_ARQUIVO;
                    } else {
                        printf("%s\n", cmd.chave);
                    }
                    liberar_entrada_alocada(&nova);
                }
            }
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
            if (segredo_ler_senha(senha, sizeof(senha)) != 0 || senha[0] == '\0') {
                fprintf(stderr, "cofre: senha invalida\n");
                status = ERRO_SENHA;
            } else {
                char *claro = segredo_decifrar(senha, cmd.chave, existente);
                if (!claro) {
                    fprintf(stderr, "cofre: senha incorreta ou dados corrompidos\n");
                    status = ERRO_SENHA;
                } else {
                    printf("%s\n", claro);
                    crypto_wipe(claro, strlen(claro));
                    free(claro);
                }
            }
        } else {
            printf("%s\n", existente->valor ? existente->valor : "");
        }
    } else if (cmd.op == OP_SET) {
        if (existente == NULL) {
            fprintf(stderr, "cofre: chave inexistente\n");
            status = ERRO_CHAVE;
        } else if (existente->safe) {
            if (segredo_ler_senha(senha, sizeof(senha)) != 0 || senha[0] == '\0') {
                fprintf(stderr, "cofre: senha invalida\n");
                status = ERRO_SENHA;
            } else {
                char *verificacao = segredo_decifrar(senha, cmd.chave, existente);
                if (!verificacao) {
                    fprintf(stderr, "cofre: senha incorreta\n");
                    status = ERRO_SENHA;
                } else {
                    crypto_wipe(verificacao, strlen(verificacao));
                    free(verificacao);

                    Entrada atualizada = {0};
                    if (segredo_cifrar(senha, cmd.chave, cmd.valor, &atualizada) != 0) {
                        fprintf(stderr, "cofre: falha ao cifrar\n");
                        status = ERRO_ARQUIVO;
                    } else {
                        if (dict_inserir(d, cmd.chave, &atualizada) < 0) {
                            fprintf(stderr, "cofre: falha ao atualizar\n");
                            status = ERRO_ARQUIVO;
                        } else if (arquivo_salvar(ARQUIVO, d) != 0) {
                            fprintf(stderr, "cofre: falha ao salvar\n");
                            status = ERRO_ARQUIVO;
                        } else {
                            printf("%s\n", cmd.chave);
                        }
                        liberar_entrada_alocada(&atualizada);
                    }
                }
            }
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
            if (segredo_ler_senha(senha, sizeof(senha)) != 0 || senha[0] == '\0') {
                fprintf(stderr, "cofre: senha invalida\n");
                status = ERRO_SENHA;
            } else {
                char *verificacao = segredo_decifrar(senha, cmd.chave, existente);
                if (!verificacao) {
                    fprintf(stderr, "cofre: senha incorreta\n");
                    status = ERRO_SENHA;
                } else {
                    crypto_wipe(verificacao, strlen(verificacao));
                    free(verificacao);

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

    crypto_wipe(senha, sizeof(senha));
    dict_destruir(d);
    return status;
}