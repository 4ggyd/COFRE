# Relatório do Trabalho Final: O Cofre em `safe.json`
**Disciplina:** IMD0029 — Estruturas de Dados Básicas I (2026.2)  
**Docente:** Prof. Alexandre Varella  
**Grupo:** Amanda Gabrielly Duarte Silva - 20240045757, Ana Clara Lima Da Silva - 20250029597, Igor Gabriel Da Silva Farache - 20240001396.

---

## 1. Etapa 1 - O TAD Dicionário 

### 1.1. Função de Hash Escolhida e Justificativa
Para a implementação do TAD Dicionário (`dict.c`), adotamos uma abordagem em duas etapas, conforme fundamentado na teoria da disciplina:

1. **Pré-hashing de Strings:** Utilizamos o algoritmo **djb2** (proposto por Dan Bernstein). A função inicializa o acumulador com o valor `5381` e, para cada byte $c$ da chave textual, atualiza o hash por meio da expressão:

   $$\text{hash} = ((\text{hash} \ll 5) + \text{hash}) + c \quad (\text{equivalente a } \text{hash} \times 33 + c)$$

   * **Justificativa:** Nomes de serviços e identificadores no cofre (ex.: `"github"`, `"banco"`, `"email"`) são cadeias de caracteres curtas em ASCII. O djb2 oferece uma dispersão rápida com excelente efeito avalanche, distribuindo uniformemente os bits da chave ao longo de um inteiro de 64 bits (`size_t`).

2. **Redução ao Balde (Método da Divisão):** O índice físico do balde é obtido calculando o resto da divisão inteira pelo número atual de baldes:

   $$\text{índice} = \text{hash}_{\text{djb2}}(\text{chave}) \pmod m$$

   Embora o método da divisão com capacidades que são potências de 2 possa ser vulnerável a padrões de bits inferiores em funções fracas, as constantes $5381$ e $33$ do djb2 introduzem dispersão suficiente para manter as colisões baixas mesmo durante as sucessivas duplicações da tabela.

---

### 1.2. Tratamento de Colisões e Redimensionamento Dinâmico
* **Estratégia de Colisão:** Optamos por **Encadeamento Separado (*Separate Chaining*)**, onde cada balde do vetor principal armazena o ponteiro para a cabeça de uma lista simplesmente encadeada de nós (`struct No`).
  * **Vantagens sobre Endereçamento Aberto:** A sondagem linear exige a marcação de células com *lápides* (`ESTADO_LAPIDE`) durante a remoção para evitar interromper trilhas de busca de chaves colidentes posteriores. Como o cofre e os testes realizam remoções e inserções sucessivas (incluindo o teste de remover metade das chaves e buscar todas em seguida), o encadeamento separado permite a liberação imediata e atômica da memória com `free`, sem risco de aglomerações primárias/secundárias ou acúmulo de lápides artificiais. Essa escolha facilita a validação rigorosa de vazamentos e acessos inválidos via AddressSanitizer (`SAN=1`).
* **Fator de Carga Limite ($\alpha$):** Fixamos o limite para crescimento em $\alpha = n / m \ge 1.0$.
  * No encadeamento, $\alpha$ representa a média teórica de nós por balde. Manter $\alpha \le 1.0$ assegura que a vasta maioria dos baldes contenha zero ou apenas um nó, mantendo o custo de busca no caso médio próximo de $\mathcal{O}(1)$.
* **Política de Crescimento:** Ao atingir $\alpha \ge 1.0$ durante a inserção de uma nova chave, a tabela dobra a quantidade de baldes ($m_{\text{novo}} = 2m$), aloca um novo vetor zerado e reespalha (*rehash*) todos os nós existentes recalculando `hash_djb2(chave) % novo_m`. A tabela não encolhe após remoções no projeto atual, priorizando estabilidade e simplicidade de gerência de memória.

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

Abaixo apresentamos a análise assintótica de tempo (caso médio/esperado e pior caso) e espaço para cada função da interface pública:

