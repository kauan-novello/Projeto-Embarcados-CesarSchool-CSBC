import json
import logging

import paho.mqtt.client as mqtt
from pydantic import ValidationError

from app.core.config import settings
from app.db.session import SessionLocal
from app.schemas.inverter_reading import InverterReadingIn
from app.schemas.reading import ReadingIn
from app.services.device_service import (
    ingest_device_inverter,
    ingest_device_reading,
    is_valid_device_id,
)

logger = logging.getLogger(__name__)

READINGS_TOPIC_FILTER = "solarsense/+/readings"
INVERTER_TOPIC_FILTER = "solarsense/+/inverter"
TOPIC_KINDS = ("readings", "inverter")


def _parse_topic(topic: str) -> tuple[str, str] | None:
    parts = topic.split("/")
    if len(parts) != 3 or parts[0] != "solarsense" or parts[2] not in TOPIC_KINDS:
        return None
    return (parts[1], parts[2]) if is_valid_device_id(parts[1]) else None


def _on_connect(
    client: mqtt.Client,
    userdata: object,
    connect_flags: mqtt.ConnectFlags,
    reason_code: mqtt.ReasonCode,
    properties: mqtt.Properties | None,
) -> None:
    logger.info("Connected to MQTT broker (rc=%s), subscribing to device topics", reason_code)
    client.subscribe([(READINGS_TOPIC_FILTER, 0), (INVERTER_TOPIC_FILTER, 0)])


def _on_message(client: mqtt.Client, userdata: object, message: mqtt.MQTTMessage) -> None:
    parsed = _parse_topic(message.topic)
    if parsed is None:
        logger.warning("Discarding reading on unexpected topic %s", message.topic)
        return
    device_id, kind = parsed

    try:
        raw = json.loads(message.payload)
        payload: ReadingIn | InverterReadingIn = (
            InverterReadingIn.model_validate(raw) if kind == "inverter" else ReadingIn.model_validate(raw)
        )
    except (json.JSONDecodeError, ValidationError):
        logger.warning("Discarding malformed reading on topic %s", message.topic)
        return

    db = SessionLocal()
    try:
        if isinstance(payload, InverterReadingIn):
            ingest_device_inverter(db, device_id=device_id, payload=payload)
        else:
            ingest_device_reading(db, device_id=device_id, payload=payload)
    finally:
        db.close()


def build_mqtt_client() -> mqtt.Client:
    client = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2)
    client.username_pw_set(settings.mqtt_username, settings.mqtt_password)
    client.on_connect = _on_connect
    client.on_message = _on_message
    return client


def start_mqtt_ingest() -> mqtt.Client:
    client = build_mqtt_client()
    client.connect_async(settings.mqtt_broker_host, settings.mqtt_broker_port)
    client.loop_start()
    return client


def stop_mqtt_ingest(client: mqtt.Client) -> None:
    client.loop_stop()
    client.disconnect()
