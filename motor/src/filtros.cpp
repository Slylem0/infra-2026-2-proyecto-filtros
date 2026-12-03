#include "filtros.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <omp.h>
#include <stdexcept>

Imagen gris_secuencial(const Imagen& e) {
    if (e.canales != 3) throw std::runtime_error("gris espera una imagen de tres canales");
    Imagen s;
    s.ancho = e.ancho;
    s.alto = e.alto;
    s.canales = 1;
    s.datos.resize(static_cast<std::size_t>(e.ancho) * e.alto);
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            const double v = 0.299 * e.en(x, y, 0) + 0.587 * e.en(x, y, 1) + 0.114 * e.en(x, y, 2);
            s.poner(x, y, 0, redondear(v));
        }
    }
    return s;
}

Imagen gris_paralelo(const Imagen& e) {
    if (e.canales != 3) throw std::runtime_error("gris espera una imagen de tres canales");
    Imagen s;
    s.ancho = e.ancho;
    s.alto = e.alto;
    s.canales = 1;
    s.datos.resize(static_cast<std::size_t>(e.ancho) * e.alto);
    // Cada fila es independiente de las demás: no hay nada que compartir
    // entre hilos ni dependencias entre iteraciones.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            const double v = 0.299 * e.en(x, y, 0) + 0.587 * e.en(x, y, 1) + 0.114 * e.en(x, y, 2);
            s.poner(x, y, 0, redondear(v));
        }
    }
    return s;
}

namespace {

// El promedio de la vecindad de 3x3 de un canal, con las coordenadas
// recortadas al rectángulo de la imagen.
double promedio_vecindad(const Imagen& e, int x, int y, int c) {
    double suma = 0.0;
    for (int j = -1; j <= 1; ++j) {
        const int fila = recortar(y + j, e.alto);
        for (int i = -1; i <= 1; ++i) {
            suma += e.en(recortar(x + i, e.ancho), fila, c);
        }
    }
    return suma / 9.0;
}

}  // namespace

Imagen caja_secuencial(const Imagen& e) {
    Imagen s = e;
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                s.poner(x, y, c, redondear(promedio_vecindad(e, x, y, c)));
            }
        }
    }
    return s;
}

Imagen caja_paralelo(const Imagen& e) {
    Imagen s = e;
    // El ciclo externo recorre filas y el interno columnas, que es el orden
    // en que la imagen está en memoria. Repartir por filas deja a cada hilo
    // con una banda contigua.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                s.poner(x, y, c, redondear(promedio_vecindad(e, x, y, c)));
            }
        }
    }
    return s;
}

Imagen gaussiano_secuencial(const Imagen& e) {
    const int pesos[] = {1, 4, 6, 4, 1};
    std::vector<double> intermedia(e.datos.size());
    Imagen s = e;
    // Aplica el nucleo horizontal y guarda el resultado intermedio.
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                double suma = 0.0;
                for (int i = -2; i <= 2; ++i)
                    suma += pesos[i + 2] * static_cast<double>(e.en(recortar(x + i, e.ancho), y, c));
                intermedia[(static_cast<std::size_t>(y) * e.ancho + x) * e.canales + c] = suma / 16.0;
            }
        }
    }
    // Aplica el nucleo vertical y redondea el resultado.
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                double suma = 0.0;
                for (int j = -2; j <= 2; ++j) {
                    const int fila = recortar(y + j, e.alto);
                    suma += pesos[j + 2] * intermedia[(static_cast<std::size_t>(fila) * e.ancho + x) * e.canales + c];
                }
                s.poner(x, y, c, redondear(suma / 16.0));
            }
        }
    }
    return s;
}

Imagen gaussiano_directo(const Imagen& e) {
    const int pesos[] = {1, 4, 6, 4, 1};
    Imagen s = e;
    // Aplica el nucleo de 5x5 en una sola pasada.
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                double suma = 0.0;
                for (int j = -2; j <= 2; ++j)
                    for (int i = -2; i <= 2; ++i)
                        suma += pesos[i + 2] * pesos[j + 2] * static_cast<double>(
                            e.en(recortar(x + i, e.ancho), recortar(y + j, e.alto), c));
                s.poner(x, y, c, redondear(suma / 256.0));
            }
        }
    }
    return s;
}

