# Despliegue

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
