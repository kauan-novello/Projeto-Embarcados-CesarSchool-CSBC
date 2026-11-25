from datetime import datetime
from uuid import UUID

from pydantic import BaseModel, IPvAnyAddress


class ReadingIn(BaseModel):
    timestamp: datetime | None = None
    power_w: float | None = None
    panel_temp_c: float | None = None
    ambient_temp_c: float | None = None
    ambient_humidity_pct: float | None = None
    irradiance: float
    pressure_hpa: float | None = None
    particulate_pct: float | None = None
    pairing_mode: bool = False
    device_ip: IPvAnyAddress | None = None


class ReadingOut(BaseModel):
    id: UUID
    recorded_at: datetime
    power_w: float | None = None
    panel_temp_c: float | None = None
    ambient_temp_c: float | None = None
    ambient_humidity_pct: float | None = None
    irradiance: float
    pressure_hpa: float | None = None
    particulate_pct: float | None = None

    model_config = {"from_attributes": True}


class SensorAlertOut(BaseModel):
    id: UUID
    metric: str
    value: float
    peak_value: float
    threshold: float
    started_at: datetime
    resolved_at: datetime | None
    email_to: str | None
    notified: bool

    model_config = {"from_attributes": True}
