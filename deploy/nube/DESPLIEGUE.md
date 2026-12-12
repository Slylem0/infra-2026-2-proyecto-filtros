# Una sesión de medición en AWS EKS

## Antes de encender el clúster

Desde la raíz del repositorio, con las [herramientas y variables](scripts/README.md)
preparadas, compruebe la cuenta. Si se desean alertas, exporte antes
`BUDGET_EMAIL` y `BUDGET_USD`.

```bash
cd deploy/nube/scripts
export AWS_REGION=us-east-1 EKS_CLUSTER=filtros
aws sts get-caller-identity
./bootstrap.sh
./oidc.sh
```

Ejecute aparte los comandos que imprime el último script con una sesión de
GitHub autorizada. El secreto es `AWS_ROLE_ARN` y las variables son
`AWS_REGION` y `EKS_CLUSTER`. La confianza exige el repositorio exacto y
`refs/heads/main`. El flujo no usa un environment de GitHub.

Lance **Actions → desplegar → Run workflow** en main. Compruebe que pasan
las pruebas, se publican las imágenes y aparece el aviso de clúster ausente.
Así la primera compilación no consume tiempo de EKS.

## Durante la sesión

```bash
./cluster.sh up
./oidc.sh
aws eks update-kubeconfig --region "$AWS_REGION" --name "$EKS_CLUSTER"
kubectl get nodes
kubectl get storageclass
```

Espere a que los tres nodos estén listos y gp3 sea la clase predeterminada.
La entrada de acceso del rol puede tardar en propagarse. El flujo edita
solo el namespace `filtros`. Mantenga el mismo commit en main durante las
dos series. Ejecute el flujo manual con `replicas=1` y luego con `replicas=3`.
Alterne los escenarios hasta completar cinco corridas de cada uno, esperando
el final de cada ejecución. No publique cambios mientras mide.

```bash
kubectl -n filtros rollout status deployment/trabajador
kubectl -n filtros get pods,svc,jobs -o wide
kubectl -n filtros get pvc
kubectl -n filtros logs job/despachador -c despachador
```

Guarde la captura, el SHA y la fila CSV de cada ejecución antes de repetir.
El resumen de Actions también conserva la salida. Confirme 64 imágenes y
concurrencia 8. Si falla la preparación, consulte los logs con `-c lote` y
los eventos con `kubectl -n filtros get events --sort-by=.metadata.creationTimestamp`.

## Al terminar, incluso si falla la medición

```bash
./cluster.sh down
./cluster.sh status
```

Guarde la salida y compruebe en EC2 que no quedan instancias, discos ni
balanceadores de la sesión. Eliminar solo el Deployment deja el clúster
facturando. Revise Billing por servicio y región cuando se refleje el consumo
y guarde la captura con los datos personales ocultos.