| Função | Caso Esperado | Pior Caso | Memória Auxiliar | Justificativa / Comportamento |
| :--- | :---: | :---: | :---: | :--- |
| `dict_criar(cap)` | $\mathcal{O}(m)$ | $\mathcal{O}(m)$ | $\mathcal{O}(m)$ | Aloca o vetor de baldes com `calloc`. |
| `dict_destruir(d)` | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(1)$ | Percorre todos os $m$ baldes liberando nós e strings copiadas. |
| `dict_tamanho(d)` | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | Leitura direta do campo `d->n`. |
| `dict_carga(d)` | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | Divisão aritmética `d->n / d->m`. |
| `dict_inserir(d, k, e)` | $\mathcal{O}(1)$ amort. | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ esperado na lista do balde. Pontualmente $\mathcal{O}(n)$ quando dobra a tabela. |
| `dict_buscar(d, k)` | $\mathcal{O}(1 + \alpha)$ | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | Varre a lista do balde correspondente; pior caso ocorre se todas as chaves colidirem. |
| `dict_remover(d, k)` | $\mathcal{O}(1 + \alpha)$ | $\mathcal{O}(n)$ | $\mathcal{O}(1)$ | Busca na lista, religa ponteiros e desaloca strings e nó. |
| `dict_percorrer(d, ...)` | $\mathcal{O}(n + m)$ | $\mathcal{O}(n + m)$ | $\mathcal{O}(1)$ | Visita cada par chamando a função de *callback*. |

---

=======
## 2. Etapa 2 — Persistência (`safe.json`) e Operações Comuns

### 2.1. Estrutura e Persistência Atómica (`arquivo.c`)
- **Serialização JSON:** O estado do cofre é armazenado no ficheiro `safe.json`, estruturado com os metadados de versão/KDF e o objeto `entradas`, onde cada chave mapeia para um registo contendo a flag booleana `safe` e a string `valor`.
- **Gravação atómica (`.tmp` + `rename`):** Para evitar a perda ou corrupção de dados caso ocorra uma falha de energia, erro de escrita ou interrupção do processo a meio da gravação, os dados serializados são primeiro escritos num ficheiro temporário (`safe.json.tmp`). Apenas após a confirmação da escrita (`fflush` e `fclose` sem erros) é executada a chamada atómica `rename()`, substituindo o `safe.json` anterior de forma íntegra.
- **Gestão de ficheiro inexistente e memória:** Se `safe.json` ainda não existir no disco durante comandos de consulta (`--get`) ou remoção (`--remove`), a leitura trata a ausência de forma segura sem criar ficheiros vazios nem provocar falhas de memória. Toda a memória alocada durante o *parsing* e serialização é libertada antes do encerramento do programa.

---

### 2.2. Operações CRUD de Entradas Comuns (`cofre.c`)
- **Integração com a tabela hash (`Dict`):** Ao iniciar a execução, os registos lidos de `safe.json` são carregados para a tabela hash desenvolvida na Etapa 1 (`dict.c`), permitindo operações de procura, inserção e remoção em tempo médio $O(1)$.
- **Comandos implementados:**
  - `--add <chave> <valor>`: Insere uma nova entrada comum (`safe: false`) na tabela hash e persiste o estado atualizado no disco. Caso a chave já exista, a operação é recusada sem sobrescrever o dado original.
  - `--get <chave>`: Procura a chave na tabela hash e imprime o respetivo valor no `stdout` quando se trata de uma entrada comum (`safe: false`). Caso a entrada seja protegida (`safe: true`), retorna o código de erro correspondente à necessidade de palavra-passe (preparado para a Etapa 3).
  - `--set <chave> <valor>`: Atualiza o valor de uma chave comum já existente e grava o novo estado em `safe.json`.
  - `--remove <chave>`: Remove a chave da tabela hash, liberta os recursos associados e atualiza o ficheiro `safe.json`.
- **Padronização dos códigos de saída:** Foram implementados os códigos de retorno exigidos pela interface de linha de comandos (`0` para sucesso, `1` para chave inexistente, `2` para chave já existente, `3` para entrada protegida sem autenticação e `4` para argumentos inválidos ou erros de E/S).

---

### 2.3. Testes e Validação
- O código foi compilado com as flags de verificação rigorosa e sanitizadores (`make etapa2 SAN=1`), garantindo a ausência de fugas de memória (*memory leaks*) e acessos inválidos.
- Foram executados testes manuais isolados cobrindo todo o ciclo de vida das entradas comuns (criação inicial do `safe.json`, inserção, consulta, atualização, remoção e tratamento de erros e códigos de saída).
>>>>>>> 4b40819801779d2a2d15e2d7f33fc31e9022fb5c

=======

## 3. Etapa 3 - Entradas seguras (senha, Argon2id e XChaCha20-Poly1305)
 
### Decisões da etapa
 
