#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -ne 2 ] || { [ "$1" != antes ] && [ "$1" != despues ]; }; then
    echo "uso: bash bench/medir_localidad.sh <antes|despues> <imagen.pgm>" >&2
    exit 2
fi

etapa="$1"
imagen="$2"
salida="../mediciones/localidad-$etapa.csv"
perfil="../mediciones/perfilado-$etapa.md"
if [ -e "$salida" ] || [ -e "$perfil" ]; then
    echo "ya existen resultados para $etapa" >&2
    exit 1
fi
trabajo=$(mktemp -d)
trap 'rm -rf "$trabajo"' EXIT

echo "filtro,hilos,repeticion,milisegundos" > "$trabajo/datos.csv"
for hilos in 1 2 4 8; do
    OMP_DYNAMIC=FALSE OMP_NUM_THREADS="$hilos" ./arnes otsu "$imagen" 5 >> "$trabajo/datos.csv"
done

# Registra tiempo y memoria del proceso con la misma carga en cada etapa.
LC_ALL=C /usr/bin/time -v -o "$trabajo/perfil.txt" env OMP_DYNAMIC=FALSE OMP_NUM_THREADS=8 ./arnes otsu "$imagen" 50 > /dev/null 2> "$trabajo/resumen.txt"
cp "$trabajo/datos.csv" "$salida"
cp "$trabajo/perfil.txt" "$perfil"
echo "escritos $salida y $perfil"
