import json
from datetime import UTC, datetime
from types import SimpleNamespace
from uuid import UUID

from app.models.device import Device
from app.models.inverter_reading import InverterReading
from app.schemas.inverter_reading import InverterReadingIn
from app.services import mqtt_ingest
from app.services.device_service import ingest_device_inverter
from tests.helpers import signup_and_create_plant

DEVICE_ID = "441D64F52388"
AT = datetime(2026, 11, 25, 15, 0, tzinfo=UTC)
PAYLOAD = {
    "timestamp": AT.isoformat(),
    "power_w": 24512,
    "dc_power_w": 25140,
    "daily_yield_wh": 98300,
    "total_yield_wh": 48213000,
    "internal_temp_c": 44.5,
    "grid_frequency_hz": 60.0,
    "status_code": 0,
    "mppt1_voltage_v": 628.4,
    "mppt1_current_a": 13.3,
}


def link(client, db_session):
    system = signup_and_create_plant(client)
    db_session.add(Device(id=DEVICE_ID, system_id=UUID(system["id"]), last_seen_at=AT))
    db_session.commit()
    return system


def test_linked_device_inverter_reading_is_stored_as_modbus(client, db_session):
    system = link(client, db_session)

    stored = ingest_device_inverter(db_session, device_id=DEVICE_ID, payload=InverterReadingIn(**PAYLOAD))

    assert stored is not None
    assert stored.source == "modbus"
    latest = client.get(f"/systems/{system['id']}/inverter/latest").json()
    assert latest["source"] == "modbus"
    assert latest["power_w"] == 24512
    assert latest["total_yield_wh"] == 48213000


def test_unlinked_device_inverter_reading_is_discarded(client, db_session):
    payload = InverterReadingIn(**PAYLOAD)
    assert ingest_device_inverter(db_session, device_id=DEVICE_ID, payload=payload) is None
    assert db_session.query(InverterReading).count() == 0
    assert db_session.get(Device, DEVICE_ID) is not None


def test_duplicate_timestamp_is_ignored(client, db_session):
    link(client, db_session)
    payload = InverterReadingIn(**PAYLOAD)
    ingest_device_inverter(db_session, device_id=DEVICE_ID, payload=payload)

    assert ingest_device_inverter(db_session, device_id=DEVICE_ID, payload=payload) is None
    assert db_session.query(InverterReading).count() == 1


def test_topics_are_routed_by_kind():
    assert mqtt_ingest._parse_topic(f"solarsense/{DEVICE_ID}/readings") == (DEVICE_ID, "readings")
    assert mqtt_ingest._parse_topic(f"solarsense/{DEVICE_ID}/inverter") == (DEVICE_ID, "inverter")
    assert mqtt_ingest._parse_topic(f"solarsense/{DEVICE_ID}/other") is None
    assert mqtt_ingest._parse_topic("solarsense/not-a-mac/inverter") is None


def test_inverter_message_goes_to_inverter_ingest(monkeypatch):
    calls = []
    monkeypatch.setattr(mqtt_ingest, "SessionLocal", lambda: SimpleNamespace(close=lambda: None))
    for name, kind in (("ingest_device_inverter", "inverter"), ("ingest_device_reading", "readings")):
        monkeypatch.setattr(mqtt_ingest, name, lambda db, kind=kind, **kw: calls.append((kind, kw)))

    topic = f"solarsense/{DEVICE_ID}/inverter"
    message = SimpleNamespace(topic=topic, payload=json.dumps(PAYLOAD).encode())
    mqtt_ingest._on_message(None, None, message)

    [(kind, kwargs)] = calls
    assert kind == "inverter"
    assert kwargs["payload"].power_w == 24512


def test_malformed_inverter_message_is_dropped(monkeypatch):
    calls = []
    monkeypatch.setattr(mqtt_ingest, "ingest_device_inverter", lambda db, **kw: calls.append(kw))

    message = SimpleNamespace(topic=f"solarsense/{DEVICE_ID}/inverter", payload=b'{"status_code": "x"}')
    mqtt_ingest._on_message(None, None, message)

    assert calls == []