Imagen gaussiano_paralelo(const Imagen& e) {
    const int pesos[] = {1, 4, 6, 4, 1};
    std::vector<double> intermedia(e.datos.size());
    Imagen s = e;
    // Reparte las filas de la pasada horizontal.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                double suma = 0.0;
                for (int i = -2; i <= 2; ++i)
                    suma += pesos[i + 2] * static_cast<double>(e.en(recortar(x + i, e.ancho), y, c));
                intermedia[(static_cast<std::size_t>(y) * e.ancho + x) * e.canales + c] = suma / 16.0;
            }
        }
    }
    // Reparte las filas de la pasada vertical.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            for (int c = 0; c < e.canales; ++c) {
                double suma = 0.0;
                for (int j = -2; j <= 2; ++j) {
                    const int fila = recortar(y + j, e.alto);
                    suma += pesos[j + 2] * intermedia[(static_cast<std::size_t>(fila) * e.ancho + x) * e.canales + c];
                }
                s.poner(x, y, c, redondear(suma / 16.0));
            }
        }
    }
    return s;
}

Imagen sobel_secuencial(const Imagen& e) {
    if (e.canales != 1) throw std::runtime_error("sobel espera una imagen de un canal");
    Imagen s;
    s.ancho = e.ancho;
    s.alto = e.alto;
    s.canales = 1;
    s.datos.resize(static_cast<std::size_t>(e.ancho) * e.alto);
    for (int y = 0; y < e.alto; ++y) {
        const int arriba = recortar(y - 1, e.alto);
        const int abajo = recortar(y + 1, e.alto);
        for (int x = 0; x < e.ancho; ++x) {
            const int izq = recortar(x - 1, e.ancho);
            const int der = recortar(x + 1, e.ancho);
            // La vecindad de 3x3 se lee una sola vez y con ella se calculan
            // las dos máscaras:
            //   gx = [-1 0 1; -2 0 2; -1 0 1]    gy = [-1 -2 -1; 0 0 0; 1 2 1]
            const int a = e.en(izq, arriba, 0), b = e.en(x, arriba, 0), c = e.en(der, arriba, 0);
            const int d = e.en(izq, y, 0), f = e.en(der, y, 0);
            const int g = e.en(izq, abajo, 0), h = e.en(x, abajo, 0), i = e.en(der, abajo, 0);
            const int gx = (c + 2 * f + i) - (a + 2 * d + g);
            const int gy = (g + 2 * h + i) - (a + 2 * b + c);
            // redondear satura en 255, que es el min(255, ...) del enunciado.
            const double magnitud = std::sqrt(static_cast<double>(gx * gx + gy * gy));
            s.poner(x, y, 0, redondear(magnitud));
        }
    }
    return s;
}

Imagen sobel_paralelo(const Imagen& e) {
    if (e.canales != 1) throw std::runtime_error("sobel espera una imagen de un canal");
    Imagen s;
    s.ancho = e.ancho;
    s.alto = e.alto;
    s.canales = 1;
    s.datos.resize(static_cast<std::size_t>(e.ancho) * e.alto);
    // Reparte las filas y calcula ambos gradientes.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        const int arriba = recortar(y - 1, e.alto);
        const int abajo = recortar(y + 1, e.alto);
        for (int x = 0; x < e.ancho; ++x) {
            const int izq = recortar(x - 1, e.ancho);
            const int der = recortar(x + 1, e.ancho);
            const int a = e.en(izq, arriba, 0), b = e.en(x, arriba, 0), c = e.en(der, arriba, 0);
            const int d = e.en(izq, y, 0), f = e.en(der, y, 0);
            const int g = e.en(izq, abajo, 0), h = e.en(x, abajo, 0), i = e.en(der, abajo, 0);
            const int gx = (c + 2 * f + i) - (a + 2 * d + g);
            const int gy = (g + 2 * h + i) - (a + 2 * b + c);
            const double magnitud = std::sqrt(static_cast<double>(gx * gx + gy * gy));
            s.poner(x, y, 0, redondear(magnitud));
        }
    }
    return s;
}

namespace {

// Cuenta los pixeles de cada intensidad.
Histograma histograma_secuencial(const Imagen& e) {
    if (e.canales != 1) throw std::runtime_error("histograma espera una imagen de un canal");
    Histograma histograma{};
    for (unsigned char pixel : e.datos) ++histograma[pixel];
    return histograma;
}

}  // namespace

