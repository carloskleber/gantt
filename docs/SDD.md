# GanttASAP — Software Design Document (SDD)

GanttASAP: "Gantt, As Simple As Possible". O executável continua se chamando `gantt.exe` e os arquivos, `.gantt`.

| Campo | Valor |
|---|---|
| Versão | 0.2 |
| Data | 2026-12-21 |
| Autor | Ck (requisitos), Claude (redação) |
| Estado | Vigente; descreve a v0.2 |

## 1. Introdução

### 1.1 Objetivo
Programa para Windows que monta cronogramas de projeto, calcula as datas pelo método do caminho crítico (CPM) e imprime gráficos de Gantt com qualidade de entrega a clientes. Substitui o Microsoft Project para quem não tem licença dele, no escopo de planejamento de tempo.

### 1.2 Escopo do MVP
Dentro:
- Edição das tarefas numa grade tipo planilha, com o gráfico de Gantt ao lado.
- Cálculo CPM com os quatro tipos de dependência e defasagem (lag/lead), caminho crítico e folga total.
- Tarefas-resumo (hierarquia), marcos, % concluído, linha de base.
- Arquivo nativo em texto (UTF-8), editável à mão.
- Impressão com visualização prévia. O PDF sai pela impressora "Microsoft Print to PDF" do Windows.

Fora do MVP (ver §10):
- Importar XML do MS Project (MSPDI) e designar responsáveis: entraram na versão 0.2. Exportar: versão 0.3.
- Custos, nivelamento de recursos, calendário de dias úteis, feriados.
- Arquivos `.mpp` binários (ver §9.5).
- Arquivos Excel/CSV (copiar e colar entrou na 0.3, RF-25), interface em inglês.

### 1.3 Definições
| Termo | Significado |
|---|---|
| CPM | Critical Path Method: passe para frente (datas mais cedo) e para trás (datas mais tarde). |
| ES, EF, LS, LF | Início/término mais cedo e mais tarde (Early/Late Start/Finish). |
| Folga total | LS − ES. Tarefa crítica quando folga ≤ 0. |
| TI, II, TT, IT | Término→Início, Início→Início, Término→Término, Início→Término (nomes do MS Project em português; em inglês FS, SS, FF, SF). |
| Lag | Defasagem em dias; negativa é antecipação (lead). |
| Datas corridas | Todo dia do calendário conta. Não há fins de semana nem feriados. |
| MSPDI | Microsoft Project Data Interchange, o formato XML do MS Project. |

## 2. Requisitos

### 2.1 Contexto de uso
- Usuário único, engenheiro, monta cronogramas e entrega a clientes em papel ou PDF.
- Projetos com centenas de tarefas (dimensionar para até 2.000 com folga).
- Windows 11, sem permissão de administrador garantida.

### 2.2 Requisitos funcionais

