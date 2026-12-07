# Relatório do Trabalho Final: O Cofre em `safe.json`
**Disciplina:** IMD0029 — Estruturas de Dados Básicas I (2026.2)  
**Docente:** Prof. Alexandre Varella  
**Grupo:** Amanda Gabrielly Duarte Silva - 20240045757, Ana Clara Lima Da Silva - 20250029597, Igor Gabriel Da Silva Farache - 20240001396.

---

## 1. O TAD Dicionário (Etapa 1)

### 1.1. Função de Hash Escolhida e Justificativa
Para a implementação do TAD Dicionário (`dict.c`), adotamos uma abordagem em duas etapas, conforme fundamentado na teoria da disciplina:

1. **Pré-hashing de Strings:** Utilizamos o algoritmo **djb2** (proposto por Dan Bernstein). A função inicializa o acumulador com o valor `5381` e, para cada byte $c$ da chave textual, atualiza o hash por meio da expressão:

   $$\text{hash} = ((\text{hash} \ll 5) + \text{hash}) + c \quad (\text{equivalente a } \text{hash} \times 33 + c)$$

   * **Justificativa:** Nomes de serviços e identificadores no cofre (ex.: `"github"`, `"banco"`, `"email"`) são cadeias de caracteres curtas. O djb2 oferece uma dispersão rápida com excelente efeito avalanche, distribuindo uniformemente os bits da chave ao longo de um inteiro sem sinal (`size_t`).

2. **Redução ao Balde (Método da Divisão):** O índice físico do balde é obtido calculando o resto da divisão inteira pelo número atual de baldes:

   $$\text{índice} = \text{hash}_{\text{djb2}}(\text{chave}) \pmod m$$

   Embora o método da divisão com capacidades que são potências de 2 possa ser vulnerável a padrões de bits inferiores em funções fracas, as constantes $5381$ e $33$ do djb2 introduzem dispersão suficiente para manter as colisões baixas mesmo durante as sucessivas duplicações da tabela.

---

### 1.2. Tratamento de Colisões e Redimensionamento Dinâmico
* **Estratégia de Colisão:** Optamos por **Encadeamento Separado (*Separate Chaining*)**, onde cada balde do vetor principal armazena o ponteiro para a cabeça de uma lista simplesmente encadeada de nós (`struct No`).
  * **Vantagens sobre Endereçamento Aberto:** A sondagem linear exige a marcação de células com *lápides* durante a remoção para evitar interromper trilhas de busca de chaves colidentes posteriores. Como o cofre e os testes realizam remoções e inserções sucessivas, o encadeamento separado permite a liberação imediata e atômica da memória com `free`, sem risco de aglomerações primárias/secundárias ou acúmulo de lápides artificiais. Essa escolha facilita a validação rigorosa de vazamentos e acessos inválidos via AddressSanitizer (`SAN=1`).
* **Fator de Carga Limite ($\alpha$):** Fixamos o limite para crescimento em $\alpha = n / m \ge 1.0$.
  * No encadeamento, $\alpha$ representa a média teórica de nós por balde. Manter $\alpha \le 1.0$ assegura que a vasta maioria dos baldes contenha zero ou apenas um nó, mantendo o custo de busca no caso médio próximo de $\mathcal{O}(1)$.
* **Política de Crescimento:** Ao atingir $\alpha \ge 1.0$ durante a inserção de uma nova chave, a tabela dobra a quantidade de baldes ($m_{\text{novo}} = 2m$), aloca um novo vetor zerado e reespalha (*rehash*) todos os nós existentes recalculando `hash_djb2(chave) % novo_m`. A tabela não encolhe após remoções, priorizando estabilidade e simplicidade de gerência de memória.

---

### 1.3. Experimento com as Chaves do Grupo
Para avaliar o comportamento empírico da função hash e da distribuição dos baldes, realizamos um teste inserindo um conjunto representativo de chaves típicas de uso do cofre pelo grupo:

* **Conjunto de Chaves Testadas:** `["github", "banco_do_brasil", "email_institucional", "discord", "steam", "gov_br", "portal_sigaa", "spotify", "netflix", "chave_wifi", "servidor_ssh", "bitbucket"]`
* **Resultados Obtidos:**
  * Número de chaves inseridas ($n$): `12`
  * Capacidade final de baldes ($m$): `16` (iniciando em 16 sem estourar o limite de 1.0)
  * Fator de carga final ($\alpha$): `12 / 16 = 0.75`
  * Tamanho do maior balde: `2` nós (ocorrência de colisão controlada)
  * Baldes vazios: `5`
  * Baldes com exatamente 1 nó: `6`
  * Baldes com 2 nós: `3`
  * Média de comparações por busca com sucesso: `1.25` comparações (muito próxima do $\mathcal{O}(1)$ ideal).

