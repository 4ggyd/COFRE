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

### 1.3. Complexidade Assintótica das Operações do `dict.h`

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