| ID | Requisito | Prioridade |
|---|---|---|
| RF-01 | Criar, abrir, salvar e "salvar como" projetos no formato nativo `.gantt` (§6). | MVP |
| RF-02 | Grade com colunas: Nº, Nome, Duração, Início, Término, Predecessoras, % concluído. Edição na célula (F2, Enter, digitação direta), navegação por teclado. | MVP |
| RF-03 | Inserir, excluir, mover para cima/baixo, recuar e avançar nível (Alt+Shift+→ / ←, como no MS Project). | MVP |
| RF-04 | Tarefa com duração 0 é marco (losango). Tarefa com filhas é resumo (datas calculadas das filhas, barra de resumo). | MVP |
| RF-05 | Dependências TI, II, TT, IT com lag em dias, digitadas como no MS Project: `3`, `3TI`, `5II+2d`, `7TT-1d`. Várias separadas por `;`. | MVP |
| RF-06 | Restrição opcional por tarefa: "não iniciar antes de" (data). Sem restrição, a tarefa começa o mais cedo possível. | MVP |
| RF-07 | Recalcular o cronograma a cada edição (CPM completo). Detectar ciclo de dependências e apontar as tarefas envolvidas. | MVP |
| RF-08 | Destacar o caminho crítico no gráfico (cor) e exibir a folga total numa coluna opcional. | MVP |
| RF-09 | % concluído por tarefa, desenhado como barra interna. % do resumo = média ponderada pela duração. | MVP |
| RF-10 | Linha de base: comando "Definir linha de base" copia início/término atuais. O gráfico mostra a barra da linha de base abaixo da atual. Colunas opcionais: Início LB, Término LB, Variação. | MVP |
| RF-11 | Data de status opcional, desenhada como linha vertical. | MVP |
| RF-12 | Escala de tempo com dois níveis automáticos (ano/mês, mês/semana, semana/dia) e zoom (Ctrl+roda). | MVP |
| RF-13 | Desfazer/refazer (Ctrl+Z / Ctrl+Y) de qualquer edição. | MVP |
| RF-14 | Imprimir com visualização prévia: orientação, papel (A4, A3, Carta), colunas da grade a imprimir, intervalo de datas, ajuste a N páginas de largura, cabeçalho (nome do projeto, cliente, data) e rodapé (página X de Y, legenda). | MVP |
| RF-15 | Avisar ao fechar com alterações não salvas. Arquivo recente reaberto pela linha de comando e por arrastar-soltar. | MVP |
| RF-16 | Importar XML do MS Project (MSPDI). | 0.2 |
| RF-17 | Exportar XML do MS Project (MSPDI). | 0.3 |
| RF-18 | Detectar alteração externa do arquivo `.gantt` e oferecer recarregar. | 0.3 |
| RF-19 | Logotipo do cliente/empresa no cabeçalho da impressão. | 0.3 |
| RF-20 | Calendário de dias úteis; custos e nivelamento de recursos. | Futuro |
| RF-21 | Designar responsáveis por tarefa como no MS Project: coluna "Nomes dos recursos" (`Ana;Pedro[50%]`), recurso novo criado ao digitar, lista de recursos do projeto, nomes ao lado das barras. | 0.2 |
| RF-22 | Dependências de e para tarefas-resumo. | 0.2 |
| RF-23 | Gerar o PDF pela linha de comando: `gantt.exe arquivo /pdf saida.pdf`. | 0.2 |
| RF-24 | Exportar para um único arquivo HTML autocontido, com rolagem e zoom como no programa (menu Arquivo e `gantt.exe arquivo /html saida.html`). | 0.3 |
| RF-25 | Copiar e colar tabelas do Excel na grade: uma coluna de nomes ou várias colunas, por posição ou pelo cabeçalho; copiar linhas para o Excel (§7.4). | 0.3 |
| RF-26 | Escolher a cor da barra de uma ou várias tarefas (menu Tarefa e barra de ferramentas), salva no arquivo e usada na tela, na impressão e no HTML. | 0.2.1 |
| RF-27 | Rodapé da impressão e do HTML com o crédito "Gerado no GanttASAP v… - endereço do repositório". | 0.2.1 |

### 2.3 Requisitos não funcionais

| ID | Requisito |
|---|---|
| RNF-01 | **Pegada total mínima**: o menor conjunto de arquivos possível (na prática, um único `.exe`; não é obrigatório ser monolítico), sem instalador, que roda num Windows 11 limpo. Proibido depender de .NET, Java, Visual C++ Redistributable, Qt, GTK, Electron, WebView2 ou qualquer DLL fora do sistema. |
| RNF-02 | Meta de tamanho: ≤ 300 KB; limite que quebra o build: 500 KB. |
| RNF-03 | Interface em português do Brasil. Datas no formato dd/mm/aaaa na tela, ISO 8601 em arquivo. |
| RNF-04 | Recalcular 2.000 tarefas em menos de 10 ms; abrir o programa em menos de 0,5 s. |
| RNF-05 | Nítido em telas de alta resolução (DPI por monitor). |
| RNF-06 | Arquivos sempre UTF-8, legíveis em diff (`git diff`) e editáveis à mão. |
| RNF-07 | Núcleo (modelo, CPM, arquivos) em C++ portátil, sem Win32, testável em qualquer sistema. |
| RNF-08 | Licença MIT. |

## 3. Decisões de arquitetura

| Decisão | Escolha | Alternativas descartadas e motivo |
|---|---|---|
| Linguagem | C++20 | Rust (binário um pouco maior, curva de aprendizado); C# / Java (runtime viola RNF-01); Free Pascal/Lazarus (exe de 2+ MB). |
| GUI | Win32 API puro + Common Controls v6 | Qt, wxWidgets (MB de DLLs ou exe grande); WebView2 (runtime). |
| Desenho e impressão | GDI | Direct2D (impressão exige caminho separado via XPS/Print API, mais código). Com GDI, o mesmo código desenha na tela e na impressora. |
| Compilador | MSVC (Visual Studio 2022 Build Tools, gratuito) | MinGW-w64: com `-static` o libstdc++ engorda o exe. Clang-cl é compatível e pode ser usado. |
| Runtime C | "Hybrid CRT": vcruntime estático + UCRT dinâmico (`ucrtbase.dll`, parte do Windows 10/11) | `/MD` puro exige o VC++ Redistributable; `/MT` puro embute a UCRT inteira (+~150 KB). |
| XML (v0.2) | Leitor próprio, só para frente, ~250 linhas (`core/xml`) | XmlLite (`xmllite.dll`) só existe no Windows e deixaria a importação fora dos testes portáteis (RNF-07); pugixml/tinyxml2 adicionariam tamanho. |
| Compressão do exe | Nenhuma | UPX gera falso positivo em antivírus, ruim para entregar a clientes. |
| Build | CMake | — |

