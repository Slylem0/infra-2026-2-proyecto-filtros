# Despliegue

El servicio se ejecuta con Compose en local y con Kubernetes en AWS EKS.
En ambos casos el despachador envía el mismo lote por HTTP y registra
cuánto tarda en completarlo. Esta sección cubre el enunciado §10.2, punto 3.

## Contenedores

El contexto de construcción es la raíz del repositorio. Así se pueden
compilar los programas de `motor/` sin depender de binarios del anfitrión.

- El [trabajador](../trabajador/Dockerfile) compila el motor con g++, make
  y OpenMP en una primera etapa. La segunda copia el binario y el servidor
  e instala `libgomp1`. Usar la misma base de Python y Debian en ambas
  etapas mantiene compatibles las bibliotecas y deja el compilador fuera
  de la imagen que se replica.
- El [despachador](../despachador/Dockerfile) solo necesita el intérprete y
  la biblioteca estándar. Basta una etapa. Ambos servicios usan el UID y
  grupo 10001 sin privilegios. Python escribe los registros sin búfer y
  evita los archivos de bytecode para poder trabajar con la raíz de solo lectura.
- La [imagen del lote](../deploy/local/Dockerfile.lote) también separa la
  compilación de la ejecución. El [script](../deploy/local/generar-lote.sh)
  genera un PPM determinista y lo copia hasta completar 64 imágenes de
  1024 × 1024. Reutiliza la entrada y limpia la salida entre corridas.
  Este trabajo queda fuera del tiempo que mide el despachador.

El [Compose comentado](../deploy/local/docker-compose.yml) monta el volumen
del lote en `/datos` y el directorio de mediciones en `/mediciones` para que
el CSV sobreviva a los contenedores. Solo `lote-init` se ejecuta como root
para preparar los permisos, con las capacidades CHOWN, FOWNER y DAC_OVERRIDE.
El despachador espera a que termine y a que el trabajador responda en
`/readyz`. El puerto 8000 queda en la red interna para que las réplicas no
compitan por un puerto del anfitrión. Los dos servicios escriben temporales
en `/tmp`, sin capacidades adicionales.

## Despliegue en AWS con EKS

Los [manifiestos](../deploy/nube/README.md) agrupan el servicio en el
namespace `filtros`. El ConfigMap fija dos hilos OpenMP, concurrencia 8
y la cadena `gris,gaussiano,sobel,otsu`. El Deployment mantiene los
trabajadores y reemplaza una réplica por vez sin pedir espacio para otra.
El Service ClusterIP da una dirección estable, `http://trabajador:8000`,
y reparte conexiones entre los pods listos. Todo el tráfico queda dentro
del clúster, sin pagar un balanceador externo.

| Contenedor | CPU solicitada / límite | Memoria solicitada / límite |
|---|---|---|
| Trabajador | 2 / 2 | 512 MiB / 512 MiB |
| Despachador | 500m / 1 | 256 MiB / 256 MiB |

El trabajador pide tanta CPU como hilos usa el motor. Un límite menor haría
que los hilos agotaran antes la cuota. Con los mismos límites de Compose,
las ocho solicitudes concurrentes comparten 2 CPU con un trabajador y hasta
8 con cuatro. Eso ayuda a interpretar la diferencia local de throughput.
Los 512 MiB dejan margen para las imágenes en vuelo, los buffers del motor y
Python. El despachador pasa buena parte del tiempo esperando la red. Puede
usar una CPU en ráfagas y conserva en vuelo unos 32 MiB de datos de imagen
antes de contar el intérprete. Son estimaciones de capacidad, no mediciones
del consumo de memoria.

En us-east-1, EBS CSI aprovisiona un disco gp3 cuando se programa el primer
consumidor del PVC `datos`. El lote ocupa unos 192 MiB de entrada y 64 MiB
de salida. El volumen de 1 GiB con acceso ReadWriteOnce basta porque solo
el pod del Job necesita los archivos. Su contenedor de inicio prepara el
lote y el despachador escribe los resultados y el CSV. El Job termina al
procesar el lote, admite dos reintentos y tiene un plazo de 1800 segundos.

## Automatización con GitHub Actions