Histograma histograma_paralelo(const Imagen& e) {
    if (e.canales != 1) throw std::runtime_error("histograma espera una imagen de un canal");
    // Reserva un histograma alineado para cada hilo.
    struct alignas(64) HistogramaHilo { Histograma valores{}; };
    std::vector<HistogramaHilo> privados(static_cast<std::size_t>(omp_get_max_threads()));
    #pragma omp parallel
    {
        Histograma& local = privados[static_cast<std::size_t>(omp_get_thread_num())].valores;
        #pragma omp for schedule(static)
        for (int y = 0; y < e.alto; ++y)
            for (int x = 0; x < e.ancho; ++x) ++local[e.en(x, y, 0)];
    }
    // Suma los histogramas privados.
    Histograma resultado{};
    for (const auto& privado : privados)
        for (std::size_t v = 0; v < resultado.size(); ++v) resultado[v] += privado.valores[v];
    return resultado;
}

Histograma histograma_compartido(const Imagen& e) {
    if (e.canales != 1) throw std::runtime_error("histograma espera una imagen de un canal");
    Histograma resultado{};
    // Actualiza los contadores compartidos con operaciones atomicas.
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < e.alto; ++y) {
        for (int x = 0; x < e.ancho; ++x) {
            const unsigned char pixel = e.en(x, y, 0);
            #pragma omp atomic update
            ++resultado[pixel];
        }
    }
    return resultado;
}

namespace {

Imagen ecualizar(const Imagen& e, const Histograma& histograma, bool paralelo) {
    Histograma acumulado{};
    std::uint64_t suma = 0;
    std::uint64_t minimo = 0;
    // Calcula la distribucion acumulada.
    for (std::size_t v = 0; v < histograma.size(); ++v) {
        suma += histograma[v];
        acumulado[v] = suma;
        if (minimo == 0 && suma != 0) minimo = suma;
    }
    Imagen salida = e;
    // Conserva la imagen uniforme cuando el denominador es cero.
    if (suma == minimo) return salida;
    // Aplica la transformacion de intensidades.
    #pragma omp parallel for schedule(static) if(paralelo)
    for (std::size_t i = 0; i < e.datos.size(); ++i) {
        const auto valor = acumulado[e.datos[i]] - minimo;
        salida.datos[i] = redondear(static_cast<double>(valor) * 255.0 / static_cast<double>(suma - minimo));
    }
    return salida;
}

int umbral_otsu(const Histograma& histograma, std::uint64_t total) {
    double suma_total = 0.0;
    for (std::size_t v = 0; v < histograma.size(); ++v)
        suma_total += static_cast<double>(v) * static_cast<double>(histograma[v]);

    std::uint64_t cantidad_fondo = 0;
    double suma_fondo = 0.0;
    double mejor_varianza = -1.0;
    int umbral = 0;
    // Busca el primer umbral con la mayor varianza entre clases.
    for (int t = 0; t < 255; ++t) {
        cantidad_fondo += histograma[t];
        suma_fondo += static_cast<double>(t) * static_cast<double>(histograma[t]);
        const std::uint64_t cantidad_objeto = total - cantidad_fondo;
        if (cantidad_fondo == 0 || cantidad_objeto == 0) continue;
        const double media_fondo = suma_fondo / static_cast<double>(cantidad_fondo);
        const double media_objeto = (suma_total - suma_fondo) / static_cast<double>(cantidad_objeto);
        const double diferencia = media_fondo - media_objeto;
        const double varianza = static_cast<double>(cantidad_fondo) * static_cast<double>(cantidad_objeto) *
                                diferencia * diferencia;
        if (varianza > mejor_varianza) {
            mejor_varianza = varianza;
            umbral = t;
        }
    }
    return umbral;
}

Imagen binarizar(const Imagen& e, int umbral, bool paralelo) {
    // Reserva la salida sin copiar los pixeles de entrada.
    Imagen salida;
    salida.ancho = e.ancho;
    salida.alto = e.alto;
    salida.canales = e.canales;
    salida.datos.resize(e.datos.size());
    // Binariza la imagen con el umbral seleccionado.
    #pragma omp parallel for schedule(static) if(paralelo)
    for (std::size_t i = 0; i < e.datos.size(); ++i)
        salida.datos[i] = e.datos[i] <= umbral ? 0 : 255;
    return salida;
}

}  // namespace

Imagen ecualizar_secuencial(const Imagen& e) {
    return ecualizar(e, histograma_secuencial(e), false);
}

Imagen ecualizar_paralelo(const Imagen& e) {
    return ecualizar(e, histograma_paralelo(e), true);
}

Imagen otsu_secuencial(const Imagen& e) {
    return binarizar(e, umbral_otsu(histograma_secuencial(e), e.datos.size()), false);
}

Imagen otsu_paralelo(const Imagen& e) {
    return binarizar(e, umbral_otsu(histograma_paralelo(e), e.datos.size()), true);
}
