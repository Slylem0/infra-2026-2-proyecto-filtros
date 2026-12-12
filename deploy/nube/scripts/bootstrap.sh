#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# shellcheck source-path=SCRIPTDIR
source ./comun.sh

for repo in trabajador despachador; do
    echo "Preparando ECR: $repo"
    actual=$(existe RepositoryNotFoundException ecr describe-repositories --repository-names "$repo")
    if [[ $actual == null ]]; then
        aws ecr create-repository --repository-name "$repo" --image-tag-mutability IMMUTABLE
    else
        aws ecr put-image-tag-mutability --repository-name "$repo" --image-tag-mutability IMMUTABLE
    fi
    aws ecr put-lifecycle-policy --repository-name "$repo" --lifecycle-policy-text '{
      "rules":[{"rulePriority":1,"selection":{"tagStatus":"any","countType":"imageCountMoreThan","countNumber":10},
                "action":{"type":"expire"}}]}'
done

if [[ -z ${BUDGET_EMAIL:-} ]]; then
    echo "Sin BUDGET_EMAIL, se omite AWS Budgets."
    exit 0
fi
: "${BUDGET_USD:?Indique el límite mensual en USD}"
nombre=${BUDGET_NAME:-filtros-mensual}
presupuesto=$(jq -n --arg n "$nombre" --arg usd "$BUDGET_USD" '{
  BudgetName:$n,BudgetLimit:{Amount:$usd,Unit:"USD"},TimeUnit:"MONTHLY",BudgetType:"COST"}')
alertas=$(jq -n --arg email "$BUDGET_EMAIL" '[80,100] | map({
  Notification:{NotificationType:"ACTUAL",ComparisonOperator:"GREATER_THAN",Threshold:.,ThresholdType:"PERCENTAGE"},
  Subscribers:[{SubscriptionType:"EMAIL",Address:$email}]})')
actual=$(existe NotFoundException budgets describe-budget --account-id "$cuenta" --budget-name "$nombre")
if [[ $actual == null ]]; then
    aws budgets create-budget --account-id "$cuenta" --budget "$presupuesto" --notifications-with-subscribers "$alertas"
else
    aws budgets update-budget --account-id "$cuenta" --new-budget "$presupuesto"
    for umbral in 80 100; do
        aviso=$(jq -c --argjson t "$umbral" '.[]|select(.Notification.Threshold==$t).Notification' <<<"$alertas")
        destinatarios=$(aws budgets describe-subscribers-for-notification --account-id "$cuenta" \
            --budget-name "$nombre" --notification "$aviso" --output json)
        if ! jq -e --arg e "$BUDGET_EMAIL" 'any(.Subscribers[]; .Address==$e)' <<<"$destinatarios" >/dev/null; then
            echo "Revise los destinatarios de $nombre ($umbral %). No se sustituyen automáticamente." >&2
            exit 1
        fi
    done
fi
echo "Presupuesto mensual $nombre con avisos al 80 % y al 100 %."