En los PR a main y los cambios integrados, [CI](../.github/workflows/ci.yml)
compila con avisos como errores y prueba el motor con 1 y 8 hilos.
[Calidad](../.github/workflows/calidad.yml) registra la compilación de C++
y ejecuta SonarQube. Omite los PR de forks que no reciben el secreto.

[Desplegar](../.github/workflows/desplegar.yml) corre al actualizar main o
manualmente en esa rama. Repite las pruebas antes de pedir credenciales.
Con OIDC, AWS comprueba el repositorio y la rama y entrega credenciales
temporales. Así no hay que guardar ni rotar llaves permanentes en GitHub.
Solo el job de despliegue puede solicitar el token.

El flujo publica en ECR las imágenes que faltan para el SHA. Si el clúster
está apagado deja un aviso. Si existe, Kustomize fija las imágenes y las
réplicas. El flujo espera el rollout antes de crear el Job para que el lote
no se reparta entre dos versiones. La [guía de la sesión](../deploy/nube/DESPLIEGUE.md)
detalla cómo repetir la medición y borrar los recursos ese mismo día.

## Throughput

Se divide el tamaño del lote por la mediana del tiempo. Para cada escenario
local se descarta la primera de cinco corridas y se toman las cuatro restantes
de [servicio.csv](../mediciones/servicio.csv). Se usará el mismo criterio en EKS.

| Entorno | Trabajadores | Imágenes | Mediana (s) | Imágenes/s |
|---|---:|---:|---:|---:|
| Local | 1 | 64 | 2,490 | 25,7 |
| Local | 4 | 64 | 0,663 | 96,6 |
| AWS EKS | 1 | 64 | 5,292 | 12,1 |
| AWS EKS | 3 | 64 | 2,038 | 31,4 |

Las corridas de EKS se hicieron el 12 de diciembre de 2026 en us-east-1, con
tres nodos t3a.xlarge, la imagen del commit `ead7c86` y la misma
configuración que en local: cadena `gris,gaussiano,sobel,otsu`, concurrencia 8
y 2 hilos por trabajador. Se alternaron los dos escenarios hasta completar
cinco corridas de cada uno ([`corridas.csv`](evidencia/eks/corridas.csv)).
Con 1 réplica los tiempos fueron de 5,202 a 5,349 s; con 3, de 1,818 a
2,616 s.

Tres réplicas dieron 2,60 veces el throughput de una. Cada réplica cayó en un
nodo distinto, así que no compitieron por CPU, pero el reparto del Service no
es parejo y el lote dura unos 2 s, de modo que cualquier réplica que reciba
más imágenes alarga toda la corrida. Una réplica en EKS tardó 2,1 veces lo que
un trabajador local con el mismo límite de 2 CPU. En un t3a.xlarge, 2 vCPU son
los dos hilos de un mismo núcleo físico, mientras que en local cada hilo podía
caer en un núcleo distinto, y en EKS cada imagen de 3 MiB viaja por la red del
VPC. No se midió cuánto aporta cada causa.

## Evidencia del rollout, gasto y apagado

La sesión se hizo con los scripts de [`deploy/nube/scripts/`](../deploy/nube/scripts/)
y los mismos pasos del flujo de despliegue, lanzados desde la máquina del
operador porque el flujo solo corre desde `main`.

- **Clúster**. [`nodos.txt`](evidencia/eks/nodos.txt): tres nodos `Ready`
  con Kubernetes 1.37 y la clase gp3 como predeterminada.
- **Rollout y lote**. [`rollout-1-replica.txt`](evidencia/eks/rollout-1-replica.txt)
  y [`rollout-3-replicas.txt`](evidencia/eks/rollout-3-replicas.txt): salida de
  `kubectl -n filtros get pods,svc,jobs -o wide` y del despachador en la quinta
  corrida de cada escenario. Con 3 réplicas cada trabajador quedó en un nodo
  distinto; las imágenes son las del commit `ead7c86` en ECR.
- **Apagado**. [`apagado.txt`](evidencia/eks/apagado.txt): `cluster.sh down`
  borró el namespace, el clúster y sus pilas, y su verificación final dio
  `Clúster: null · Pilas: [] · Nodos: [] · Discos: []`. Quedan ECR y el rol
  IAM, que no cobran por hora.