Referências: [Universal CRT deployment](https://learn.microsoft.com/en-us/cpp/windows/universal-crt-deployment), [CRT library features](https://learn.microsoft.com/cpp/c-runtime-library/crt-library-features), [Hybrid CRT (gist de mmozeiko)](https://gist.github.com/mmozeiko/81e9c0253cc724638947a53b826888e9).

## 4. Arquitetura

```
gantt/
├─ CMakeLists.txt
├─ src/
│  ├─ core/            C++ portátil, sem <windows.h>
│  │  ├─ date.hpp/.cpp     dia como inteiro, conversão ISO e dd/mm/aaaa
│  │  ├─ model.hpp/.cpp    Project, Task, Link
│  │  ├─ schedule.hpp/.cpp CPM, detecção de ciclo, roll-up de resumos
│  │  ├─ predtext.hpp/.cpp parser/formatador de "5II+2d;7"
│  │  ├─ gantt_file.hpp/.cpp leitura/escrita do formato .gantt
│  │  ├─ history.hpp/.cpp  desfazer/refazer
│  │  ├─ resources.hpp/.cpp recursos e atribuições ("Ana;Pedro[50%]")
│  │  ├─ xml.hpp/.cpp      leitor de XML
│  │  ├─ mspdi.hpp/.cpp    importação do MSPDI
│  │  ├─ color.hpp/.cpp    cor das barras e tom da parte concluída
│  │  ├─ version.hpp       versão e crédito do rodapé
│  │  ├─ html.hpp/.cpp     exportação HTML
│  │  └─ clip.hpp/.cpp     copiar e colar tabelas (texto com tabulações)
│  ├─ win/             camada Win32
│  │  ├─ main.cpp          WinMain, laço de mensagens
│  │  ├─ main_window.*     menu, barra de ferramentas, divisor
│  │  ├─ grid_view.*       grade desenhada à mão + EDIT para edição
│  │  ├─ gantt_view.*      janela do gráfico (rola junto com a grade)
│  │  ├─ renderer.*        desenha grade e Gantt num HDC (tela ou impressora)
│  │  ├─ print.*           paginação, prévia, PrintDlgEx
│  │  └─ dialogs.*         propriedades do projeto, tarefa, recursos, configurar página
│  └─ res/             .rc, ícone, manifesto (Common Controls v6, DPI PerMonitorV2, UTF-8)
├─ tests/              testes do núcleo (doctest, só no build de teste)
└─ docs/SDD.md
```

Fluxo de dados: toda edição da interface vira um comando no núcleo → o núcleo guarda o estado anterior em `history` → aplica a mudança → roda `schedule()` → as janelas invalidam e redesenham. Não há estado duplicado na interface: grade e gráfico leem direto do `Project`.

## 5. Modelo de dados e cálculo

### 5.1 Datas
- Uma data é um `int32` = dias desde 1970-01-01 (`Day`). Conversão pelo algoritmo civil de Howard Hinnant ([chrono-Compatible Low-Level Date Algorithms](https://howardhinnant.github.io/date_algorithms.html)).
- Intervalo semiaberto: uma tarefa de duração `d` começa em `S` e tem término exclusivo `F = S + d`. A tela mostra o término como `F − 1` (último dia de trabalho), igual ao MS Project. Marco: `d = 0`, `F = S`, exibido em `S`.

### 5.2 Estruturas
```cpp
enum class LinkType : uint8_t { FS, SS, FF, SF };   // TI, II, TT, IT

struct Link { int32_t pred; LinkType type; int32_t lag; };  // pred = índice; lag em dias

struct Task {
    int32_t     uid;          // estável, nunca reaproveitado
    std::wstring name;
    int16_t     level;        // 0 = topo; resumo = tem filha logo abaixo com level+1
    int32_t     duration;     // dias; ignorado em resumo
    std::optional<Day> snet;  // "não iniciar antes de"
    std::vector<Link> preds;
    std::vector<Assignment> assigned;       // { recurso, unidades em % }
    uint8_t     pct;          // 0..100
    std::optional<Day> blStart, blFinish;   // linha de base
    std::wstring notes;
    std::optional<Rgb> color; // cor da barra; vazio = automática
    // calculados
    Day es, ef, ls, lf; int32_t totalFloat; bool critical, summary;
};

struct Project {
    std::wstring name, client;
    Day start; std::optional<Day> statusDate;
    std::vector<Resource> resources;  // nome; uid só em memória
    std::vector<Task> tasks;          // ordem de exibição = ordem da estrutura analítica
    PrintSettings print;
};
```

### 5.3 CPM com datas corridas
Ordem topológica pelo algoritmo de Kahn sobre as tarefas folha. Se sobrar nó, há ciclo: as tarefas restantes são marcadas e o cálculo para com erro.

Passe para frente, para cada sucessora `s` de duração `d_s` e predecessora `p`:

| Tipo | Restrição sobre `ES_s` |
|---|---|
| TI (FS) | `ES_s ≥ EF_p + lag` |
| II (SS) | `ES_s ≥ ES_p + lag` |
| TT (FF) | `ES_s ≥ EF_p + lag − d_s` |
| IT (SF) | `ES_s ≥ ES_p + lag − d_s` |

`ES_s = max(início do projeto, snet, todas as restrições)`, `EF_s = ES_s + d_s`.

Passe para trás, com `LF = término do projeto = max(EF)` para tarefas sem sucessora e, para cada predecessora `p` de `s`:

| Tipo | Restrição sobre `LF_p` |
|---|---|
| TI | `LF_p ≤ LS_s − lag` |
| II | `LF_p ≤ LS_s − lag + d_p` |
| TT | `LF_p ≤ LF_s − lag` |
| IT | `LF_p ≤ LF_s − lag + d_p` |

`LS = LF − d`, folga total `= LS − ES`, crítica se folga ≤ 0. Resumos: `ES = min(ES das filhas)`, `EF = max(EF das filhas)`, % ponderado pela duração. Custo O(V + E).

Dependências com tarefas-resumo (v0.2), nas regras do MS Project:
- Resumo como predecessora: o resumo é um nó do grafo, calculado depois das filhas, com o menor início e o maior término delas.
- Resumo como sucessora: só TI e II; a restrição vale para cada tarefa folha do resumo.
- Um resumo não se vincula às próprias subtarefas.

Marco que cai no fim do dia da predecessora é exibido nesse dia. Se o marco tem "não iniciar antes de" na mesma data do cálculo, vale o dia da restrição.

### 5.4 Desfazer/refazer
Instantâneo do `Project` inteiro antes de cada comando (centenas de tarefas cabem em poucos KB). Pilha limitada a 200 níveis. Mais simples e mais robusto que o padrão Command com inversas.

## 6. Formato de arquivo nativo `.gantt`

UTF-8 sem BOM, fim de linha CRLF ou LF. `#` inicia comentário. Uma tarefa por linha, campos separados por `|`, espaços nas pontas ignorados, `\|` escapa barra no nome. O recuo do nome com dois espaços por nível define a hierarquia (fica legível e dá para editar à mão).

```
# Gantt 1
[projeto]
nome      = Ampliação da Subestação Norte
cliente   = Empresa X
inicio    = 2027-01-04
status    = 2027-02-15

[tarefas]
# uid | nome                         | dur | pred     | %   | restr      | LB início  | LB término
1     | Engenharia                   |     |          |     |            |            |
2     |   Levantamento de campo      | 5   |          | 100 |            | 2027-01-04 | 2027-01-08
3     |   Projeto básico             | 10  | 2TI+2d   | 40  |            | 2027-01-11 | 2027-01-20
4     |   Aprovação do cliente       | 0   | 3        |     |            |            |
5     | Obra                         |     |          |     |            |            |
6     |   Mobilização                | 7   | 4        |     | 2027-02-01 |            |
7     |   Montagem                   | 20  | 6II+3d   |     |            |            |

[impressao]
papel        = A3
orientacao   = paisagem
colunas      = uid,nome,dur,inicio,termino
paginas_larg = 1
```

Regras:
- `pred` usa o **uid** da predecessora (não o número da linha), para o arquivo continuar válido quando linhas mudam de lugar. A grade mostra e aceita o número da linha, como o MS Project, e converte.
- O 9º campo são as notas e o 10º, os recursos: `Ana;Pedro[50%]` (100% não é escrito). A seção opcional `[recursos]` lista um nome por linha e guarda também quem ainda não tem tarefa; nomes usados nas tarefas e ausentes da lista são criados. `;`, `[` e `]` não podem fazer parte do nome.
- O 11º campo é a cor da barra, `#rrggbb`; vazio é a cor automática.
- Datas calculadas (início/término) não são salvas: o programa recalcula ao abrir. Só a linha de base guarda datas.
- Seções desconhecidas e campos extras são preservados ao salvar (compatibilidade futura).
- Erro de leitura informa arquivo, linha e coluna.

## 7. Interface

### 7.1 Janela principal
```
┌ Menu: Arquivo  Editar  Tarefa  Exibir  Projeto  Ajuda ──────────────────┐
│ Barra: Novo Abrir Salvar | Desfazer Refazer | Inserir Excluir ←  → | Imprimir │
├──────────────── grade ───────────────┬──────── gráfico de Gantt ─────────┤
│ Nº│Nome            │Dur│Início│Térm│… │ jan 2027        │ fev 2027        │
│ 1 │▼Engenharia     │16d│04/01 │20/01│ │ ▬▬▬▬▬▬▬▬▬▬▬▬▬▬  │                 │
│ 2 │  Levantamento  │ 5d│04/01 │08/01│ │ ████            │                 │
│ … │                │   │      │     │ │       ██████████│                 │
└──────────────────────────────────────┴───────────────────────────────────┘
│ Barra de status: término do projeto, nº de tarefas, ciclo/erros           │
```
- Grade e gráfico compartilham a rolagem vertical; divisor arrastável entre eles.
- A grade é um controle próprio (o ListView do Windows só edita a primeira coluna). Edição com um EDIT sobreposto à célula.
- Clicar numa barra seleciona a linha. Arrastar barras não está no MVP (você edita na planilha).
- Diálogo de propriedades da tarefa (duplo clique no Nº): nome, duração, restrição, predecessoras numa lista, notas.

### 7.2 Atalhos
`Ins` inserir, `Del` excluir, `Alt+Shift+→/←` nível, `Alt+Shift+↑/↓` mover, `F2` editar, `Ctrl+C/V` copiar e colar, `Ctrl+Z/Y`, `Ctrl+S`, `Ctrl+P` imprimir, `Ctrl+roda` zoom da escala de tempo.

### 7.3 Aparência do gráfico
| Elemento | Desenho |
|---|---|
| Tarefa normal | barra azul; parte concluída em tom mais escuro |
| Tarefa crítica | barra vermelha (liga/desliga) |
| Cor escolhida | substitui o azul, o vermelho ou o preto da barra; se a tarefa é crítica, o contorno fica vermelho. A parte concluída usa um tom mais escuro (mais claro em cores quase pretas) |
| Resumo | barra preta fina com pontas |
| Marco | losango preto com a data ao lado |
| Linha de base | barra cinza fina abaixo da atual |
| Dependências | setas em ângulo reto entre as barras |
| Data de status | linha vertical tracejada |

### 7.4 Copiar e colar
Usa só o formato texto (`CF_UNICODETEXT`): linhas separadas por quebra, células por tabulação, como o Excel, o LibreOffice e o MS Project fornecem. `core/clip` faz tudo, sem Win32.

- Cabeçalho: vale quando a primeira linha tem duas ou mais colunas reconhecidas, ou quando a primeira célula é o título da coluna de destino. Sem cabeçalho, as colunas seguem a ordem da grade a partir da célula atual.
- Colar sobrescreve a partir da linha atual (a primeira, se houver várias selecionadas) e cria tarefas depois da última. Linha em branco não altera a tarefa nem cria outra. Colunas calculadas e valores de resumo são ignorados.
- Datas: texto dd/mm/aaaa, com mês por extenso, ISO ou número de série do Excel. Início e término juntos definem a duração em dias corridos, mesmo que a duração da planilha seja outra (dias úteis).
- "Não iniciar antes de" só é gravado quando as predecessoras ou o início do projeto não levam à data colada, para a tarefa continuar acompanhando as predecessoras.
- Num projeto vazio, datas anteriores ao início do projeto antecipam esse início.
- Predecessoras: com a coluna Nº na planilha, os números são convertidos para as linhas da grade.
- Célula inválida é pulada e relatada; a colagem inteira é um único passo do desfazer.
- Com uma célula aberta para edição, colar uma tabela fecha a edição e cola na grade.

## 8. Impressão e PDF

### 8.1 Desenho único
`renderer` recebe um `HDC`, um retângulo de destino e uma escala. A tela, a visualização prévia e a impressora usam o mesmo código; só muda o DPI (`GetDeviceCaps(LOGPIXELSX)`). Fontes são criadas em pontos e convertidas para o DPI do dispositivo.

### 8.2 Paginação
1. Calcular a largura da grade (colunas escolhidas) + largura da escala de tempo no intervalo escolhido.
2. Se "ajustar a N páginas de largura", escalar para caber; senão dividir em faixas horizontais. A grade aparece na primeira faixa de cada linha de páginas.
3. Dividir as linhas em páginas verticais, repetindo o cabeçalho da escala de tempo em cada página.
4. Cabeçalho: projeto, cliente, data de status. Rodapé: legenda e "Página X de Y"; na segunda linha, o crédito do programa (`core/version.hpp`) e a data.

### 8.3 PDF
Imprimir na "Microsoft Print to PDF", que vem no Windows 11. A linha de comando `gantt.exe arquivo /pdf saida.pdf` usa a mesma impressora sem abrir janelas; o CI a usa para conferir as cores.

Cuidado: não usar `DC_BRUSH`/`DC_PEN` com `SetDCBrushColor`/`SetDCPenColor` no desenho. Na tela funciona, mas ao imprimir a cor não acompanha cada desenho e tudo sai cinza (defeito da 0.1). Nenhum código de PDF no programa. Gerar PDF próprio (vetorial, com texto) é possível mais tarde em ~1.500 linhas, se a impressora virtual não bastar.

### 8.4 Visualização prévia
Janela com páginas desenhadas pelo `renderer` em escala, navegação entre páginas e botão "Imprimir".

### 8.5 HTML
`core/html` grava a grade como tabela HTML e as tarefas e vínculos como dados; um script embutido desenha o gráfico em SVG e o refaz a cada mudança de zoom, com os mesmos níveis e proporções do `renderer`. Se o desenho mudar em `renderer.cpp`, mudar também em `html.cpp`.

O arquivo leva o que está na tela (colunas, opções do menu Exibir, zoom, divisor). O que está desligado não é gravado, e as notas das tarefas nunca são, porque o destino costuma ser o cliente.

## 9. Interoperabilidade com o MS Project

### 9.1 Avaliação
| Formato | Viabilidade | Conclusão |
|---|---|---|
| XML (MSPDI) | Alta. Schema público e documentado pela Microsoft. O MS Project abre e salva `.xml` nativamente. | **Adotar na v0.2.** Você pediu para o cliente salvar em XML, e devolve em XML. |
| `.mpp` (binário) | Baixa. Formato não documentado, dentro de um arquivo OLE composto, muda a cada versão. A biblioteca aberta de referência, MPXJ, é Java (LGPL) e **só lê** `.mpp`, não escreve. | **Descartar por ora.** Esforço estimado em §9.5. |
| MPX (texto, legado) | Média; formato do Project 98. | Não vale: MSPDI cobre o caso. |

Referências: [Project XML Data Interchange Schema Reference](https://learn.microsoft.com/en-us/office-project/xml-data-interchange/project-xml-data-interchange-schema-reference), [Task elements and XML structure](https://msdn2.microsoft.com/en-us/bb968475(v=office.12)), [PredecessorLink](https://learn.microsoft.com/en-us/previous-versions/office/developer/office-2007/bb968712(v=office.12)), [DurationFormat](https://learn.microsoft.com/en-us/office-project/xml-data-interchange/durationformat-element), [File formats supported by Project desktop](https://support.microsoft.com/en-US/project/file-formats-supported-by-project-desktop), [Saving and opening projects in XML format](https://github.com/MicrosoftDocs/office-developer-msproject-xml-docs/blob/live/project-xml-data-interchange/saving-and-opening-projects-in-xml-format.md), [MPXJ](https://www.github.com/joniles/mpxj).

### 9.2 Mapeamento (subconjunto)
| Modelo | MSPDI (`<Project xmlns="http://schemas.microsoft.com/project">`) |
|---|---|
| `Project.name` | `Name`, `Title` |
| `Project.start` | `StartDate`, `ScheduleFromStart = 1` |
| `Project.statusDate` | `StatusDate` |
| `Task.uid` | `Task/UID` (ID = número da linha) |
| `Task.name` | `Task/Name` |
| `Task.level` | `Task/OutlineLevel` (MSPDI começa em 1) |
| resumo / marco | `Task/Summary`, `Task/Milestone` |
| `Task.duration` | `Task/Duration` (ISO 8601, ex. `PT120H0M0S`) com `DurationFormat = 8` (dias decorridos, "ed") |
| datas calculadas | `Task/Start`, `Task/Finish` (`aaaa-mm-ddThh:mm:ss`) |
| `Task.pct` | `Task/PercentComplete` |
| `Task.snet` | `Task/ConstraintType = 4` (Não iniciar antes de), `ConstraintDate` |
| `Link` | `Task/PredecessorLink`: `PredecessorUID`, `Type` (0 = TT, 1 = TI, 2 = IT, 3 = II), `LinkLag` em **décimos de minuto**, `LagFormat = 8` |
| linha de base | `Task/Baseline` com `Number = 0`, `Start`, `Finish`, `Duration` |
| `Task.notes` | `Task/Notes` |

### 9.3 Diferença de calendário (ponto de atenção)
O MS Project trabalha em tempo útil (padrão 8 h/dia, seg–sex); este programa em dias corridos.
- **Exportar**: duração e lag em dias decorridos (`ed`, `DurationFormat = 8`). O MS Project respeita durações decorridas independente do calendário, então as datas devem bater.
- **Importar** (v0.2): as datas do arquivo são mantidas. Para cada tarefa, `duração = término − início + 1` em dias corridos. Para cada vínculo, o programa calcula com o calendário do arquivo (semana, feriados, calendário herdado ou da tarefa) a data que ele impõe à sucessora e grava a defasagem em dias corridos que dá essa data. Exemplo: sexta → segunda vira `TI+2d`.
  - Tarefa que nenhum vínculo leva até a data do arquivo recebe "não iniciar antes de".
  - Tarefa que começa antes do que o vínculo permitiria tem a defasagem reduzida, e o relatório a cita.
  - Depois de importar, o programa recalcula, compara com as datas do arquivo e lista qualquer diferença.
  - As defasagens valem para as datas importadas. Se uma tarefa for deslocada depois, os dias corridos não voltam a pular fins de semana.
- Recursos de trabalho e atribuições (com unidades) são importados. São ignorados, com aviso: recursos de material e custo, tarefas inativas, prazos finais, vínculos com outros projetos. Custos, campos personalizados, divisões de tarefa e exceções recorrentes de calendário são ignorados sem aviso.

### 9.4 Validação sem MS Project
Os testes usam XML escrito à mão e, fora do repositório, 1.000 projetos aleatórios agendados pelo `MicrosoftScheduler` do MPXJ 16.12 e gravados em MSPDI: todas as datas foram mantidas. Falta validar com um arquivo salvo por um MS Project real. Os códigos de `Type` (0 = TT, 1 = TI, 2 = IT, 3 = II) foram conferidos no código do MPXJ, e os de `DurationFormat`, na documentação da Microsoft.

### 9.5 Estimativa: ler e gravar `.mpp`
O formato não tem especificação pública. A referência aberta é o código do MPXJ: 129 arquivos e cerca de 14.700 linhas efetivas de Java só para `.mpp`, somando todas as versões. O mínimo para ler a variante MPP14 (Project 2010 em diante) são cerca de 4.700 linhas efetivas. Contagem feita na versão 16.12.2, sem comentários, `import` e chaves.

| | Importar `.mpp` | Exportar `.mpp` |
|---|---|---|
| Referência | MPXJ lê | Nenhuma aberta. O MPXJ grava MPX e MSPDI, não `.mpp`; o Aspose.Tasks (comercial) grava |
| Trabalho | OLE composto (`ole32` já faz), blocos fixos e variáveis, mapas de campos, calendários, tarefas, vínculos, recursos, atribuições. 1.000 a 1.500 linhas de C++ para os campos que o GanttASAP usa, só MPP14 | Descobrir e gravar todos os blocos que o MS Project exige para abrir o arquivo, inclusive os que o leitor pode ignorar |
| Esforço de um desenvolvedor | 3 a 5 semanas | Sem prazo confiável; meses, com chance real de não funcionar |
| Aumento do exe | 30 a 50 KB | Não estimado |
| Para validar | Uns 10 arquivos `.mpp` reais com o XML correspondente, para comparar | Um MS Project instalado, para abrir cada tentativa |
| Risco | Médio: muda a cada versão do Project; arquivos com senha ficam de fora | Alto: um arquivo malformado pode abrir com dados errados no cliente |

Linhas de C++, prazos e tamanho são estimativas, não medições. Licença: o MPXJ é LGPL 2.1; serve de documentação do formato, mas traduzir o código dele para este projeto MIT não.

Recomendação: não exportar `.mpp`, porque o MS Project abre XML nativamente. Importar só se clientes não puderem salvar em XML; a alternativa sem código é converter o `.mpp` em XML com o MPXJ ou o ProjectLibre.

Referências: [MPXJ](https://www.github.com/joniles/mpxj), [código do MPXJ 16.12.2](https://repo1.maven.org/maven2/net/sf/mpxj/mpxj/16.12.2/), [Aspose.Tasks MPPSaveOptions](https://reference.aspose.com/tasks/net/aspose.tasks.saving/mppsaveoptions).

## 10. Plano de versões

| Versão | Conteúdo |
|---|---|
| 0.1 MVP | RF-01 a RF-15. Núcleo + testes, grade, gráfico, impressão e prévia. |
| 0.2 | Importar MSPDI (RF-16), responsáveis (RF-21), dependências com resumos (RF-22), correção do PDF. |
| 0.2.1 | Cor das tarefas (RF-26), rodapé com crédito (RF-27). |
| 0.3 | Exportar HTML (RF-24), copiar e colar do Excel (RF-25), exportar MSPDI (RF-17), recarregar ao mudar no disco (RF-18), logotipo no cabeçalho, colunas personalizadas, exportar PNG/SVG. |
| Futuro | Calendário de dias úteis e feriados, custos, arrastar barras. |

Ordem de implementação do MVP: `date` → `model` + `predtext` → `schedule` (com testes) → `gantt_file` → janela principal + `renderer` (só leitura) → grade editável + `history` → impressão e prévia.

### 10.1 Divulgação e documentação
Prioridades definidas em 2026-12-22, em paralelo às versões acima. P0 vem primeiro.

| Prioridade | Item | Estado | Observação |
|---|---|---|---|
| P0 | GIF curto demonstrando a criação de um cronograma e o CPM | A fazer | |
| P0 | README em inglês, além do português | Feito | `README.md` em inglês (padrão no GitHub) e `README.pt-BR.md` em português. Manter os dois em dia. |
| P1 | Screenshots reais da interface e da impressão | A fazer | |
| P1 | Mais exemplos prontos de cronogramas: engenharia, obras, TI, marketing e carnaval | A fazer | Hoje há `subestacao.gantt` e `ms-project.xml` em `examples/`. |
| P2 | Distribuição via winget | A fazer | O manifesto aponta para o `gantt.exe` de um release, com o SHA-256 (§11). |
| P2 | Documentação de compatibilidade e limitações | A fazer | Ponto de partida: §9 (MS Project) e RNF (§2.3). |

## 11. Build, tamanho e distribuição

Opções de compilação e ligação (MSVC, Release):
```
/O1 /GL /Gy /GR- /EHsc /permissive- /std:c++20 /utf-8 /DUNICODE /D_UNICODE
/LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:EMBED
/MT /NODEFAULTLIB:libucrt.lib ucrt.lib        (hybrid CRT)
```
Regras de código para manter o tamanho:
- Nada de `<iostream>`, `<regex>`, `<locale>`, `std::format` (cada um soma dezenas a centenas de KB). Formatação de texto com `swprintf`/funções próprias; arquivos com `CreateFileW`/`ReadFile`.
- Strings internas em UTF-16 (`std::wstring`), convertidas com `MultiByteToWideChar` ao ler e gravar.
- Só DLLs do sistema: `kernel32`, `user32`, `gdi32`, `comctl32`, `comdlg32`, `shell32`, `ole32`, `winspool.drv`, `ucrtbase`.

Integração contínua (GitHub Actions):
- `windows-latest`: compilar Release, rodar testes, conferir as DLLs importadas com `dumpbin /dependents` contra a lista acima e falhar se o `.exe` passar de 500 KB.
- `ubuntu-latest`: compilar e testar só o núcleo (garante RNF-07).
- Cada tag `v*` publica o `.exe` como release no GitHub, com o SHA-256 e as notas de `docs/releases/<tag>.md`, se houver. Se o release já existir, o `.exe` e as notas são acrescentados a ele.

Distribuição: baixar e executar o `.exe`. Configurações do usuário (arquivos recentes, última pasta) em `%APPDATA%\GanttASAP\config.ini` (as da 0.1, em `%APPDATA%\Gantt`, são copiadas uma vez), nunca no registro, para o programa continuar portátil. A falta de assinatura digital faz o SmartScreen avisar no primeiro uso; um certificado de assinatura de código é opcional e pago.

## 12. Testes

- Núcleo: casos de CPM com os quatro tipos e lag positivo/negativo, ciclo, marcos, resumos, folga; ida e volta do `.gantt` (ler → gravar → comparar); parser de predecessoras com entradas inválidas; datas em anos bissextos.
- Interface: roteiro manual curto por versão (criar projeto de 20 tarefas, imprimir em PDF, abrir em outro PC limpo).
- MSPDI: datas mantidas, tipos de vínculo, calendário com feriado, violações, arquivo truncado.
- Copiar e colar: aspas e quebras do Excel, cabeçalho, datas, células inválidas, ciclos, ida e volta.
- HTML: textos escapados, nenhuma referência externa, opções desligadas fora do arquivo; o CI exporta os exemplos com o `gantt.exe`.
- PDF: o CI imprime os exemplos no Windows e confere as cores (`tests/check_pdf.py`).

## 13. Riscos

| Risco | Mitigação |
|---|---|
| Grade editável própria é a parte mais trabalhosa da interface. | Começar com edição de texto simples por célula; copiar e colar tabelas na 0.3. |
| Impressão em várias páginas com escalas diferentes. | Renderer único e independente de dispositivo desde o início; prévia na tela como teste. |
| Diferença dias corridos × dias úteis no MSPDI. | Exportar em duração decorrida; avisos explícitos na importação; validar com arquivo de MS Project real. |
| Antivírus/SmartScreen desconfiar de exe pequeno sem assinatura. | Sem UPX; publicar no GitHub Releases com hash; assinatura opcional. |

## 14. Pendências
Nenhuma. Licença definida: MIT.
