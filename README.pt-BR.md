# GanttASAP - Gantt, As Simple As Possible

[English](README.md) | **Português (Brasil)**

Programa para Windows que monta cronogramas, calcula as datas pelo método do caminho crítico (CPM) e imprime. Um único `.exe`, sem instalador e sem runtime extra (até o momento, sem necessidade de DLL). Projeto descrito em [docs/SDD.md](docs/SDD.md).

## Requisito

- Versão recente do Windows 11.

## Uso

- Baixe o `gantt.exe` e execute. Para abrir um arquivo: `gantt.exe arquivo.gantt`, arrastar o arquivo para a janela, ou **Arquivo > Abrir**.
- Digite na grade como numa planilha. A última linha em branco cria uma tarefa nova.
  - **Duração** em dias corridos (`5` ou `5d`); `0` é marco.
  - **Início**: digitar uma data cria a restrição "não iniciar antes de"; apagar remove.
  - **Predecessoras** pelo número da linha, como no MS Project: `3`, `3TI`, `5II+2d`, `7TT-1d`, `8IT`, separadas por `;`.
- **Copiar e colar do Excel** (`Ctrl+C` / `Ctrl+V`): selecione a célula de destino e cole. Uma coluna de nomes cria uma tarefa por linha; várias colunas preenchem as da grade a partir da selecionada.
  - Com uma linha de cabeçalho (`Atividade`, `Duração`, `Início`, `Término`, `Predecessoras`, `Responsável`, `% concluído`...), cada coluna vai para a sua, em qualquer ordem.
  - Colar sobre tarefas existentes substitui as células; o que passar da última linha vira tarefa nova. `Ctrl+Z` desfaz tudo de uma vez.
  - Se vierem início e término, a duração é a das datas, em dias corridos. Predecessoras usam a coluna `Nº` da planilha, se houver; senão, o número da linha na grade.
  - Células que não puderem ser lidas são puladas e listadas num aviso.
  - `Ctrl+C` copia as linhas selecionadas com cabeçalho; com uma linha só, copia a célula (ou a linha inteira, se o cursor estiver no `Nº`).
- Atalhos: `Ins` inserir, `Del` excluir, `Alt+Shift+→/←` rebaixar/elevar nível, `Alt+Shift+↑/↓` mover, `F2` editar célula, `Shift+F2` informações da tarefa, `Ctrl+Z/Y`, `Ctrl+S`, `Ctrl+P`, `Ctrl+roda` zoom da escala de tempo.
- **Nomes dos recursos**: responsáveis pela tarefa, como no MS Project: `Ana;Pedro[50%]`. Nome novo cria o recurso; **Projeto > Recursos** renomeia e exclui.
- **Arquivo > Importar XML do MS Project** (ou abra/arraste o `.xml`). No MS Project: *Salvar como > Formato XML*. As datas são mantidas; durações e defasagens passam a dias corridos. Exemplo: [examples/ms-project.xml](examples/ms-project.xml).
- **Projeto > Definir linha de base** grava início e término atuais; a barra cinza mostra a linha de base.
- **Tarefa > Cor da barra**, ou o botão **Cor**, muda a cor das tarefas selecionadas; **Tarefa > Cor automática** volta ao padrão. Uma tarefa crítica mantém a cor escolhida e ganha contorno vermelho.
- **Arquivo > Visualizar impressão** mostra as páginas. Para PDF, imprima na impressora "Microsoft Print to PDF", ou use `gantt.exe arquivo.gantt /pdf saida.pdf`.
- **Arquivo > Exportar para HTML** gera um único `.html`, sem dependências, que abre em qualquer navegador com a grade e o gráfico como estão na tela. `Ctrl+roda`, `+`/`-` ou os botões mudam o zoom. Pela linha de comando: `gantt.exe arquivo.gantt /html saida.html`.
- Exemplo: [examples/subestacao.gantt](examples/subestacao.gantt).

## Formato `.gantt`

Texto UTF-8, uma tarefa por linha, campos separados por `|`. O recuo do nome (2 espaços por nível) define a hierarquia; `pred` usa o **uid** da tarefa. Detalhes no SDD, §6.

## Compilar

Windows, com Visual Studio 2022 ou mais novo (ou as Build Tools, gratuitas) e CMake. O CMake usa a versão mais recente instalada:

```bash
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

Sai `build\Release\gantt.exe`. O build falha se o executável passar de 500 KB.

Só o núcleo e os testes, em qualquer sistema (Linux, macOS):

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

Conferência com MinGW-w64 no Linux (o binário de entrega é o do MSVC):

```bash
cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DGANTT_TESTS=OFF
cmake --build build-mingw
```

## Estrutura

- `src/core/` C++20 portátil, sem `<windows.h>`: datas, modelo, CPM, arquivo `.gantt`, importação do MS Project, exportação HTML, recursos, edição, copiar e colar, desfazer.
- `src/win/` Win32 + GDI: janela principal, grade, gráfico, impressão e visualização prévia, diálogos.
- `src/res/` menu, atalhos, diálogos, ícone e manifesto.
- `tests/` testes do núcleo.

## Previsto

- Interface em outros idiomas (i18n), começando pelo inglês. Hoje o programa está só em português.
- Demais itens no plano de versões do [SDD](docs/SDD.md), §10.

## Licença

MIT. Veja [LICENSE](LICENSE).