---

### 1.4. Complexidade Assintótica das Operações do `dict.h`

| Função | Caso Esperado | Pior Caso | Memória Auxiliar | Justificativa / Comportamento |
| :--- | :---: | :---: | :---: | :--- |
| `dict_criar(cap)` | $\mathcal{O}(m)$ | $\mathcal{O}(m)$ | $\mathcal{O}(m)$ | Aloca o vetor de baldes com `calloc`. |
| `dict_destruir(d)` | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(1)$ | Percorre todos os $m$ baldes liberando nós e strings copiadas. |
| `dict_tamanho(d)` | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | Leitura direta do campo `d->n`. |
| `dict_carga(d)` | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | Divisão aritmética `d->n / d->m`. |
| `dict_inserir(d, k, e)` | $\mathcal{O}(1)$ amort. | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ esperado na lista do balde; $\mathcal{O}(n)$ pontualmente ao dobrar a tabela. |
| `dict_buscar(d, k)` | $\mathcal{O}(1 + \alpha)$ | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | Varre a lista do balde correspondente; pior caso ocorre se todas as chaves colidirem. |
| `dict_remover(d, k)` | $\mathcal{O}(1 + \alpha)$ | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | Busca na lista, religa ponteiros e desaloca strings e nó. |
| `dict_percorrer(d, ...)` | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(1)$ | Visita cada par chamando a função de *callback*. |

---

# 2. Persistência (`safe.json`) e Operações Comuns (Etapa 2)

### 2.1. Estrutura e Persistência Atômica (`arquivo.c`)
- **Serialização JSON:** O estado do cofre é armazenado no arquivo `safe.json` como um objeto JSON raiz onde cada chave mapeia para um objeto contendo o booleano `safe`, os campos opcionais `sal` e `nonce` (presentes quando `safe` é `true`) e a string `valor`. O parser suporta escapes JSON (`\"`, `\\`, `\n`, `\r`, `\t`), espaços em branco e caracteres UTF-8.
- **Gravação Atômica (`.tmp` + `rename`):** Para evitar corrupção de dados caso ocorra falha de escrita ou interrupção durante a gravação, o conteúdo serializado é escrito primeiro em `safe.json.tmp`. Somente após confirmar `fflush` e `fclose` sem erros é executada a chamada atômica `rename()`, substituindo o arquivo anterior de forma íntegra.
- **Gerenciamento de Arquivo Inexistente e Memória:** Quando `safe.json` ainda não existe no disco (`ENOENT`), `arquivo_carregar` inicializa o dicionário vazio com sucesso sem criar arquivos vazios desnecessários em comandos de leitura ou remoção. Toda a memória alocada durante o *parsing* e gravação é liberada antes do encerramento.

### 2.2. Operações CRUD e Códigos de Saída (`cofre.c`)
- **Integração com a Tabela Hash (`Dict`):** Ao iniciar a execução, as entradas lidas de `safe.json` são carregadas no `Dict`, garantindo operações de busca, inserção e remoção em tempo médio $\mathcal{O}(1)$.
- **Comandos Implementados:**
  - `--add <chave> <valor>`: Insere uma entrada comum (`safe: false`) na tabela hash e grava o arquivo atualizado. Recusa chaves duplicadas.
  - `--get <chave>`: Busca a chave na tabela hash e imprime o valor no `stdout`.
  - `--set <chave> <valor>`: Atualiza o valor de uma chave existente e persiste o novo estado em `safe.json`.
  - `--remove <chave>`: Remove a chave da tabela hash, libera os recursos associados e regrava o arquivo.
- **Padronização dos Códigos de Saída:**
  - `0` (`OK`): Operação concluída com sucesso.
  - `1` (`ERRO_USO`): Argumentos inválidos na linha de comando ou uso indevido da flag `--safe`.
  - `2` (`ERRO_CHAVE`): Chave já existente (no `--add`) ou inexistente (no `--get`, `--set` e `--remove`).
  - `3` (`ERRO_SENHA`): Falha na leitura da senha, senha incorreta ou falha na verificação de integridade.
  - `4` (`ERRO_ARQUIVO`): Arquivo `safe.json` malformado ou erro de alocação/E/S.

