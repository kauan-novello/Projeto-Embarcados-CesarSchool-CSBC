from datetime import UTC, datetime, timedelta
from uuid import UUID

import pytest

from app.core import email as email_module
from app.core.config import settings
from app.models.pv_system import PVSystem
from app.schemas.reading import ReadingIn
from app.services import alert_service
from app.services.reading_service import ingest_reading
from tests.helpers import signup_and_create_system

T0 = datetime(2026, 11, 25, 13, 0, tzinfo=UTC)


@pytest.fixture()
def system(client, db_session):
    created = signup_and_create_system(client, "dono@example.com")
    return db_session.get(PVSystem, UUID(created["id"]))


def send(db_session, system, minutes: float, **fields):
    at = T0 + timedelta(minutes=minutes)
    payload = ReadingIn.model_validate({"irradiance": 50, "timestamp": at, **fields})
    ingest_reading(db_session, system=system, payload=payload)


def alerts(client, system):
    return client.get(f"/systems/{system.id}/alerts").json()


def test_reading_above_limit_opens_episode_and_emails_owner(client, db_session, system, sent_emails):
    send(db_session, system, 0, ambient_temp_c=41.3)

    [alert] = alerts(client, system)
    assert alert["metric"] == "ambient_temp_c"
    assert alert["value"] == 41.3
    assert alert["threshold"] == 40.0
    assert alert["resolved_at"] is None
    assert alert["notified"] is True
    assert alert["email_to"] == "dono@example.com"
    assert len(sent_emails) == 1
    assert sent_emails[0].to == "dono@example.com"
    assert "Temperatura ambiente" in sent_emails[0].subject


def test_oscillation_around_limit_stays_in_one_episode(client, db_session, system, sent_emails):
    for minute, temp in enumerate([40.1, 39.9, 40.2, 38.5, 40.8]):
        send(db_session, system, minute, ambient_temp_c=temp)

    [alert] = alerts(client, system)
    assert alert["resolved_at"] is None
    assert alert["peak_value"] == 40.8
    assert len(sent_emails) == 1


def test_episode_resolves_below_hysteresis(client, db_session, system):
    send(db_session, system, 0, ambient_temp_c=42)
    send(db_session, system, 1, ambient_temp_c=37.9)

    [alert] = alerts(client, system)
    assert alert["resolved_at"] is not None


def test_new_episode_within_cooldown_is_recorded_without_email(client, db_session, system, sent_emails):
    send(db_session, system, 0, ambient_temp_c=42)
    send(db_session, system, 1, ambient_temp_c=30)
    send(db_session, system, 5, ambient_temp_c=42)

    latest, first = alerts(client, system)
    assert first["notified"] is True
    assert latest["notified"] is False
    assert latest["email_to"] is None
    assert len(sent_emails) == 1


def test_new_episode_after_cooldown_emails_again(client, db_session, system, sent_emails):
    send(db_session, system, 0, ambient_temp_c=42)
    send(db_session, system, 1, ambient_temp_c=30)
    send(db_session, system, settings.alert_cooldown_min + 1, ambient_temp_c=42)

    assert [a["notified"] for a in alerts(client, system)] == [True, True]
    assert len(sent_emails) == 2


def test_each_metric_has_its_own_episode_and_cooldown(client, db_session, system, sent_emails):
    send(db_session, system, 0, ambient_temp_c=42, ambient_humidity_pct=96, particulate_pct=25)

    assert sorted(a["metric"] for a in alerts(client, system)) == [
        "ambient_humidity_pct",
        "ambient_temp_c",
        "particulate_pct",
    ]
    assert len(sent_emails) == 3


def test_values_at_or_below_limit_do_not_alert(client, db_session, system, sent_emails):
    send(
        db_session, system, 0, ambient_temp_c=40, ambient_humidity_pct=95, particulate_pct=20, panel_temp_c=65
    )

    assert alerts(client, system) == []
    assert sent_emails == []


def test_humidity_episode_uses_its_own_hysteresis(client, db_session, system):
    send(db_session, system, 0, ambient_humidity_pct=96)
    send(db_session, system, 1, ambient_humidity_pct=92.5)
    assert alerts(client, system)[0]["resolved_at"] is None

    send(db_session, system, 2, ambient_humidity_pct=91.9)
    assert alerts(client, system)[0]["resolved_at"] is not None


def test_panel_overheat_still_alerts(client, db_session, system):
    send(db_session, system, 0, panel_temp_c=70)

    [alert] = alerts(client, system)
    assert alert["metric"] == "panel_temp_c"
    assert alert["threshold"] == 65.0


def test_delivery_failure_is_logged_not_raised(monkeypatch):
    def boom(**_):
        raise OSError("smtp down")

    monkeypatch.setattr(alert_service, "send_email", boom)
    alert_service._deliver(alert_service.AlertNotification(to="a@b.c", subject="s", body="b"))


def test_send_email_skips_without_smtp_host(monkeypatch):
    monkeypatch.setattr(settings, "smtp_host", "")

    def fail(*_, **__):
        raise AssertionError("should not connect")

    monkeypatch.setattr(email_module.smtplib, "SMTP", fail)
    email_module.send_email(to="a@b.c", subject="s", body="b")
