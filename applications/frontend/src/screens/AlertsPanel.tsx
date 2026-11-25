import { format } from "date-fns"
import { ptBR } from "date-fns/locale"
import { BellRing, Mail } from "lucide-react"
import { Badge } from "@/components/ui/badge"
import { Card, CardContent } from "@/components/ui/card"
import { alertDescription, alertMetric, alertTitle } from "@/lib/alerts"
import type { SensorAlert } from "@/types"

const DATE_FORMAT = "dd/MM/yyyy 'às' HH:mm"

export function AlertsPanel({ alerts }: { alerts: SensorAlert[] }) {
  return (
    <div>
      <h2 className="mb-3 flex items-center gap-2 text-sm font-medium text-muted-foreground">
        <BellRing className="size-4" /> Histórico de alertas
      </h2>
      {alerts.length === 0 ? (
        <Card className="border-dashed">
          <CardContent className="py-6 text-sm text-muted-foreground">
            Nenhum alerta disparado até o momento.
          </CardContent>
        </Card>
      ) : (
        <Card>
          <CardContent className="divide-y p-0">
            {alerts.map((alert) => {
              const Icon = alertMetric(alert).icon
              const active = alert.resolvedAt === null
              return (
                <div key={alert.id} className="flex flex-wrap items-center justify-between gap-x-4 gap-y-2 px-4 py-3">
                  <div className="flex min-w-0 items-center gap-3">
                    <div
                      className={`flex size-8 shrink-0 items-center justify-center rounded-lg ${active ? "bg-destructive/10" : "bg-muted"}`}
                    >
                      <Icon className={`size-4 ${active ? "text-destructive" : "text-muted-foreground"}`} />
                    </div>
                    <div className="min-w-0">
                      <p className="flex flex-wrap items-center gap-2 text-sm font-medium">
                        {alertTitle(alert)}
                        {active ? (
                          <Badge variant="destructive">Em andamento</Badge>
                        ) : (
                          <Badge variant="outline">Encerrado</Badge>
                        )}
                      </p>
                      <p className="text-xs text-muted-foreground">{alertDescription(alert)}</p>
                      <p className="text-xs text-muted-foreground">
                        {format(alert.timestamp, DATE_FORMAT, { locale: ptBR })}
                        {alert.resolvedAt && ` até ${format(alert.resolvedAt, "HH:mm", { locale: ptBR })}`}
                      </p>
                    </div>
                  </div>
                  <div className="flex items-center gap-1 text-xs text-muted-foreground">
                    <Mail className="size-3.5" />
                    {alert.emailTo ?? "sem e-mail (intervalo mínimo)"}
                  </div>
                </div>
              )
            })}
          </CardContent>
        </Card>
      )}
    </div>
  )
}