- **Gasto**. El clúster estuvo encendido 41 minutos, de 15:30 a 16:11. Con las
  tarifas de [`scripts/README.md`](../deploy/nube/scripts/README.md), aun
  contando los tres nodos durante toda la sesión, el gasto queda por debajo de
  0,40 USD (0,10 USD/h del plano de control y 0,1504 USD/h por nodo).
  <!-- PENDIENTE: captura de AWS Billing por servicio cuando se refleje el consumo, con los datos personales ocultos. -->

## Calidad de código con SonarQube

### Configuración

El análisis estático lo hace SonarQube Cloud, con el escáner oficial dentro
del flujo de Actions. La configuración está versionada en el repositorio:

- [`sonar-project.properties`](../sonar-project.properties) declara la
  organización, la clave del proyecto y qué se analiza: el motor
  (`motor/src`, `motor/bench`), el trabajador, el despachador, `deploy/` y los
  flujos de `.github/workflows`. Las pruebas de `motor/tests` se marcan como
  código de prueba y se excluyen las imágenes y el Markdown.
- [`.github/workflows/calidad.yml`](../.github/workflows/calidad.yml) corre el
  job `sonar` en cada pull request hacia `main` y en cada push a `main`. El
  analizador de C++ necesita saber cómo se compila cada archivo, así que el
  motor se compila con `build-wrapper`, que deja `compile_commands.json` y se
  pasa al escáner con `sonar.cfamily.compile-commands`.
- El token va en el secreto `SONAR_TOKEN` del repositorio y llega al paso
  solo como variable de entorno; no aparece en ningún archivo. Las acciones de
  SonarSource están fijadas a un commit (`@70bad23…`, v8.5.1) y no a una
  etiqueta movible.
- Un pull request desde un fork no recibe secretos: el job se salta en vez de
  fallar con un token vacío.

No se usa la aplicación de SonarQube del marketplace de GitHub, que no deja la
configuración en el repositorio.

### Primer análisis

El primer análisis completo de `main` (3 de diciembre de 2026) procesó 1694
líneas: 625 de C++, 530 de YAML, 253 de Python, 251 de shell y 25 de
Dockerfile. Encontró 21 hallazgos: 12 vulnerabilidades, 9 code smells, ningún
bug y ningún security hotspot.

| Regla | Severidad | Cantidad | Dónde |
|---|---|---:|---|
| `shell:S7688` usar `[[` en vez de `[` | Mayor | 9 | `motor/bench/*.sh` |
| `githubactions:S7637` acción sin fijar a un commit | Mayor | 5 | `desplegar.yml` |
| `pythonsecurity:S5131` XSS reflejado | Bloqueante | 1 | `trabajador/servidor.py` |
| `pythonsecurity:S8707` ruta tomada de la línea de órdenes | Mayor | 1 | `motor/bench/graficar.py` |
| `shell:S2612` permiso de escritura para todos | Mayor | 1 | `deploy/local/generar-lote.sh` |
| `githubactions:S8233` permiso de escritura a nivel del flujo | Mayor | 1 | `desplegar.yml` |
| `docker:S6471` la imagen corre como root | Menor | 1 | `deploy/local/Dockerfile.lote` |
| `python:S5332` HTTP sin cifrar | Menor | 1 | `trabajador/servidor.py` |
| `cppsecurity:S5145` inyección en el registro | Menor | 1 | `motor/src/main.cpp` |

