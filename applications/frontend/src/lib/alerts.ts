import { Droplets, Flame, Thermometer, Wind, type LucideIcon } from "lucide-react"
import type { AlertMetric, SensorAlert } from "@/types"

export const RECENT_ALERT_THRESHOLD_DAYS = 7

const METRICS: Record<AlertMetric, { label: string; unit: string; icon: LucideIcon }> = {
  ambient_temp_c: { label: "Temperatura ambiente", unit: "°C", icon: Thermometer },
  ambient_humidity_pct: { label: "Umidade do ar", unit: "%", icon: Droplets },
  particulate_pct: { label: "Particulados", unit: "%", icon: Wind },
  panel_temp_c: { label: "Temperatura do painel", unit: "°C", icon: Flame },
}

export function alertMetric(alert: SensorAlert) {
  return METRICS[alert.metric] ?? { label: alert.metric, unit: "", icon: Flame }
}

function formatValue(value: number, unit: string): string {
  return `${value.toLocaleString("pt-BR", { maximumFractionDigits: 1 })}${unit}`
}

export function alertTitle(alert: SensorAlert): string {
  return `${alertMetric(alert).label} acima do limite`
}

export function alertDescription(alert: SensorAlert): string {
  const { unit } = alertMetric(alert)
  const peak = alert.peakValue > alert.value ? `, pico de ${formatValue(alert.peakValue, unit)}` : ""
  return `Chegou a ${formatValue(alert.value, unit)}${peak} (limite: ${formatValue(alert.threshold, unit)})`
}

export function isRecentAlert(alert: SensorAlert): boolean {
  const daysSinceAlert = (Date.now() - alert.timestamp.getTime()) / (1000 * 60 * 60 * 24)
  return daysSinceAlert < RECENT_ALERT_THRESHOLD_DAYS
}
