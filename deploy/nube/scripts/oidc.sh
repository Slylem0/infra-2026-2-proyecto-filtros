#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# shellcheck source-path=SCRIPTDIR
source ./comun.sh
repo=${GITHUB_REPOSITORY:-Slylem0/infra-2026-2-proyecto-filtros}
rol=${ROLE_NAME:-filtros-main}
[[ $repo =~ ^[a-zA-Z0-9_.-]+/[a-zA-Z0-9_.-]+$ ]] || exit 2
host=token.actions.githubusercontent.com
iam="arn:aws:iam::$cuenta"
proveedor="$iam:oidc-provider/$host"
arn="$iam:role/$rol"
actual=$(existe NoSuchEntity iam get-open-id-connect-provider --open-id-connect-provider-arn "$proveedor")
if [[ $actual == null ]]; then
    aws iam create-open-id-connect-provider --url "https://$host" --client-id-list sts.amazonaws.com
elif ! jq -e '.ClientIDList | index("sts.amazonaws.com")' <<<"$actual" >/dev/null; then
    echo "El proveedor compartido no admite sts.amazonaws.com" >&2
    exit 1
fi
# GitHub puede emitir el sub con los ID inmutables del dueño y del repositorio
# (repo:dueño@id/repo@id:...). Se admiten las dos formas, siempre solo main.
subs=$(jq -cn --arg r "repo:$repo" '[$r + ":ref:refs/heads/main"]')
if prefijo=$(gh api "repos/$repo/actions/oidc/customization/sub" \
        --jq 'select(.use_immutable_subject) | .sub_claim_prefix' 2>/dev/null) && [[ -n $prefijo ]]; then
    subs=$(jq -c --arg p "$prefijo" '. + [$p + ":ref:refs/heads/main"] | unique' <<<"$subs")
else
    echo "No se pudo leer el formato del sub en GitHub; se usa repo:$repo." >&2
fi
trust=$(jq -cn --arg p "$proveedor" --arg h "$host" --argjson subs "$subs" '{
  Version:"2012-10-17",Statement:[{Effect:"Allow",Principal:{Federated:$p},
  Action:"sts:AssumeRoleWithWebIdentity",Condition:{StringEquals:{
  ($h + ":aud"):"sts.amazonaws.com",($h + ":sub"):$subs}}}]}')
actual=$(existe NoSuchEntity iam get-role --role-name "$rol")
if [[ $actual == null ]]; then
    aws iam create-role --role-name "$rol" --assume-role-policy-document "$trust"
    aws iam wait role-exists --role-name "$rol"
else
    aws iam update-assume-role-policy --role-name "$rol" --policy-document "$trust"
fi
base="arn:aws:ecr:$AWS_REGION:$cuenta:repository"
aws iam put-role-policy --role-name "$rol" --policy-name filtros --policy-document "$(cat <<JSON
{"Version":"2012-10-17","Statement":[
 {"Effect":"Allow","Action":"ecr:GetAuthorizationToken","Resource":"*"},
 {"Effect":"Allow","Action":["ecr:DescribeImages","ecr:BatchCheckLayerAvailability","ecr:InitiateLayerUpload",
 "ecr:UploadLayerPart","ecr:CompleteLayerUpload","ecr:PutImage","ecr:BatchGetImage"],
 "Resource":["$base/trabajador","$base/despachador"]},
 {"Effect":"Allow","Action":"eks:DescribeCluster","Resource":"arn:aws:eks:$AWS_REGION:$cuenta:cluster/$EKS_CLUSTER"}]}
JSON
)"
estado=$(cluster)
if [[ $estado == null ]]; then
    echo "Repita oidc.sh después de cluster.sh up para habilitar el acceso."
else
    args=(--cluster-name "$EKS_CLUSTER" --principal-arn "$arn")
    entrada=$(existe ResourceNotFoundException eks describe-access-entry "${args[@]}")
    if [[ $entrada == null ]]; then
        # Un rol recién creado tarda unos segundos en ser válido para EKS.
        for intento in {1..12}; do
            if error=$(aws eks create-access-entry "${args[@]}" 2>&1); then
                break
            elif [[ $error == *"(InvalidParameterException)"* && $intento -lt 12 ]]; then
                echo "Esperando a que IAM propague $rol ($intento/12)" >&2
                sleep 5
            else
                echo "$error" >&2
                exit 1
            fi
        done
    fi
    aws eks associate-access-policy "${args[@]}" \
        --policy-arn arn:aws:eks::aws:cluster-access-policy/AmazonEKSEditPolicy \
        --access-scope type=namespace,namespaces=filtros
fi
cat <<FIN
Para configurar GitHub (ejecutar aparte):
gh secret set AWS_ROLE_ARN --repo $repo --body '$arn'
gh variable set AWS_REGION --repo $repo --body '$AWS_REGION'
gh variable set EKS_CLUSTER --repo $repo --body '$EKS_CLUSTER'
FIN