Antes de ese análisis, el de la pull request que agregó la integración (#42)
ya había marcado dos veces `githubactions:S7637` en `calidad.yml`, que se
corrigieron en esa misma pull request fijando las acciones a un commit.

### Hallazgo corregido 1: XSS reflejado en el trabajador

`pythonsecurity:S5131`, bloqueante. El trabajador respondía los errores 404 y
400 repitiendo lo que mandaba el cliente: la ruta pedida y el nombre del
filtro desconocido. Una petición a `/<script>…</script>` devolvía ese texto
en el cuerpo. La respuesta es `text/plain`, pero un navegador que adivine el
tipo de contenido podría interpretarla como HTML.

Antes ([`servidor.py`](../trabajador/servidor.py) en `9259c01`):

```python
self.error(HTTPStatus.NOT_FOUND, "no existe " + ruta)
...
return self.error(HTTPStatus.NOT_FOUND, "no existe " + partes.path, cerrar=True)
...
return self.error(HTTPStatus.BAD_REQUEST, "filtro desconocido: " + f,
                  cerrar=True)
```

Después (#44):

```python
self.send_header("X-Content-Type-Options", "nosniff")   # en responder()
...
self.error(HTTPStatus.NOT_FOUND, "no existe la ruta pedida")
...
return self.error(HTTPStatus.NOT_FOUND, "no existe la ruta pedida", cerrar=True)
...
return self.error(HTTPStatus.BAD_REQUEST, "filtro desconocido; admitidos: "
                  + ", ".join(sorted(FILTROS_CONOCIDOS)), cerrar=True)
```

Los mensajes ya no contienen la entrada del cliente y toda respuesta prohíbe
que el navegador cambie el tipo de contenido. Los códigos de estado no
cambiaron, así que el despachador no se enteró. Se comprobó con la imagen
construida: `/readyz` responde 200, una ruta y un filtro con `<script>`
responden 404 y 400 sin repetir la entrada, y `gris` sobre la imagen de
prueba sale igual byte a byte a `motor/tests/datos/gris.pgm`.

### Hallazgo corregido 2: la imagen del lote corría como root

`docker:S6471`, menor. La imagen de `lote-init` no declaraba `USER`, así que
el contenedor corría como root con todas las capacidades por defecto de
Docker. Necesita root para una sola cosa: dejar el volumen del lote y la tabla
de mediciones escribibles para el uid 10001 del trabajador y el despachador.

Antes ([`Dockerfile.lote`](../deploy/local/Dockerfile.lote)):

```dockerfile
COPY deploy/local/generar-lote.sh /usr/local/bin/generar-lote.sh
# Corre como root a propósito: prepara el volumen y los permisos ...
ENTRYPOINT ["sh", "/usr/local/bin/generar-lote.sh"]
```

Después (#43):

```dockerfile
COPY deploy/local/generar-lote.sh /usr/local/bin/generar-lote.sh
RUN useradd --uid 10001 --no-create-home --shell /usr/sbin/nologin lote \
    && mkdir /datos && chown 10001:10001 /datos
USER 10001:10001
ENTRYPOINT ["sh", "/usr/local/bin/generar-lote.sh"]
```

```yaml
# docker-compose.yml, servicio lote-init
user: "0:0"
cap_drop: [ALL]
cap_add: [CHOWN, FOWNER, DAC_OVERRIDE]
security_opt:
  - no-new-privileges:true
```

La imagen ya no arranca como root. El root que hace falta queda pedido de
forma explícita en Compose y reducido a tres capacidades: `CHOWN` para
cambiar el dueño, `FOWNER` para el `chmod` de la tabla y `DAC_OVERRIDE` para
escribir en directorios de otro uid. Se comprobó con Compose desde un volumen
vacío: el lote salió completo (64 imágenes) y `entrada/` y `salida/` quedaron
del uid 10001.

### Evidencia

Los dos hallazgos abiertos en el primer análisis de `main`:

![Hallazgos S5131 y S6471 abiertos](evidencia/sonar-antes.png)

Los mismos dos, cerrados como *Fixed* en el análisis de `main` del 9 de
diciembre de 2026:

![Hallazgos S5131 y S6471 corregidos](evidencia/sonar-despues.png)

Tablero del proyecto tras ese análisis: 19 hallazgos abiertos.

![Tablero de SonarQube Cloud](evidencia/sonar-tablero.png)

El *quality gate* aparece como fallido por una sola condición: la cobertura
del código nuevo es 0 % y la puerta pide 80 %. El flujo no sube un informe de
cobertura, así que Sonar no tiene con qué medirla. Las condiciones de
confiabilidad, seguridad, mantenibilidad y duplicación del código nuevo
pasan.

### Lo que queda abierto

- `python:S5332` (HTTP sin cifrar) no se corrige: el enunciado fija el
  contrato del trabajador sobre HTTP dentro de la red de Compose o del
  clúster, sin exposición pública. Se descartó silenciarlo con `# NOSONAR`,
  porque eso esconde el hallazgo sin resolverlo.
- Los cinco `githubactions:S7637` y el `S8233` de `desplegar.yml`, el
  `S2612` de `generar-lote.sh`, los `S7688` y el `S8707` de los scripts de
  medición, y el `S5145` del motor siguen abiertos.
