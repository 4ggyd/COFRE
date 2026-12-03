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

## Etapa 2 — Persistência (`safe.json`) e Operações Comuns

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