# GanttASAP - Gantt, As Simple As Possible

**English** | [Português (Brasil)](README.pt-BR.md)

A Windows program that builds project schedules, calculates dates with the critical path method (CPM) and prints them. It is a single `.exe` with no installer, no extra runtime and no DLLs to ship.

> **The user interface is currently in Brazilian Portuguese only.** An English interface is [planned](#planned). Until then, this page gives each menu command in Portuguese with its English meaning.

## Requirements

- A recent version of Windows 11.

## Usage

- Download the program from the [latest release](https://github.com/carloskleber/gantt/releases/latest) (extract it if it comes as a `.zip`) and run `gantt.exe`. To open a file, use `gantt.exe file.gantt`, drag the file onto the window, or choose **Arquivo > Abrir** (File > Open).
- Type in the grid as you would in a spreadsheet. The blank last row creates a new task.
  - **Duração** (Duration) is in calendar days (`5` or `5d`); `0` is a milestone.
  - **Início** (Start): typing a date sets a "start no earlier than" constraint; clearing the cell removes it. Dates are typed day first: `dd/mm/yyyy`.
  - **Predecessoras** (Predecessors) use the row number, as in MS Project: `3`, `3FS`, `5SS+2d`, `7FF-1d`, `8SF`, separated by `;`. The English codes are accepted, but the grid displays the Portuguese ones:

    | Dependency | English | Displayed as |
    |---|---|---|
    | Finish-to-start | `FS` | `TI` |
    | Start-to-start | `SS` | `II` |
    | Finish-to-finish | `FF` | `TT` |
    | Start-to-finish | `SF` | `IT` |

- **Copy and paste from Excel** (`Ctrl+C` / `Ctrl+V`): select the target cell and paste. A single column of names creates one task per row; several columns fill the grid columns from the selected one onwards.
  - With a header row (`Task Name`, `Duration`, `Start`, `Finish`, `Predecessors`, `Resource Names`, `% Complete`, or the Portuguese equivalents), each column goes to its match, in any order.
  - Pasting over existing tasks replaces their cells; rows past the end become new tasks. One `Ctrl+Z` undoes the whole paste.
  - If both start and finish are present, the duration comes from the dates, in calendar days. Predecessors refer to the sheet's row number column (`No` or `ID`) if there is one, otherwise to the row number in the grid.
  - Numeric dates are read day first (`dd/mm/yyyy`), so convert `mm/dd/yyyy` dates before pasting. `yyyy-mm-dd` also works.
  - Cells that cannot be read are skipped and listed in a message.
  - `Ctrl+C` copies the selected rows with a header; with a single row selected, it copies the cell (or the whole row, if the cursor is on `Nº`).
- Shortcuts: `Ins` insert, `Del` delete, `Alt+Shift+→/←` indent/outdent, `Alt+Shift+↑/↓` move, `F2` edit cell, `Shift+F2` task information, `Ctrl+Z/Y` undo/redo, `Ctrl+S` save, `Ctrl+P` print, `Ctrl+wheel` zoom the time scale.
- **Nomes dos recursos** (Resource names): the people responsible for the task, as in MS Project: `Ana;Pedro[50%]`. A new name creates the resource; **Projeto > Recursos** (Project > Resources) renames and deletes.
- **Arquivo > Importar XML do MS Project** (File > Import MS Project XML), or open/drag the `.xml` file. In MS Project, save the file in *XML Format*. Dates are kept; durations and lags are converted to calendar days. Example: [examples/ms-project.xml](examples/ms-project.xml).
- **Projeto > Definir linha de base** (Project > Set baseline) stores the current start and finish dates; the gray bar shows the baseline.
- **Tarefa > Cor da barra** (Task > Bar color), or the **Cor** button, changes the bar color of the selected tasks; **Tarefa > Cor automática** (Automatic color) restores the default. A critical task keeps the chosen color and gets a red outline.
- **Arquivo > Visualizar impressão** (File > Print preview) shows the pages. For a PDF, print to "Microsoft Print to PDF" or run `gantt.exe file.gantt /pdf output.pdf`.
- **Arquivo > Exportar para HTML** (File > Export to HTML) creates a single self-contained `.html` file that opens in any browser, with the grid and chart as shown on screen. `Ctrl+wheel`, `+`/`-` or the buttons change the zoom. From the command line: `gantt.exe file.gantt /html output.html`.
- Example: [examples/subestacao.gantt](examples/subestacao.gantt), a substation expansion project (in Portuguese).

## The `.gantt` format

UTF-8 text, one task per line, fields separated by `|`. The indentation of the name (2 spaces per level) sets the hierarchy; `pred` uses the task's **uid**, not its row number. Section names and keys are in Portuguese. See §6 of the [design document](docs/SDD.md) (in Portuguese) for details.

## Building

On Windows, with Visual Studio 2022 or later (or the free Build Tools) and CMake. CMake uses the latest version installed:

```bash
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

The output is `build\Release\gantt.exe`. The build fails if the executable exceeds 500 KB.

Core and tests only, on any system (Linux, macOS):

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

Check with MinGW-w64 on Linux (the released binary is the MSVC one):

```bash
cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DGANTT_TESTS=OFF
cmake --build build-mingw
```

## Source layout

- `src/core/` portable C++20, without `<windows.h>`: dates, model, CPM, `.gantt` files, MS Project import, HTML export, resources, editing, copy and paste, undo.
- `src/win/` Win32 + GDI: main window, grid, chart, printing and print preview, dialogs.
- `src/res/` menu, shortcuts, dialogs, icon and manifest.
- `tests/` core tests.

## Planned

- User interface in other languages (i18n), starting with English.
- Other items are in the version plan, §10 of the [design document](docs/SDD.md) (in Portuguese).

## License

MIT. See [LICENSE](LICENSE).
