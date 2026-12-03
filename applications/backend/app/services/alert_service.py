import logging
import threading
from dataclasses import dataclass
from datetime import UTC, datetime, timedelta
from zoneinfo import ZoneInfo

from sqlalchemy.orm import Session

from app.core.config import settings
from app.core.email import send_email
from app.models.pv_system import PVSystem
from app.models.sensor_alert import SensorAlert
from app.models.sensor_reading import SensorReading

logger = logging.getLogger(__name__)

LOCAL_TZ = ZoneInfo("America/Recife")


@dataclass(frozen=True)
class AlertRule:
    metric: str
    label: str
    unit: str
    threshold: float
    hysteresis: float


@dataclass(frozen=True)
class AlertNotification:
    to: str
    subject: str
    body: str


def alert_rules() -> list[AlertRule]:
    return [
        AlertRule(
            "ambient_temp_c",
            "Temperatura ambiente",
            "°C",
            settings.alert_ambient_temp_c,
            settings.alert_ambient_temp_hysteresis_c,
        ),
        AlertRule(
            "ambient_humidity_pct",
            "Umidade do ar",
            "%",
            settings.alert_humidity_pct,
            settings.alert_humidity_hysteresis_pct,
        ),
        AlertRule(
            "particulate_pct",
            "Particulados",
            "%",
            settings.alert_particulate_pct,
            settings.alert_particulate_hysteresis_pct,
        ),
        AlertRule(
            "panel_temp_c",
            "Temperatura do painel",
            "°C",
            settings.alert_panel_temp_c,
            settings.alert_panel_temp_hysteresis_c,
        ),
    ]


def _aware(moment: datetime) -> datetime:
    return moment if moment.tzinfo is not None else moment.replace(tzinfo=UTC)


def _open_episode(db: Session, *, system: PVSystem, metric: str) -> SensorAlert | None:
    return (
        db.query(SensorAlert)
        .filter(
            SensorAlert.system_id == system.id,
            SensorAlert.metric == metric,
            SensorAlert.resolved_at.is_(None),
        )
        .order_by(SensorAlert.started_at.desc())
        .first()
    )


def _last_notified_at(db: Session, *, system: PVSystem, metric: str) -> datetime | None:
    last = (
        db.query(SensorAlert)
        .filter(
            SensorAlert.system_id == system.id,
            SensorAlert.metric == metric,
            SensorAlert.notified.is_(True),
        )
        .order_by(SensorAlert.started_at.desc())
        .first()
    )
    return _aware(last.started_at) if last else None


def _fmt(value: float) -> str:
    return f"{value:.1f}".replace(".", ",")


def _build_notification(
    *, to: str, system: PVSystem, rule: AlertRule, value: float, at: datetime
) -> AlertNotification:
    local = at.astimezone(LOCAL_TZ).strftime("%d/%m/%Y às %H:%M")
    return AlertNotification(
        to=to,
        subject=f"[SolarSense] {rule.label} acima do limite em {system.name}",
        body=(
            f"{rule.label} em '{system.name}' chegou a {_fmt(value)} {rule.unit} em {local}, "
            f"acima do limite de {_fmt(rule.threshold)} {rule.unit}.\n\n"
            f"O alerta se encerra quando o valor voltar abaixo de "
            f"{_fmt(rule.threshold - rule.hysteresis)} {rule.unit}. "
            f"Novos e-mails deste tipo só são enviados após {settings.alert_cooldown_min} min."
        ),
    )


def evaluate_alerts(db: Session, *, system: PVSystem, reading: SensorReading) -> list[AlertNotification]:
    at = _aware(reading.recorded_at)
    cooldown = timedelta(minutes=settings.alert_cooldown_min)
    notifications: list[AlertNotification] = []

    for rule in alert_rules():
        value = getattr(reading, rule.metric)
        if value is None:
            continue

        episode = _open_episode(db, system=system, metric=rule.metric)
        if episode is not None:
            if value < rule.threshold - rule.hysteresis:
                episode.resolved_at = at
            elif value > episode.peak_value:
                episode.peak_value = value
            continue

        if value <= rule.threshold:
            continue

        last_notified = _last_notified_at(db, system=system, metric=rule.metric)
        should_notify = last_notified is None or at - last_notified >= cooldown
        email_to = system.owner.email if should_notify else None
        db.add(
            SensorAlert(
                system_id=system.id,
                metric=rule.metric,
                value=value,
                peak_value=value,
                threshold=rule.threshold,
                started_at=at,
                email_to=email_to,
                notified=should_notify,
            )
        )
        db.flush()
        if email_to:
            notifications.append(
                _build_notification(to=email_to, system=system, rule=rule, value=value, at=at)
            )

    return notifications


def _deliver(notification: AlertNotification) -> None:
    try:
        send_email(to=notification.to, subject=notification.subject, body=notification.body)
    except Exception:
        logger.exception("Failed to send alert email to %s", notification.to)


def dispatch(notifications: list[AlertNotification]) -> None:
    for notification in notifications:
        threading.Thread(target=_deliver, args=(notification,), daemon=True).start()


def list_alerts(db: Session, *, system: PVSystem) -> list[SensorAlert]:
    return (
        db.query(SensorAlert)
        .filter(SensorAlert.system_id == system.id)
        .order_by(SensorAlert.started_at.desc())
        .all()
    )