| Ponto | Escolha | Motivo |
|---|---|---|
| Derivação da chave | Argon2id, 19456 blocos de 1 KiB, 2 passadas, 1 faixa, saída de 32 bytes | Parâmetros do enunciado. Exigem 19 MiB por tentativa, o que encarece testar muitas senhas em paralelo. |
| Cifra | XChaCha20-Poly1305 (`crypto_aead_lock`), tag de 16 bytes | Autentica além de cifrar: senha errada e arquivo mexido falham do mesmo jeito. O nonce de 24 bytes pode ser sorteado sem risco prático de repetição. |
| Dado associado | O nome da chave do cofre | Entra na tag sem ser cifrado. Renomear a entrada no arquivo (`banco` para `banca`) faz a decifragem falhar. |
| Formato | `valor` = cifrado seguido da tag, em hexadecimal minúsculo; sal de 32 dígitos, nonce de 48 | Formato do enunciado: o `valor` tem 2 × (tamanho do texto + 16) dígitos. |
| Sal e nonce | Novos a cada cifragem, inclusive no `--set` | Mesma senha em duas entradas, ou na mesma entrada trocada, dá chaves e cifrados diferentes. |
| Senha | Lida da entrada padrão, sem eco no terminal, nunca em `argv` | `argv` aparece em `ps` e no histórico do shell. |
| Falhas | Tag não confere: código 3, nada na saída padrão, nada gravado. Campos mal formados (hex inválido, tamanhos errados): código 4 | O enunciado reserva o 4 para arquivo fora do formato. |

---
 
### 3.1 Custo das operações com entradas seguras
 
Notação: `n` entradas no cofre, `F` bytes do arquivo (cresce com `n`), `v`
bytes do valor e `A` o custo de uma derivação Argon2id, que é Θ(m · t) com
m = 19456 blocos e t = 2 passadas (da ordem de 38 912 blocos de 1 KiB
processados). `A` não
depende de `n` nem de `v`: é uma constante, mas grande.
 
| Função | Custo | Medido (Makefile, sem `-O`) | Medido (`-O2`) |
|---|---|---|---|
| `segredo_ler_senha` | O(L), L ≤ 255 | desprezível | desprezível |
| `segredo_entrada_valida` | O(v) | desprezível | desprezível |
| `segredo_cifrar` | A + O(v) | 202 ms | 28 ms |
| `segredo_decifrar` | A + O(v), com a senha certa ou errada | 205 ms (errada: 244 ms) | 36 ms (errada: 30 ms) |
 
A parte que depende de `v` é pequena: cifrar 1 MB custou cerca de 60 ms a mais
do que 25 bytes (sem `-O`). Uma senha errada custa a mesma derivação de uma
certa, porque a tag só é conferida depois dela.
 
Operações do `cofre`, supondo busca e inserção em O(1) esperado na tabela do
grupo (carregar e gravar o arquivo inteiro contam):
 
| Operação | Custo | Medido (processo inteiro) |
|---|---|---|
| `--get` comum | O(F) | 1 ms |
| `--get` seguro | O(F) + A + O(v) | 223 ms |
| `--get` seguro, senha errada | O(F) + A, nada gravado | 218 ms |
| `--add` comum, `--set` comum | O(F) | 3 ms (`--set`) |
| `--add --safe` | O(F) + A + O(v) | 218 ms |
| `--add` (também `--safe`) de chave que já existe | O(F), sem pedir senha | 3 ms |
| `--set` seguro | O(F) + **2A** + O(v) | 483 ms |
| `--remove` seguro | O(F) + A | 260 ms |
 
O `--set` seguro paga duas derivações. A primeira decifra o valor antigo e
confere a senha. A segunda cifra o valor novo com um sal novo, que dá uma chave
nova. Não há como reaproveitar a primeira, porque o enunciado exige sal novo a
cada cifragem. Com o arquivo pequeno, o tempo percebido é quase só o Argon2.
 
Como medimos: média de 20 chamadas de `segredo_cifrar` e `segredo_decifrar` num
programa de teste, e média de 5 execuções do `cofre` por operação, num arquivo de
2 entradas. Tudo num contêiner Linux com 2 núcleos; os números variam de
máquina para máquina, e o `Makefile` não usa `-O`, o que explica a diferença
de 6 a 7 vezes para `-O2`. Pico de memória de uma cifragem: 20 712 KiB
contra 1 908 KiB antes, ou seja, +18,4 MiB, que é a área de 19 MiB do Argon2.
 
### 3.2 De onde vêm os bytes aleatórios e como a senha é protegida
 
**Bytes aleatórios.** O sal (16 bytes) e o nonce (24 bytes) vêm de
`getrandom(2)`, o gerador criptográfico do kernel. O código repete a chamada
se ela devolver menos bytes que o pedido e trata qualquer erro como falha:
`segredo_cifrar` devolve -1 e não altera a entrada, em vez de seguir com sal
ou nonce zerado. Não usamos `rand()`: com `srand(time(NULL))` o sal e o nonce
seriam previsíveis por quem soubesse a hora da gravação. Há uma proteção em
dobro: a chave depende do sal, então mesmo uma repetição improvável de nonce
não repetiria o par (chave, nonce) do XChaCha20.
 
**A senha na memória.**
 
