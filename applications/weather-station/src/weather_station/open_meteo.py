import logging
from dataclasses import dataclass
from datetime import UTC, datetime, timedelta

import httpx

logger = logging.getLogger(__name__)

FORECAST_URL = "https://api.open-meteo.com/v1/forecast"
AIR_QUALITY_URL = "https://air-quality-api.open-meteo.com/v1/air-quality"
HOURLY_VARIABLES = "shortwave_radiation,temperature_2m,relative_humidity_2m,surface_pressure"


@dataclass(frozen=True)
class HourlyWeather:
    hour_start: datetime
    irradiance_w_m2: float
    air_temp_c: float
    humidity_pct: float
    pressure_hpa: float
    pm25_ug_m3: float | None = None


def fetch_pm25_by_hour(client: httpx.Client, latitude: float, longitude: float) -> dict[datetime, float]:
    try:
        response = client.get(
            AIR_QUALITY_URL,
            params={
                "latitude": latitude,
                "longitude": longitude,
                "hourly": "pm2_5",
                "timezone": "UTC",
                "past_days": 1,
                "forecast_days": 1,
            },
            timeout=30,
        )
        response.raise_for_status()
        hourly = response.json()["hourly"]
        return {
            datetime.fromisoformat(t).replace(tzinfo=UTC): float(v)
            for t, v in zip(hourly["time"], hourly["pm2_5"], strict=True)
            if v is not None
        }
    except (httpx.HTTPError, KeyError, ValueError, TypeError):
        logger.warning("air quality unavailable, publishing without particulates", exc_info=True)
        return {}


def fetch_closed_hours(
    client: httpx.Client, latitude: float, longitude: float, now: datetime
) -> list[HourlyWeather]:
    response = client.get(
        FORECAST_URL,
        params={
            "latitude": latitude,
            "longitude": longitude,
            "hourly": HOURLY_VARIABLES,
            "timezone": "UTC",
            "past_days": 1,
            "forecast_days": 1,
        },
        timeout=30,
    )
    response.raise_for_status()
    hourly = response.json()["hourly"]
    ends = [datetime.fromisoformat(t).replace(tzinfo=UTC) for t in hourly["time"]]
    pm25 = fetch_pm25_by_hour(client, latitude, longitude)
    return [
        HourlyWeather(
            hour_start=end - timedelta(hours=1),
            irradiance_w_m2=float(hourly["shortwave_radiation"][i]),
            air_temp_c=float(hourly["temperature_2m"][i]),
            humidity_pct=float(hourly["relative_humidity_2m"][i]),
            pressure_hpa=float(hourly["surface_pressure"][i]),
            pm25_ug_m3=pm25.get(end),
        )
        for i, end in enumerate(ends)
        if end <= now
    ]
