#!/usr/bin/env bash
set -euo pipefail
export AWS_REGION=${AWS_REGION:-us-east-1} AWS_PAGER=""
EKS_CLUSTER=${EKS_CLUSTER:-filtros}
[[ $EKS_CLUSTER =~ ^[a-zA-Z][a-zA-Z0-9-]*$ && $AWS_REGION =~ ^[a-z]+-[a-z]+-[0-9]+$ ]] || exit 2
cuenta=$(aws sts get-caller-identity --query Account --output text)
echo "Cuenta $cuenta · $AWS_REGION · $EKS_CLUSTER" >&2

# Solo la excepción esperada significa ausencia. Propagar errores de red e IAM.
existe() {
    local error=$1 respuesta
    shift
    if respuesta=$(aws "$@" --output json 2>&1); then
        echo "$respuesta"
    elif [[ $respuesta == *"($error)"* ]]; then
        echo null
    else
        echo "$respuesta" >&2
        return 1
    fi
}
cluster() {
    existe ResourceNotFoundException eks describe-cluster --name "$EKS_CLUSTER" --query cluster
}
