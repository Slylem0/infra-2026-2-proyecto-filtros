import csv
import statistics
import sys

def main():
    if len(sys.argv) != 2:
        raise SystemExit("uso: python bench/graficar.py <motor.csv>")
    filtros = ("gaussiano", "sobel", "otsu", "cadena")
    hilos = (1, 2, 4, 8)
    mediciones = {}
    with open(sys.argv[1], newline="", encoding="utf-8") as archivo:
        for fila in csv.DictReader(archivo):
            clave = (fila["filtro"], int(fila["hilos"]), int(fila["repeticion"]))
            if clave in mediciones:
                raise ValueError(f"medicion repetida: {clave}")
            mediciones[clave] = float(fila["milisegundos"])
    esperadas = {(f, p, r) for f in filtros for p in hilos for r in range(1, 6)}
    if set(mediciones) != esperadas or any(t <= 0 for t in mediciones.values()):
        raise ValueError("el CSV no contiene las 80 mediciones esperadas")

    print('```mermaid')
    print('%%{init: {"themeVariables": {"xyChart": {"plotColorPalette": "#1f77b4, #ff7f0e, #2ca02c, #d62728, #777777"}}}}%%')
    print('xychart-beta')
    print('    title "Speedup del motor (4096 x 4096)"')
    print('    x-axis "Hilos" [1, 2, 4, 8]')
    print('    y-axis "Speedup" 0 --> 8')
    for filtro in filtros:
        tiempos = [statistics.median(mediciones[(filtro, p, r)] for r in range(2, 6)) for p in hilos]
        speedups = [tiempos[0] / t for t in tiempos]
        print("    line [" + ", ".join(f"{valor:.4f}" for valor in speedups) + "]")
    print("    line [1, 2, 4, 8]")
    print("```")


if __name__ == "__main__":
    main()
