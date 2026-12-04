from __future__ import annotations

import asyncio
import json
import time
from typing import Any, Callable, Dict, List, Tuple

import websockets

from common import ARTIFACTS_DIR, NEW_WS_URL, OLD_WS_URL, now_iso, save_json


JsonDict = Dict[str, Any]


async def recv_json(websocket: websockets.WebSocketClientProtocol) -> JsonDict:
    raw = await websocket.recv()
    if isinstance(raw, bytes):
        raw = raw.decode("utf-8")
    return json.loads(raw)


async def wait_for_message(
    websocket: websockets.WebSocketClientProtocol,
    predicate: Callable[[JsonDict], bool],
    timeout: float,
    bucket: List[JsonDict],
) -> JsonDict:
    deadline = time.time() + timeout
    while time.time() < deadline:
        remaining = deadline - time.time()
        message = await asyncio.wait_for(recv_json(websocket), timeout=remaining)
        bucket.append(message)
        if predicate(message):
            return message
    raise TimeoutError("message not received in time")


def sensor_payload() -> JsonDict:
    return {
        "air_temp": 41.2,
        "air_humidity": 78.0,
        "soil_moisture": 8.0,
        "light_intensity": 780,
        "watering": False,
        "timestamp": time.time(),
    }


def detection_payload(classes: List[JsonDict]) -> JsonDict:
    return {
        "detections": classes,
        "image_base64": "",
        "timestamp": time.time(),
    }


async def main_async() -> Tuple[bool, Dict[str, Any]]:
    results: List[Dict[str, Any]] = []
    new_messages: List[JsonDict] = []
    old_messages: List[JsonDict] = []

    async with websockets.connect(NEW_WS_URL, max_size=4_000_000) as new_ws, websockets.connect(
        OLD_WS_URL, max_size=4_000_000
    ) as old_ws:
        await new_ws.send(json.dumps({"type": "get_state"}))
        system_status = await wait_for_message(
            new_ws,
            lambda msg: msg.get("type") == "system_status",
            8.0,
            new_messages,
        )
        results.append(
            {
                "name": "new system_status",
                "passed": "data" in system_status,
                "detail": system_status.get("type"),
            }
        )

        sensor = sensor_payload()
        await new_ws.send(json.dumps({"type": "inject_sensor", "data": sensor}))
        await old_ws.send(json.dumps({"type": "inject_sensor", "data": sensor}))

        new_sensor = await wait_for_message(
            new_ws,
            lambda msg: msg.get("type") == "sensor_update" and float(msg.get("data", {}).get("soil_moisture", -1)) == 8.0,
            8.0,
            new_messages,
        )
        old_sensor = await wait_for_message(
            old_ws,
            lambda msg: msg.get("type") == "sensor_update" and float(msg.get("data", {}).get("soil_moisture", -1)) == 8.0,
            8.0,
            old_messages,
        )
        results.extend(
            [
                {"name": "new sensor_update", "passed": True, "detail": new_sensor.get("type")},
                {"name": "old sensor_update", "passed": True, "detail": old_sensor.get("type")},
            ]
        )

        detection = detection_payload(
            [{"class": "powdery_mildew", "confidence": 0.95, "bbox": [10, 10, 120, 120]}]
        )
        await new_ws.send(json.dumps({"type": "inject_detection", "data": detection}))
        await old_ws.send(json.dumps({"type": "inject_detection", "data": detection}))

        new_detection = await wait_for_message(
            new_ws,
            lambda msg: msg.get("type") == "detection_update" and bool(msg.get("data", {}).get("detections")),
            8.0,
            new_messages,
        )
        old_detection = await wait_for_message(
            old_ws,
            lambda msg: msg.get("type") == "detection_update" and bool(msg.get("data", {}).get("detections")),
            8.0,
            old_messages,
        )
        results.extend(
            [
                {"name": "new detection_update", "passed": True, "detail": new_detection.get("type")},
                {"name": "old detection_update", "passed": True, "detail": old_detection.get("type")},
            ]
        )

        clear_detection = detection_payload([])
        await new_ws.send(json.dumps({"type": "inject_detection", "data": clear_detection}))
        await old_ws.send(json.dumps({"type": "inject_detection", "data": clear_detection}))

        new_clear = await wait_for_message(
            new_ws,
            lambda msg: msg.get("type") == "detection_update" and msg.get("data", {}).get("detections") == [],
            8.0,
            new_messages,
        )
        old_clear = await wait_for_message(
            old_ws,
            lambda msg: msg.get("type") == "detection_update" and msg.get("data", {}).get("detections") == [],
            8.0,
            old_messages,
        )
        results.extend(
            [
                {"name": "new clear detection", "passed": True, "detail": new_clear.get("type")},
                {"name": "old clear detection", "passed": True, "detail": old_clear.get("type")},
            ]
        )

    passed = all(item["passed"] for item in results)
    payload = {
        "name": "test-websocket",
        "timestamp": now_iso(),
        "passed": passed,
        "checks": results,
        "samples": {
            "new_messages": new_messages[-8:],
            "old_messages": old_messages[-8:],
        },
    }
    return passed, payload


def main() -> int:
    try:
        passed, payload = asyncio.run(main_async())
    except Exception as exc:
        payload = {
            "name": "test-websocket",
            "timestamp": now_iso(),
            "passed": False,
            "checks": [{"name": "exception", "passed": False, "detail": str(exc)}],
        }
        passed = False
    save_json(ARTIFACTS_DIR / "test-websocket.json", payload)
    for item in payload["checks"]:
        status = "ok" if item["passed"] else "fail"
        print(f"[{status}] {item['name']} {item['detail']}")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())