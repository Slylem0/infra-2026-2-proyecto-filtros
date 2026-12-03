# El motor

## Medicion del rendimiento

Las mediciones se realizaron el 2 de diciembre de 2026 en Windows con un AMD Ryzen 5 5600G,
6 nucleos fisicos y 12 hilos logicos, 16.423.522.304 bytes de memoria RAM (aproximadamente
15,30 GiB) y g++ 13.2.0 (MSYS2 UCRT64). Se compilo con C++17, `-O2`, `-Wall`,
`-Wextra`, `-Werror` y `-fopenmp`.

Se genero una imagen PPM de 4096 x 4096 con el generador del repositorio. Para medir los
filtros por separado se preparo una imagen en grises antes de iniciar el cronometro; para la
cadena completa se uso la imagen PPM original. Se midio el tiempo de pared de cada llamada,
sin lectura ni escritura de archivos. Para cada configuracion se realizaron cinco repeticiones,
se descarto la primera y se tomo la mediana de las cuatro restantes. Se fijo
`OMP_NUM_THREADS` en 1, 2, 4 y 8, con `OMP_DYNAMIC=FALSE`.

Las metricas se calculan como $S(p)=T(1)/T(p)$ y $E(p)=S(p)/p$. Los tiempos estan en
milisegundos y los datos de las cinco repeticiones se encuentran en
[`mediciones/motor.csv`](../mediciones/motor.csv).

| Filtro | Hilos | T(p) ms | S(p) | E(p) |
|---|---:|---:|---:|---:|
| Gaussiano | 1 | 191,00 | 1,000 | 1,000 |
| Gaussiano | 2 | 105,50 | 1,810 | 0,905 |
| Gaussiano | 4 | 63,00 | 3,032 | 0,758 |
| Gaussiano | 8 | 60,50 | 3,157 | 0,395 |
| Sobel | 1 | 117,50 | 1,000 | 1,000 |
| Sobel | 2 | 49,50 | 2,374 | 1,187 |
| Sobel | 4 | 28,00 | 4,196 | 1,049 |
| Sobel | 8 | 23,00 | 5,109 | 0,639 |
| Otsu | 1 | 17,00 | 1,000 | 1,000 |
| Otsu | 2 | 10,00 | 1,700 | 0,850 |
| Otsu | 4 | 6,00 | 2,833 | 0,708 |
| Otsu | 8 | 6,00 | 2,833 | 0,354 |
| Cadena | 1 | 347,50 | 1,000 | 1,000 |
| Cadena | 2 | 201,50 | 1,725 | 0,862 |
| Cadena | 4 | 120,50 | 2,884 | 0,721 |
| Cadena | 8 | 101,00 | 3,441 | 0,430 |

La grafica presenta las curvas en este orden y color: **azul:** Gaussiano,
**naranja:** Sobel, **verde:** Otsu, **rojo:** cadena y **gris:** ideal.

```mermaid
%%{init: {"themeVariables": {"xyChart": {"plotColorPalette": "#1f77b4, #ff7f0e, #2ca02c, #d62728, #777777"}}}}%%
xychart-beta
    title "Speedup del motor (4096 x 4096)"
    x-axis "Hilos" [1, 2, 4, 8]
    y-axis "Speedup" 0 --> 8
    line [1, 1.8104, 3.0317, 3.1570]
    line [1, 2.3737, 4.1964, 5.1087]
    line [1, 1.7000, 2.8333, 2.8333]
    line [1, 1.7246, 2.8838, 3.4406]
    line [1, 2, 4, 8]
```

Sobel obtuvo un speedup superior al numero de hilos con 2 y 4 hilos en esta corrida.
El dato se conserva tal como se midio; no se establecio su causa. Las mediciones de Otsu
son cortas y muestran incrementos cercanos a un milisegundo en este entorno, por lo que
su precision es limitada. Se usaron 8 hilos logicos sobre una maquina con 6 nucleos fisicos.

## Comparaciones del gaussiano y el histograma

En la misma maquina y sobre la misma imagen en grises, la mediana con un hilo fue de
192 ms para Gaussiano separable y 568 ms para la forma directa de 5x5. En la tabla siguiente
se compara el tiempo de los histogramas privado y compartido con `atomic`:

| Hilos | Privado (ms) | Compartido (ms) |
|---:|---:|---:|
| 1 | 8,00 | 34,00 |
| 2 | 5,00 | 26,50 |
| 4 | 4,00 | 31,00 |
| 8 | 2,50 | 33,00 |

Los datos originales estan en [`mediciones/comparaciones.csv`](../mediciones/comparaciones.csv).
El tiempo compartido fue mayor en las cuatro configuraciones de esta corrida; los resultados
por si solos no identifican la causa. Las pruebas locales verificaron los 256 contadores de
ambas variantes y la igualdad de los filtros y la cadena con 1 y 8 hilos.

Para reproducir las mediciones se ejecutan `bench/medir.sh` y
`bench/medir_comparaciones.sh` desde `motor/` con la ruta a la imagen generada. El bloque
Mermaid se puede regenerar con `python motor/bench/graficar.py mediciones/motor.csv` desde
la raiz. El analisis del perfilador, la optimizacion de localidad
y el resto del informe quedan pendientes del issue #10 y del #11.
