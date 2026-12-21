# Confere um PDF impresso pelo gantt.exe: fundo branco nas linhas e barras com as cores certas.
# (Regressão do "fundo cinza": com DC_BRUSH, a impressora pintava tudo com a mesma cor.)
import sys
import time
import pdfplumber

WHITE, CRITICAL, HEADER = (255, 255, 255), (222, 82, 70), (240, 241, 243)

for path in sys.argv[1:]:
    for attempt in range(20):           # o spooler pode terminar de gravar depois do programa
        try:
            with pdfplumber.open(path) as pdf:
                page = pdf.pages[0]
                shapes = page.rects + page.curves
                colors = {tuple(round(v * 255) for v in s["non_stroking_color"]) for s in shapes
                          if s["fill"] and len(s["non_stroking_color"] or ()) == 3}
                text = page.extract_text()
            break
        except Exception:
            if attempt == 19:
                raise
            time.sleep(1)
    print(path, sorted(colors))
    missing = {WHITE, CRITICAL, HEADER} - colors
    if missing or "Nome da tarefa" not in text:
        sys.exit(f"{path}: faltam cores {missing} ou texto")
