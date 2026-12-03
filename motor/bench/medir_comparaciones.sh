#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 1 ]; then
    echo "uso: bash bench/medir_comparaciones.sh <imagen.ppm>" >&2
    exit 2
fi

trabajo=$(mktemp -d)
trap 'rm -rf "$trabajo"' EXIT
./motor gris "$1" "$trabajo/gris.pgm" --secuencial
echo "filtro,hilos,repeticion,milisegundos" > "$trabajo/comparaciones.csv"
for filtro in histograma-privado histograma-compartido; do
    for hilos in 1 2 4 8; do
        OMP_DYNAMIC=FALSE OMP_NUM_THREADS="$hilos" ./arnes "$filtro" "$trabajo/gris.pgm" 5 >> "$trabajo/comparaciones.csv"
    done
done
for filtro in gaussiano gaussiano-directo; do
    OMP_DYNAMIC=FALSE OMP_NUM_THREADS=1 ./arnes "$filtro" "$trabajo/gris.pgm" 5 --secuencial >> "$trabajo/comparaciones.csv"
done
cp "$trabajo/comparaciones.csv" ../mediciones/comparaciones.csv
echo "escrito ../mediciones/comparaciones.csv"
