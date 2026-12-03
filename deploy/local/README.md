# El servicio en local con Docker Compose

Una sola orden construye las imágenes, genera el lote y lo procesa con
varios trabajadores:

```console
$ cd deploy/local
$ docker compose up --build --scale trabajador=4
```

Desde la raíz del repositorio es lo mismo con
`docker compose -f deploy/local/docker-compose.yml up --build --scale trabajador=4`.

## Qué pasa

1. **`lote-init`** compila el generador del motor, deja 64 PPM de 1024x1024
   en el volumen `lote` (`/datos/entrada`), vacía `/datos/salida` y termina.
   Si el lote ya está completo no lo regenera.
2. **`trabajador`** arranca N réplicas (`--scale`). Cada una tiene 2 CPU y
   `OMP_NUM_THREADS=2`, como en el clúster, y el healthcheck espera a que
   `/readyz` responda.
3. **`despachador`** espera a que el lote esté listo y los trabajadores
   sanos, procesa el lote contra `http://trabajador:8000` y termina. El DNS de
   Compose reparte las peticiones entre las réplicas.

Al terminar, el despachador imprime la fila de la medición y la agrega a
`mediciones/servicio.csv` del repositorio:

```text
despachador-1  | entorno,trabajadores,concurrencia,imagenes,segundos
despachador-1  | local,4,8,64,0.962
despachador-1  | despachador: 66.54 imágenes por segundo
```

Los trabajadores siguen corriendo después: `Ctrl+C` para cerrar, y
`docker compose down` para borrar los contenedores (con `-v` también se borra
el lote). No uses `--abort-on-container-exit`: corta todo cuando termina
`lote-init`, antes de que empiece el despachador.

## Variables

Se pasan en el entorno de la orden, por ejemplo
`CONCURRENCIA=16 TRABAJADORES=2 docker compose up --build --scale trabajador=2`.

| Variable | Por defecto | Qué hace |
|---|---|---|
| `FILTROS` | `gris,gaussiano,sobel,otsu` | Cadena de filtros del lote. |
| `CONCURRENCIA` | `8` | Peticiones simultáneas del despachador. |
| `OMP_NUM_THREADS` | `2` | Hilos del motor en cada trabajador. |
| `TRABAJADORES` | `4` | Etiqueta de la columna `trabajadores`. Compose no le dice al despachador cuántas réplicas hay: ponla igual que `--scale`. |

## El lote

`lote-init` genera una imagen con `motor/bench/generar` y la copia 64 veces:
el generador es determinista, así que las copias son idénticas a generar 64
veces. Se puede cambiar con `LOTE_IMAGENES`, `LOTE_ANCHO` y `LOTE_ALTO` en el
servicio `lote-init`.

Para mirar las salidas:

```console
$ docker run --rm -v filtros_lote:/datos alpine ls -l /datos/salida
```

## Throughput medido

64 imágenes de 1024x1024, cadena `gris,gaussiano,sobel,otsu`, concurrencia 8 y
**2 hilos por trabajador** (`OMP_NUM_THREADS=2`, `cpus: 2`). AMD Ryzen 5 5600H
(6 núcleos, 12 hilos), Linux, Docker 29.9.2, 3 de diciembre de 2026. Es otra
máquina que la de `mediciones/motor.csv`, así que no se comparan entre sí.

Cinco corridas por escenario, alternando 1 y 4 trabajadores y recreando los
contenedores. Se reporta la mediana de las cuatro últimas, como en el motor;
las diez filas están en [`servicio.csv`](../../mediciones/servicio.csv), en el
orden en que se corrieron.

| Trabajadores | Hilos por trabajador | Mediana (s) | Rango de las 4 (s) | Imágenes/s |
|---:|---:|---:|---:|---:|
| 1 | 2 | 2,490 | 2,266 – 2,580 | 25,7 |
| 4 | 2 | 0,663 | 0,600 – 0,848 | 96,6 |

Con cuatro trabajadores el throughput es 3,76 veces mayor. Cada réplica está
limitada a 2 CPU: con una sola, las 8 peticiones en vuelo compiten por esas 2
CPU aunque la máquina tenga más; con cuatro, el límite conjunto sube a 8 de
los 12 hilos lógicos. La ganancia viene de esa capacidad adicional, no de que
cada imagen se procese más rápido. Sin el límite por réplica, un solo
trabajador podría usar toda la máquina y la diferencia sería otra.

No llega a 4. Son compatibles con eso que 8 hilos no caben en 6 núcleos
físicos y que el reparto no es parejo (en las corridas de cuatro réplicas
cada una recibió entre 10 y 25 imágenes, con 16 como reparto ideal), pero
no se midió cuánto aporta cada causa.

Límites de la medición: el equipo no era dedicado (cada corrida empezó con
menos del 10 % de CPU en uso, pero no se controló la carga durante ella). Con
1 trabajador el tiempo subió de 2,099 s a 2,580 s entre la primera y la última
corrida, y no se identificó la causa. Una tanda anterior se descartó completa
porque otros procesos cargaron la máquina mientras corría. Los lotes de 0,6 a
0,8 s son cortos, así que sus cifras son más sensibles al ruido.

Para repetirla, desde `deploy/local/` (agrega una fila por corrida):

```console
$ TRABAJADORES=1 docker compose up --build --scale trabajador=1
$ TRABAJADORES=4 docker compose up --build --scale trabajador=4
```