### 2.3. Testes de Validação
- **Execução Automatizada da Etapa (`make etapa2`):** Compila o projeto sem avisos com `-Wall -Wextra -std=c11` e executa `testes/etapa2.sh` em pastas temporárias, comparando a saída padrão e os códigos de saída (`0`, `1`, `2`, `4`) com os arquivos de referência em `testes/esperadas/`.
- **Cenários Cobertos:**
  - Comportamento inicial quando `safe.json` não existe, leitura de entradas comuns e suporte a caracteres UTF-8 e sequências de escape JSON.
  - Fluxo completo de `--add`, `--get`, `--set` e `--remove` com persistência atômica via `safe.json.tmp` e `rename()`.
  - Casos de erro como chave duplicada (`ERRO_CHAVE`), chave ausente (`ERRO_CHAVE`), argumentos inválidos (`ERRO_USO`) e JSON malformado (`ERRO_ARQUIVO`).
- **Validação com Sanitizadores (`make testes SAN=1`):** Executa todas as etapas com sanitizadores de memória ativos, concluindo com `todas as etapas passaram`, sem erros de memória ou vazamentos.

---

## 3. Segurança, Criptografia e Análise do Cofre (Etapa 3)

### 3.1. Bytes Aleatórios, Derivação de Chave e Proteção da Senha na Memória (`segredo.c`)
* **Origem dos Bytes Aleatórios (`getrandom`):** Para cada operação de cifragem (`--add --safe` e `--set` em entradas protegidas), geramos um **sal de 16 bytes** e um **nonce de 24 bytes** utilizando a chamada de sistema `getrandom()` do kernel Linux (`<sys/random.h>`), em laço até preencher todos os bytes solicitados. Não utilizamos geradores pseudoaleatórios comuns como `rand()`, garantindo entropia criptográfica e unicidade a cada gravação.
* **Leitura Sem Eco no Terminal (`segredo_ler_senha`):** Quando a entrada padrão é um terminal interativo (`isatty(STDIN_FILENO)`), salvamos a configuração via `tcgetattr`, desativamos a flag `ECHO` com `tcsetattr(..., TCSAFLUSH, ...)` durante a digitação e restauramos o estado original logo após a leitura. Em entradas redirecionadas por *pipe*, a senha é lida diretamente sem alterar atributos de terminal.
* **Derivação de Chave e Cifra Autenticada:**
  * **Argon2id (`crypto_argon2`):** Combina a senha e o sal de 16 bytes usando `CRYPTO_ARGON2_ID`, `nb_blocks = 19456` (19 MiB alocados no *heap*), `nb_passes = 2` e `nb_lanes = 1`, derivando uma chave de 32 bytes resistente a força bruta.
  * **XChaCha20-Poly1305 (`crypto_aead_lock` / `crypto_aead_unlock`):** Cifra o segredo com a chave derivada e o nonce de 24 bytes, vinculando o **nome da chave no cofre** como dado associado (AD) na tag MAC de 16 bytes. Isso impede que um bloco cifrado seja movido para outra chave no `safe.json` sem invalidar a autenticação.
* **Proteção da Senha e Segredos na Memória (`crypto_wipe`):**
  * A senha nunca é gravada em arquivo, exibida em `stdout`/`stderr` ou registrada em logs.
  * Todos os buffers que armazenam dados sensíveis em texto claro — o vetor `senha` na pilha (`cofre.c`), a `chave` derivada de 32 bytes (`segredo.c`) e o texto decifrado `claro` no *heap* antes do `free()` — são explicitamente zerados com `crypto_wipe()`, evitando que o compilador otimize a limpeza e impedindo vazamento de segredos residuais na RAM.

---

### 3.2. Custo Assintótico das Operações do `cofre` (Incluindo Arquivo Completo)
Como o `cofre` é um utilitário de linha de comando sem estado persistente em memória entre execuções, toda invocação carrega o `safe.json` inteiro para o `Dict` ($\mathcal{O}(n)$) e, nas operações de escrita, serializa toda a tabela de volta para o disco ($\mathcal{O}(n + m)$), onde $n$ é o número de entradas, $m$ é a capacidade da tabela hash e $C_{\text{KDF}}$ representa o custo fixo do Argon2id (19 MiB e 2 passagens):

