# El motor

## Filtros implementados

El motor procesa PPM y PGM binarios sin una biblioteca de procesamiento de imágenes. La
cadena del servicio es `gris,gaussiano,sobel,otsu`: recibe una imagen de color y entrega una
imagen binaria en escala de grises. La ecualización también esta implementada como función
separada; no se aplica implicitamente antes de Otsu en esa cadena.

En los filtros de vecindad se repite el píxel más cercano cuando una coordenada sale de la
imagen. Las sumas ponderadas se acumulan en `double` y se redondean al final al entero más
cercano, con empate hacia arriba y saturación entre 0 y 255.

### Gaussiano

El gaussiano separable aplica el núcleo $[1,4,6,4,1]/16$ primero en horizontal y después en
vertical. La imagen intermedia se conserva en `double`, sin redondeo entre pasadas. Funciona
con uno o tres canales. También se implementó la forma directa de 5 x 5 para comparar ambas
con un hilo: requiere 25 productos por píxel frente a 10 de las dos pasadas separables. Las
mediciones de ambas aparecen más abajo.

### Sobel

Sobel recibe un canal y calcula los gradientes horizontal y vertical a partir de la misma
vecindad de 3 x 3, leida una vez por píxel. La salida es la magnitud
$\sqrt{g_x^2+g_y^2}$, redondeada y limitada a 255. Sus versiones secuencial y paralela
aplican la misma convención de bordes.

### Histograma, ecualización y Otsu

El histograma cuenta los píxeles de cada uno de los 256 niveles en contadores enteros. La
ecualización calcula el acumulado y transforma cada intensidad $v$ redondeando el resultado
de $255(c(v)-c_{min})/(N-c_{min})$. Si la imagen es uniforme, el denominador es cero y la
implementación conserva la imagen de entrada.

Otsu utiliza el histograma de su propia entrada para buscar el umbral que maximiza la
varianza entre clases. Recorre los umbrales de 0 a 254, omite las particiones con una clase
vacía y conserva el primer umbral cuando hay empate. Los píxeles menores o iguales al umbral
se convierten en 0 y los demás en 255. Si no existe una partición válida, se usa el umbral 0.

## Paralelización con OpenMP

Gaussiano y Sobel reparten las filas mediante `parallel for schedule(static)`. Cada hilo
escribe posiciones independientes y procesa bandas de filas; como la imagen se almacena por
filas, el recorrido interior por columnas accede a datos contiguos. La planificación estática
es apropiada para este reparto porque cada fila realiza un trabajo similar. En Gaussiano la
primera pasada termina antes de comenzar la segunda, que necesita la imagen intermedia.

Para el histograma, cada hilo acumula en sus propios 256 contadores y al final se suman los
resultados enteros. La variante compartida actualiza un único histograma usando `atomic` y se
conserva para comparar tiempos. En la variante privada cada arreglo esta alineado a 64 bytes:
esto evita que histogramas vecinos compartan una línea de cache de 64 bytes, aunque el efecto
concreto depende del hardware. Compartir una línea entre hilos que escriben datos distintos
puede causar *false sharing* y transferencias de coherencia innecesarias; no se midió ese
efecto por separado en este equipo.

La transformación de ecualización y la binarización de Otsu reparten los píxeles contiguos
con `schedule(static)`. El barrido de 255 umbrales permanece secuencial. Según Amdahl, si
$f$ es la fracción secuencial, la aceleración ideal esta limitada por
$S(p) \leq 1/(f+(1-f)/p)$. El barrido no se cronometró por separado: queda pendiente medir
su tiempo para estimar su fracción del total; no se puede deducir de la tabla general que toda
la parte no acelerada corresponda a ese barrido.

## Pruebas de corrección

El repositorio incluye `motor/tests/pruebas.sh`, las pruebas de Gaussiano y Otsu y el
comparador byte a byte. Las pruebas contrastan imágenes pequeñas con resultados esperados,
verifican los 256 contadores de los histogramas y comparan los tres filtros y la cadena
completa en sus versiones secuencial y paralela con 1 y 8 hilos. También cubren imágenes
uniformes, empates de Otsu y rechazo de imágenes de color cuando se exige un canal.

Las pruebas locales pasaron tras la optimización, y la compilación con `-Wall -Wextra -Werror`
no mostró avisos. Para reproducirlas en Linux se ejecuta `make -C motor pruebas`; el script
fija 1 y 8 hilos en las comparaciones de los filtros nuevos. El CI de GitHub compila el motor
con `-Werror` y corre estas mismas pruebas con 1 y 8 hilos en cada pull request hacia `main`;
pasó en el PR de estos filtros.

## Medición del rendimiento