- Ela é lida de `stdin` para um buffer de `SEGREDO_MAX_SENHA` (256) bytes em
  `main`, com o eco desligado por `termios` quando `stdin` é o terminal.
- Nunca vai para o arquivo, para a tela, para `argv` ou para uma mensagem de
  erro, e não é guardada entre execuções.
- Passam por `crypto_wipe` antes de sair do escopo: o buffer da senha, a chave
  derivada de 32 bytes, a área de trabalho de 19 MiB do Argon2 (ela contém
  dados misturados com a senha) e o texto decifrado depois de impresso. Usamos
  `crypto_wipe` e não `memset` porque o Monocypher escreve por um ponteiro
  `volatile`, e o compilador não pode descartar a escrita como "código morto".
 
**Limites que não resolvemos.**
 
- O buffer interno do `stdio` para `stdin` pode guardar uma cópia da linha
  digitada até o fim do processo; o nosso `crypto_wipe` não alcança essa cópia.
- A memória pode ir para o disco (swap) ou para um arquivo de núcleo: não usamos
  `mlock`.
- No `--add --safe`, o valor secreto é passado como argumento, como o enunciado
  define, e fica visível em `ps` e no histórico do shell. A senha, não.
- Senhas com mais de 255 bytes são truncadas, sempre do mesmo jeito.
 
### 3.3 O que o `safe.json` revela a quem o abre sem a senha
 
Ficam à mostra:
 
- **Os nomes de todas as chaves**, seguras ou não. Eles indicam em que serviços
  a pessoa tem conta.
- **Quais entradas são seguras** (o campo `safe`).
- **O tamanho exato de cada segredo.** Com `d` dígitos em `valor`, o texto tem
  `d / 2 - 16` bytes. No exemplo do enunciado, `chave1` tem 46 dígitos, logo
  7 bytes, e `segredo` tem 7 letras.
- **O número de entradas.**
- O sal e o nonce, que são públicos por natureza e não ajudam um atacante.
 
O conteúdo dos segredos não aparece, e o que protege contra descobri-lo é a
senha escolhida. Um atacante com o arquivo testa senhas offline, sem limite
de tentativas, e cada tentativa custa um Argon2 (cerca de 30 ms com `-O2`, em um
núcleo). Uma lista de 1 milhão de senhas comuns leva cerca de 8 horas num núcleo
(1 000 000 × 28 ms); uma senha aleatória de 12 caracteres é inviável. Quem usa
a senha `abc` do exemplo não ganha quase nada do Argon2.
 
**Isso é aceitável?** Para um cofre pessoal num disco protegido, sim: os nomes
e os tamanhos são pouco sensíveis, e é o preço de ter entradas comuns e seguras
no mesmo arquivo e de procurar uma chave sem pedir senha. Não seria aceitável se
a lista de serviços fosse sensível ou se o arquivo ficasse num lugar não
confiável, como um armazenamento na nuvem.
 
**O que mudaria para esconder:**
 
- **O tamanho:** completar o texto até um múltiplo fixo (por exemplo 64 bytes)
  antes de cifrar, gravando o tamanho verdadeiro dentro do cifrado. O arquivo
  cresce e o atacante só vê a faixa de tamanho.
- **Os nomes, o número de entradas e o campo `safe`:** cifrar o arquivo inteiro
  como um bloco só, com uma senha mestra. Custa a senha por entrada e o acesso
  às entradas comuns sem senha: toda operação passaria a pagar um Argon2.
- **O número de entradas, em parte:** acrescentar entradas falsas.
 
Nenhuma dessas mudanças cabe no formato fixo do enunciado e dos testes
(`safe`, `sal`, `nonce`, `valor` por entrada), por isso apenas documentamos o
que vaza.
 
### 3.4 Quem conduziu a etapa
 
Ana conduziu a etapa 3: `segredo.c`, `segredo.h` e o tratamento de entradas
seguras em `cofre.c`.
 
### Verificação
 
`segredo.c` foi testado isolado, sem o resto do programa, com
`-fsanitize=address,undefined` e sem avisos em `-Wall -Wextra -std=c11` (e em
`-O2`). São 45 verificações: o exemplo do enunciado (`chave1` abre com a senha
`abc` e dá `segredo`; `abd` é recusada), a ida e volta, sal, nonce e cifrado
diferentes a cada cifragem, valor vazio, valor de 5000 bytes, nome de chave
alterado, cada campo adulterado (valor, tag, sal, nonce), hex em maiúsculas, de
tamanho ímpar, menor que a tag ou com caractere fora de `0-9a-f`, e a leitura
da senha com espaços, sem quebra de linha final, vazia, no fim da entrada e com
buffer pequeno.