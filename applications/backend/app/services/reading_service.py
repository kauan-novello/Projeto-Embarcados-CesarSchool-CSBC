from datetime import UTC, datetime

from sqlalchemy.orm import Session

from app.models.pv_system import PVSystem, SystemStatus
from app.models.sensor_reading import SensorReading
from app.schemas.reading import ReadingIn
from app.services import alert_service


def ingest_reading(db: Session, *, system: PVSystem, payload: ReadingIn) -> SensorReading:
    reading = SensorReading(
        system_id=system.id,
        recorded_at=payload.timestamp or datetime.now(UTC),
        power_w=payload.power_w,
        panel_temp_c=payload.panel_temp_c,
        ambient_temp_c=payload.ambient_temp_c,
        ambient_humidity_pct=payload.ambient_humidity_pct,
        irradiance=payload.irradiance,
        pressure_hpa=payload.pressure_hpa,
        particulate_pct=payload.particulate_pct,
    )
    db.add(reading)

    if system.status == SystemStatus.AWAITING_PAIRING:
        system.status = SystemStatus.ONLINE_UNTRAINED

    db.flush()
    notifications = alert_service.evaluate_alerts(db, system=system, reading=reading)

    db.commit()
    db.refresh(reading)
    alert_service.dispatch(notifications)
    return reading


def list_readings(db: Session, *, system: PVSystem, start: datetime, end: datetime) -> list[SensorReading]:
    return (
        db.query(SensorReading)
        .filter(
            SensorReading.system_id == system.id,
            SensorReading.recorded_at >= start,
            SensorReading.recorded_at <= end,
        )
        .order_by(SensorReading.recorded_at)
        .all()
    )


def get_latest_reading(db: Session, *, system: PVSystem) -> SensorReading | None:
    return (
        db.query(SensorReading)
        .filter(SensorReading.system_id == system.id)
        .order_by(SensorReading.recorded_at.desc())
        .first()
    )
