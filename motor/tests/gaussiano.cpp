#include "filtros.hpp"

#include <iostream>

int main() {
    Imagen entrada;
    entrada.ancho = 2;
    entrada.alto = 2;
    entrada.canales = 1;
    entrada.datos = {0, 64, 128, 255};
    // Comprueba los resultados esperados en una imagen en escala de grises.
    const std::vector<unsigned char> esperada = {66, 98, 122, 162};
    if (gaussiano_secuencial(entrada).datos != esperada ||
        gaussiano_directo(entrada).datos != esperada || gaussiano_paralelo(entrada).datos != esperada) {
        std::cerr << "gaussiano: salida distinta de la esperada\n";
        return 1;
    }
    // Comprueba los resultados esperados en una imagen de color.
    entrada.canales = 3;
    entrada.datos = {0, 64, 128, 64, 64, 128, 128, 64, 128, 255, 64, 128};
    const std::vector<unsigned char> color = {66, 64, 128, 98, 64, 128,
                                               122, 64, 128, 162, 64, 128};
    if (gaussiano_secuencial(entrada).datos != color || gaussiano_directo(entrada).datos != color ||
        gaussiano_paralelo(entrada).datos != color) {
        std::cerr << "gaussiano: salida de color distinta de la esperada\n";
        return 1;
    }
    return 0;
}
