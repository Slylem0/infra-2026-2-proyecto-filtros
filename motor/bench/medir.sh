#!/usr/bin/env bash
# Corre el arnés para 1, 2, 4 y 8 hilos sobre la imagen de medición y deja
# la tabla en mediciones/motor.csv.
#
#   bash bench/medir.sh imagen.ppm gris caja
set -euo pipefail

if [ $# -lt 2 ]; then
    echo "uso: bash bench/medir.sh <imagen.ppm> <filtro> [filtro...]" >&2
    exit 2
fi

imagen="$1"
shift
salida="../mediciones/motor.csv"
repeticiones=5
trabajo=$(mktemp -d)
trap 'rm -rf "$trabajo"' EXIT

# Prepara la entrada en grises fuera de las mediciones.
./motor gris "$imagen" "$trabajo/gris.pgm" --secuencial

echo "filtro,hilos,repeticion,milisegundos" > "$trabajo/motor.csv"
for filtro in "$@"; do
    entrada="$trabajo/gris.pgm"
    if [ "$filtro" = "cadena" ] || [ "$filtro" = "gris" ]; then entrada="$imagen"; fi
    for hilos in 1 2 4 8; do
        OMP_DYNAMIC=FALSE OMP_NUM_THREADS="$hilos" ./arnes "$filtro" "$entrada" "$repeticiones" >> "$trabajo/motor.csv"
    done
done

cp "$trabajo/motor.csv" "$salida"
echo "escrito $salida con $(( $(wc -l < "$salida") - 1 )) filas"