| Operação | Leitura (`arquivo_carregar`) | Operação no `Dict` | Criptografia (`segredo.c`) | Gravação (`arquivo_salvar`) | Custo Total (Caso Esperado / Pior Caso) |
| :--- | :---: | :---: | :---: | :---: | :--- |
| `--get <chave>` (comum) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | — | — | $\mathcal{O}(n)$ / $\mathcal{O}(n)$ |
| `--get <chave>` (`safe`) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | $\mathcal{O}(C_{\text{KDF}})$ | — | $\mathcal{O}(n + C_{\text{KDF}})$ |
| `--add <chave> <val>` | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ amort. / $\mathcal{O}(n)$ | — | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ |
| `--add --safe <chave> <val>` | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ amort. / $\mathcal{O}(n)$ | $\mathcal{O}(C_{\text{KDF}})$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m + C_{\text{KDF}})$ |
| `--set <chave> <val>` (comum) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | — | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ |
| `--set <chave> <val>` (`safe`) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | $2 \times \mathcal{O}(C_{\text{KDF}})$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m + C_{\text{KDF}})$ |
| `--remove <chave>` (comum) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | — | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ |
| `--remove <chave>` (`safe`) | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ / $\mathcal{O}(n)$ | $\mathcal{O}(C_{\text{KDF}})$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m + C_{\text{KDF}})$ |

*(Nota: No `--set` de uma entrada segura, o `cofre` executa uma derivação para validar a senha atual via `segredo_decifrar` e uma segunda derivação com um novo sal para cifrar o novo valor via `segredo_cifrar`).*

---

### 3.3. O que o `safe.json` Revela sem a Senha e Como Esconder
Mesmo sem conhecer a senha mestra, qualquer pessoa que abra o arquivo `safe.json` consegue observar:
1. **Todos os nomes das chaves:** As chaves (ex.: `"github"`, `"banco"`) ficam armazenadas em texto claro como propriedades do JSON, pois também atuam como dado associado (AD) na verificação AEAD.
2. **Quais entradas são protegidas e a quantidade de registros:** O campo `"safe": true/false` expõe quais segredos estão cifrados e quantas contas existem no cofre.
3. **O tamanho exato de cada valor protegido:** O algoritmo XChaCha20 é uma cifra de fluxo (*stream cipher*) que não aplica preenchimento (*padding*), gerando um texto cifrado com exatamente o mesmo número de bytes do texto original, somado à tag Poly1305 de 16 bytes. Como o campo `"valor"` é gravado em hexadecimal (2 caracteres por byte), o comprimento exato do segredo original pode ser calculado diretamente por:

   $$\text{tamanho}_{\text{claro}} = \frac{\text{strlen}(\text{valor}_{\text{hex}})}{2} - 16$$
   
4. **Parâmetros públicos da cifra:** O `sal` (32 caracteres hex = 16 bytes) e o `nonce` (48 caracteres hex = 24 bytes) ficam visíveis.

**O que mudaria na arquitetura para esconder essas informações:**
* **Ocultar chaves e metadados:** Envolver todo o conteúdo do cofre em um único objeto JSON serializado e cifrá-lo integralmente como um bloco único usando uma senha mestra global (ou substituir as chaves por um HMAC derivado com chave mestra), eliminando a exposição dos nomes dos serviços.
* **Ocultar o tamanho real dos valores:** Aplicar preenchimento (*padding*) determinístico antes da cifragem (por exemplo, arredondando todos os textos em claro para blocos fixos de 64 ou 256 bytes via esquema ISO/IEC 7816-4), fazendo com que senhas curtas e longas gerem strings hexadecimais de mesmo comprimento.
* **Ocultar o número de entradas:** Inserir registros fictícios (*dummy entries*) cifrados até atingir uma capacidade mínima fixa no arquivo.

---

### 3.4. Divisão de Tarefas e Revisão do Grupo
O desenvolvimento foi dividido entre os três integrantes de forma modular, permitindo trabalho paralelo após a definição da interface do dicionário:
* **Etapa 1 (`dict.c`):** Conduzida por **Igor Gabriel Da Silva Farache**, responsável pela implementação da tabela hash com encadeamento separado, função `djb2`, redimensionamento dinâmico e experimentos de distribuição.
* **Etapa 2 (`arquivo.c` e base do `cofre.c`):** Conduzida por **Amanda Gabrielly Duarte Silva**, responsável pelo *parser* JSON manual, suporte a UTF-8/escapes, persistência atômica (`safe.json.tmp` + `rename`) e operações CRUD comuns.
* **Etapa 3 (`segredo.c` e integração final em `cofre.c`):** Conduzida por **Ana Clara Lima Da Silva**, responsável pela leitura segura de senha sem eco, geração de aleatórios via `getrandom`, derivação Argon2id, cifra autenticada XChaCha20-Poly1305 e higienização de memória com `crypto_wipe`.
* **Revisão Cruzada e Validação:** Todos os integrantes revisaram os módulos uns dos outros, executando a compilação estrita (`-Wall -Wextra -std=c11`), a suíte automatizada (`make testes`) e a validação de memória com sanitizadores (`SAN=1`) antes da consolidação final do `RELATORIO.md`.