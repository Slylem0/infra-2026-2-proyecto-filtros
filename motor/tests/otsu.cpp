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
        ecualizar_paralelo(entrada).datos != std::vector<unsigned char>({0, 0, 128, 255}) ||
        otsu_secuencial(entrada).datos != std::vector<unsigned char>({0, 0, 255, 255}) ||
        otsu_paralelo(entrada).datos != std::vector<unsigned char>({0, 0, 255, 255})) {
        std::cerr << "histograma, ecualizacion u otsu incorrectos\n";
        return 1;
    }

    // Comprueba el primer umbral cuando hay un empate.
    entrada.ancho = 3;
    entrada.datos = {0, 1, 2};
    if (otsu_secuencial(entrada).datos != std::vector<unsigned char>({0, 255, 255}) ||
        otsu_paralelo(entrada).datos != std::vector<unsigned char>({0, 255, 255})) {
        std::cerr << "umbral de otsu incorrecto en empate\n";
        return 1;
    }

    // Comprueba las imagenes uniformes.
    entrada.datos = {42, 42, 42};
    if (ecualizar_secuencial(entrada).datos != entrada.datos ||
        ecualizar_paralelo(entrada).datos != entrada.datos ||
        otsu_secuencial(entrada).datos != std::vector<unsigned char>({255, 255, 255}) ||
        otsu_paralelo(entrada).datos != std::vector<unsigned char>({255, 255, 255})) {
        std::cerr << "resultado incorrecto para una imagen uniforme\n";
        return 1;
    }
    entrada.datos = {0, 0, 0};
    if (otsu_secuencial(entrada).datos != entrada.datos || otsu_paralelo(entrada).datos != entrada.datos) return 1;

    // Comprueba los 256 contadores de ambas versiones.
    entrada.ancho = 257;
    entrada.alto = 17;
    entrada.datos.resize(static_cast<std::size_t>(entrada.ancho) * entrada.alto);
    Histograma esperado{};
    for (std::size_t i = 0; i < entrada.datos.size(); ++i) {
        entrada.datos[i] = static_cast<unsigned char>((i * 37 + i / 7) % 256);
        ++esperado[entrada.datos[i]];
    }
    if (histograma_paralelo(entrada) != esperado || histograma_compartido(entrada) != esperado ||
        ecualizar_paralelo(entrada).datos != ecualizar_secuencial(entrada).datos ||
        otsu_paralelo(entrada).datos != otsu_secuencial(entrada).datos) {
        std::cerr << "resultado paralelo distinto del secuencial\n";
        return 1;
    }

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
