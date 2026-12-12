# Informe

- [Arquitectura del servicio](./01-arquitectura.md)
- [El motor: filtros, paralelización y mediciones](./02-motor.md)
- [Despliegue](./03-despliegue.md)
- [Conclusiones](./04-conclusiones.md)

## Criterios de la rúbrica

| Criterio | Archivo y sección |
|---|---|
| Corrección de los filtros nuevos | [02-motor.md · Filtros implementados](./02-motor.md#filtros-implementados) y [Pruebas de corrección](./02-motor.md#pruebas-de-corrección) |
| Paralelización con OpenMP | [02-motor.md · Paralelización con OpenMP](./02-motor.md#paralelización-con-openmp) |
| Instrumentación y análisis | [02-motor.md · Medición del rendimiento](./02-motor.md#medición-del-rendimiento) y [Perfilado y optimización de localidad](./02-motor.md#perfilado-y-optimización-de-localidad) |
| Separación de componentes y despliegue local | [01-arquitectura.md · Componentes](./01-arquitectura.md#componentes), [Comparación de los dos despliegues](./01-arquitectura.md#comparación-de-los-dos-despliegues) y [04-conclusiones.md · El servicio en local](./04-conclusiones.md#el-servicio-en-local) |
| Despliegue en la nube con Kubernetes | [03-despliegue.md · Despliegue en AWS con EKS](./03-despliegue.md#despliegue-en-aws-con-eks) |
| Automatización y calidad de código | [03-despliegue.md · Automatización con GitHub Actions](./03-despliegue.md#automatización-con-github-actions) y [Calidad de código con SonarQube](./03-despliegue.md#calidad-de-código-con-sonarqube) |
| Informe y conclusiones | [04-conclusiones.md · Lectura de las cifras](./04-conclusiones.md#lectura-de-las-cifras), [Límites encontrados](./04-conclusiones.md#límites-encontrados) y [Qué haríamos distinto](./04-conclusiones.md#qué-haríamos-distinto) |
