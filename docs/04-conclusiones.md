# Conclusiones

## El servicio en local

### Lectura de las cifras

Con el lote de 64 imágenes de 1024x1024, la cadena
`gris,gaussiano,sobel,otsu`, concurrencia 8 y 2 hilos por trabajador, la
mediana de cuatro corridas fue de 2,490 s con un trabajador y de 0,663 s con
cuatro: 25,7 y 96,6 imágenes por segundo
([`servicio.csv`](../mediciones/servicio.csv),
[`deploy/local/README.md`](../deploy/local/README.md)). Cuatro trabajadores
dieron 3,76 veces el throughput de uno.

Esa ganancia sale del límite de CPU de cada réplica, no de que cada imagen se
procese más rápido. Cada trabajador tiene `cpus: 2`. Con uno solo, las 8
peticiones en vuelo se reparten 2 CPU aunque la máquina tenga 12 hilos
lógicos. Con cuatro, el límite conjunto sube a 8. El despachador no cambió
entre las dos corridas: solo cambió `--scale`, que es la propiedad que el
diseño busca.

El cociente de 3,76 no llega a 4. Con 4 réplicas de 2 hilos se piden 8 hilos
en una máquina de 6 núcleos físicos, y el reparto por DNS no fue parejo: cada
réplica recibió entre 10 y 25 imágenes por corrida, frente a las 16 de un
reparto ideal. No se midió cuánto aporta cada causa.

### Qué se intentó y no funcionó

- La primera tanda de mediciones se descartó completa. Mientras corría, otros
  procesos del mismo equipo subieron el promedio de carga de 1,9 a 3,8, y el
  tiempo de un trabajador pasó de 2,05 s a 2,45 s dentro de la misma tanda. La
  tanda válida se corrió con una regla fijada antes de empezar: cada corrida
  arranca solo cuando el uso de CPU está por debajo del 10 %.
- La primera corrida de Compose falló sin procesar ninguna imagen. El contexto
  de construcción del lote copiaba el binario `generar` compilado en el
  anfitrión, y en la imagen fallaba con `GLIBC_2.38 not found`. Solo pasa si
  alguien corre `make` antes de `docker compose`, que es justo el orden que
  sugiere el README. Se corrigió excluyendo los binarios del contexto (#39).
- El primer análisis de SonarQube se hizo con la edición Community en un
  contenedor local. No analiza C++, así que dejó fuera las 625 líneas del
  motor y encontró solo 2 hallazgos menores. Uno de ellos (`python:S5332`,
  HTTP sin cifrar) se silenció con `# NOSONAR`, y esa supresión se retiró
  antes de entregarla: esconder un hallazgo no es corregirlo. El análisis que
  vale es el de SonarQube Cloud en Actions, que sí cubre el C++ y encontró 21.

### Límites encontrados

- La máquina no era dedicada. Aun con la regla del 10 %, el tiempo de un
  trabajador subió de 2,099 s a 2,580 s entre la primera y la última corrida
  de la tanda válida, y no se identificó la causa.
- Los lotes de cuatro trabajadores duran entre 0,600 y 0,848 s. Con lotes tan
  cortos, cualquier costo fijo de la corrida y el ruido de la máquina pesan
  más en la cifra.
- La medición local corrió en un Ryzen 5 5600H y la del motor en un Ryzen 5
  5600G, así que las tablas de `motor.csv` y `servicio.csv` no se comparan
  entre sí.
- La columna `trabajadores` la declara quien lanza la corrida
  (`TRABAJADORES=`): el despachador no puede contar las réplicas detrás de una
  sola dirección. Una corrida con la etiqueta equivocada queda mal registrada
  sin que nada lo detecte.
- El *quality gate* de SonarQube falla por la cobertura del código nuevo
  (0 % frente a 80 %): el flujo no genera un informe de cobertura.

### Qué haríamos distinto

- Medir en una máquina sin otros procesos y con más corridas por escenario, o
  con un lote más grande, para que las corridas de cuatro trabajadores no
  duren menos de un segundo.
- Registrar en cada corrida cuántas imágenes atendió cada réplica, para medir
  el desbalance en vez de deducirlo de los registros.
- Correr SonarQube desde el primer pull request: el XSS del trabajador estuvo
  en `main` desde que se escribió el servidor hasta el primer análisis.
- Generar la cobertura de las pruebas y subirla a SonarQube, para que el
  *quality gate* mida algo en vez de fallar siempre.

## El servicio en AWS EKS

### Lectura de las cifras

Con el mismo lote, la misma cadena, concurrencia 8 y 2 hilos por réplica, la
mediana de cuatro corridas fue de 5,292 s con una réplica y de 2,038 s con
tres: 12,1 y 31,4 imágenes por segundo
([`servicio.csv`](../mediciones/servicio.csv),
[`03-despliegue.md`](03-despliegue.md#throughput)). Tres réplicas dieron 2,60
veces el throughput de una, una eficiencia de 0,87 por réplica.

Una réplica en EKS fue 2,1 veces más lenta que un trabajador local con el
mismo límite de 2 CPU (5,292 frente a 2,490 s). En un t3a.xlarge esas 2 vCPU
son los dos hilos de un solo núcleo físico, y cada imagen de 3 MiB cruza la
red del VPC en vez del puente de Docker. No se midió cuánto pesa cada causa.

### Más hilos por réplica o más réplicas

Para este lote, repartir entre réplicas escala mejor que dar más hilos a
cada una. En el motor, pasar la cadena de 2 a 4 y a 8 hilos llevó el speedup
de 1,73 a 2,88 y a 3,44, con eficiencias de 0,86, 0,72 y 0,43
([`02-motor.md`](02-motor.md)). Multiplicar las réplicas mantuvo la
eficiencia más alta: 0,94 con cuatro trabajadores en local (3,76 veces) y
0,87 con tres réplicas en EKS (2,60 veces). Las imágenes del lote son
independientes, así que más réplicas no comparten memoria ni sincronizan
entre sí, mientras que más hilos dentro de una imagen chocan con la parte
secuencial y el ancho de banda de memoria. Las dos series no son del todo
comparables: el motor se midió con una imagen de 4096x4096 y el servicio con
imágenes de 1024x1024.

### Qué se intentó y no funcionó

- El despliegue estaba preparado para GKE con Workload Identity Federation,
  pero nunca se cargaron los secretos y el flujo falló en cada push a `main`.
  Se migró a EKS con OIDC de GitHub, ECR y los mismos manifiestos, que no
  cambiaron: solo hizo falta una StorageClass gp3 con el driver EBS CSI.
- La primera ejecución de `oidc.sh` falló al crear la entrada de acceso del
  rol en EKS porque el rol recién creado aún no se había propagado en IAM. Se
  agregó un reintento.

### Límites encontrados

- Las corridas de EKS se lanzaron desde la máquina del operador con los
  mismos pasos del flujo, no desde Actions, porque el flujo y el rol OIDC
  solo admiten `main` y el cambio aún no estaba integrado.
- Cinco corridas por escenario y lotes de unos 2 s con tres réplicas: la
  quinta corrida con tres réplicas (2,616 s) se alejó un 28 % de la mediana.

### Qué haríamos distinto

- Integrar la configuración de la nube antes de la semana de entrega, para
  medir desde el flujo de Actions y no desde una máquina.
- Repetir la corrida de una réplica con 4 hilos y 4 CPU, y en otro tipo de
  nodo, para separar el efecto de la CPU del de la red.
