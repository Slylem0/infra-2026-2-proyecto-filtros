#include "filtros.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

int main() {
    Imagen entrada;
    entrada.ancho = 4;
    entrada.alto = 1;
    entrada.canales = 1;
    entrada.datos = {0, 0, 10, 20};
    // Comprueba la ecualizacion y la salida binaria.
    if (ecualizar_secuencial(entrada).datos != std::vector<unsigned char>({0, 0, 128, 255}) ||
        otsu_secuencial(entrada).datos != std::vector<unsigned char>({0, 0, 255, 255})) {
        std::cerr << "histograma, ecualizacion u otsu incorrectos\n";
        return 1;
    }

    // Comprueba el primer umbral cuando hay un empate.
    entrada.ancho = 3;
    entrada.datos = {0, 1, 2};
    if (otsu_secuencial(entrada).datos != std::vector<unsigned char>({0, 255, 255})) {
        std::cerr << "umbral de otsu incorrecto en empate\n";
        return 1;
    }

    // Comprueba las imagenes uniformes.
    entrada.datos = {42, 42, 42};
    if (ecualizar_secuencial(entrada).datos != entrada.datos ||
        otsu_secuencial(entrada).datos != std::vector<unsigned char>({255, 255, 255})) {
        std::cerr << "resultado incorrecto para una imagen uniforme\n";
        return 1;
    }
    entrada.datos = {0, 0, 0};
    if (otsu_secuencial(entrada).datos != entrada.datos) return 1;

    // Comprueba que se rechacen imagenes de color.
    entrada.canales = 3;
    try {
        otsu_secuencial(entrada);
        std::cerr << "otsu debe rechazar imagenes de color\n";
        return 1;
    } catch (const std::runtime_error&) {
    }
    try {
        ecualizar_secuencial(entrada);
        std::cerr << "ecualizacion debe rechazar imagenes de color\n";
        return 1;
    } catch (const std::runtime_error&) {
    }
    return 0;
}
