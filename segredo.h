/* segredo.h: senha e cifra das entradas seguras (etapa 3).
 * Sugestão de interface: o grupo pode mudar este arquivo. */
#ifndef SEGREDO_H
#define SEGREDO_H

#include <stddef.h>
#include "dict.h"

#define SEGREDO_MAX_SENHA 256

/* Escreve "senha: " em stderr e lê uma linha de stdin, sem eco quando
   stdin é o terminal. 0 se leu, -1 se não havia o que ler. */
int segredo_ler_senha(char *senha, size_t tam);

/* Cifra claro com uma chave derivada da senha (Argon2id, sal novo) e
   XChaCha20-Poly1305 (nonce novo), com a chave do cofre como dado
   associado. Preenche e com safe = 1 e sal, nonce e valor em hex,
   alocados com malloc (quem chama libera). 0 ok, -1 erro.
   Em caso de erro, e não é alterada. */
int segredo_cifrar(const char *senha, const char *chave,
                   const char *claro, Entrada *e);

/* 1 se e é uma entrada segura bem formada: safe, sal com 32 dígitos
   hex, nonce com 48 e valor com pelo menos 32 (a tag), tudo em
   minúsculas e com número par de dígitos. 0 se não. Não pede senha:
   serve para o main separar "arquivo fora do formato" (código 4) de
   "senha errada ou entrada adulterada" (código 3). */
int segredo_entrada_valida(const Entrada *e);

/* Decifra a entrada segura e. Devolve o texto em claro (malloc,
   terminado em '\0') ou NULL se a senha está errada, se algum campo
   foi mexido ou se o hex é inválido. Quem chama apaga o texto com
   crypto_wipe e libera com free. */
char *segredo_decifrar(const char *senha, const char *chave,
                       const Entrada *e);

#endif