Las mediciones iniciales se realizaron antes de la optimización de localidad, el 2 de diciembre
de 2026 en Windows con un AMD Ryzen 5 5600G,
6 núcleos físicos y 12 hilos lógicos, 16.423.522.304 bytes de memoria RAM (aproximadamente
15,30 GiB) y g++ 13.2.0 (MSYS2 UCRT64). Se compiló con C++17, `-O2`, `-Wall`,
`-Wextra`, `-Werror` y `-fopenmp`.

Se generó una imagen PPM de 4096 x 4096 con el generador del repositorio. Para medir los
filtros por separado se preparó una imagen en grises antes de iniciar el cronometró; para la
cadena completa se usó la imagen PPM original. Se midió el tiempo de pared de cada llamada,
sin lectura ni escritura de archivos. Para cada configuración se realizaron cinco repeticiones,
se descartó la primera y se tomó la mediana de las cuatro restantes. Se fijó
`OMP_NUM_THREADS` en 1, 2, 4 y 8, con `OMP_DYNAMIC=FALSE`.

Las métricas se calculan como $S(p)=T(1)/T(p)$ y $E(p)=S(p)/p$. Los tiempos estan en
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

La gráfica presenta las curvas en este orden y color: **azul:** Gaussiano,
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

Sobel obtuvo un speedup superior al número de hilos con 2 y 4 hilos en esta corrida.
El dato se conserva tal como se midió; no se estableció su causa. Las mediciones de Otsu
son cortas y muestran incrementos cercanos a un milisegundo en este entorno, por lo que
su precisión es limitada. Se usaron 8 hilos lógicos sobre una máquina con 6 núcleos físicos.

## Comparaciones del gaussiano y el histograma

En la misma máquina y sobre la misma imagen en grises, la mediana con un hilo fue de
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

## Perfilado y optimización de localidad

Se eligió Otsu porque obtuvo la menor eficiencia de los tres filtros a 8 hilos en la tabla
inicial: 0,354. Antes, la función de binarización copiaba todos los píxeles de la entrada a
la salida y después los sobrescribía. Se reemplazó esa copia por la reserva e inicialización
de la salida, que luego se llena con los valores binarios. Así se elimina una lectura completa
de la imagen de entrada durante la copia, aunque la reserva sigue inicializando la salida y
no se ha medido directamente el tráfico de cache. Los histogramas privados ya estaban
alineados a 64 bytes antes de esta comparación.

Se usó la misma imagen en grises de 4096 x 4096, la misma máquina y compilador, y el mismo
arnés. Cada mediana descarta la primera de cinco repeticiones. La versión anterior corresponde
al commit `18d0c28`; los datos originales estan en
[`localidad-antes.csv`](../mediciones/localidad-antes.csv) y
[`localidad-despues.csv`](../mediciones/localidad-despues.csv).

| Hilos | Antes (ms) | Después (ms) |
|---:|---:|---:|
| 1 | 22,00 | 18,50 |
| 2 | 10,50 | 10,50 |
| 4 | 6,50 | 7,50 |
| 8 | 6,00 | 6,00 |

Con 8 hilos no se observó mejora en la mediana. Con 4 hilos el tiempo fue mayor, y con un
hilo fue menor; una sola serie y la resolución del reloj no permiten concluir que esas
diferencias sean reproducibles ni atribuirlas a la cache. Las pruebas de los filtros y de la
cadena siguieron pasando byte a byte con 1 y 8 hilos.

Se ejecutó `/usr/bin/time -v` de MSYS2 sobre 50 llamadas al mismo arnés con 8 hilos. El tiempo
total de pared fue 0,42 s antes y 0,41 s después, incluyendo el arranque y la lectura inicial
de la imagen. Las salidas completas estan en
[`perfilado-antes.md`](../mediciones/perfilado-antes.md) y
[`perfilado-despues.md`](../mediciones/perfilado-despues.md). Esos tiempos tampoco prueban
una mejora reproducible. El RSS informado (13.228 KiB en ambos casos) no es fiable para el
proceso nativo en este entorno: es menor que los 16 MiB de píxeles de entrada por si solos.
Esta herramienta no midió fallos de cache; para explicar el comportamiento de localidad
queda pendiente un perfilado válido con contadores de cache en Linux.

Para reproducir las mediciones se ejecutan `bench/medir.sh` y
`bench/medir_comparaciones.sh` desde `motor/` con la ruta a la imagen generada. El bloque
Mermaid se puede regenerar con `python motor/bench/graficar.py mediciones/motor.csv` desde
la raíz. `bench/medir_localidad.sh` registra las mediciones y el perfil de cada versión;
la etapa anterior se ejecuta con el commit indicado y la posterior con la optimización.
Quedan pendientes la estimación de la fracción del barrido de Otsu y el perfilado con
contadores de cache en Linux; los valores actuales de Windows se conservan identificados.
