from datetime import datetime

from pydantic import BaseModel


class InverterReadingOut(BaseModel):
    recorded_at: datetime
    source: str
    power_w: float | None = None
    dc_power_w: float | None = None
    daily_yield_wh: float | None = None
    total_yield_wh: float | None = None

    model_config = {"from_attributes": True}


class InverterReadingIn(BaseModel):
    timestamp: datetime | None = None
    power_w: float | None = None
    dc_power_w: float | None = None
    daily_yield_wh: float | None = None
    total_yield_wh: float | None = None
    internal_temp_c: float | None = None
    grid_frequency_hz: float | None = None
    status_code: int | None = None
    mppt1_voltage_v: float | None = None
    mppt1_current_a: float | None = None
    mppt2_voltage_v: float | None = None
    mppt2_current_a: float | None = None
    mppt3_voltage_v: float | None = None
    mppt3_current_a: float | None = None
    mppt4_voltage_v: float | None = None
    mppt4_current_a: float | None = None
