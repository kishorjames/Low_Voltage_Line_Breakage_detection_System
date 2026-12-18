"""
Starter Flask API for the Low-Voltage Line Fault Detection prototype.

Endpoint:
    POST /api/data

Stores accepted measurements as JSON Lines in backend/data/measurements.jsonl.
For production use, add authentication, TLS, rate limiting, database storage,
schema/version management and appropriate network security.
"""

from datetime import datetime, timezone
from pathlib import Path
import json
import math

from flask import Flask, jsonify, request

app = Flask(__name__)

DATA_DIR = Path(__file__).resolve().parent / "data"
DATA_FILE = DATA_DIR / "measurements.jsonl"

REQUIRED_FIELDS = {
    "current", "angle", "status", "lat", "lon", "relay_state"
}


def finite_number(value, field_name):
    """Convert a JSON number to float and reject NaN/Infinity."""
    if isinstance(value, bool):
        raise ValueError(f"{field_name} must be numeric")
    try:
        number = float(value)
    except (TypeError, ValueError):
        raise ValueError(f"{field_name} must be numeric")
    if not math.isfinite(number):
        raise ValueError(f"{field_name} must be finite")
    return number


@app.get("/health")
def health():
    return jsonify({"status": "ok", "service": "line-fault-api"}), 200


@app.post("/api/data")
def receive_data():
    if not request.is_json:
        return jsonify({"error": "Content-Type must be application/json"}), 415

    payload = request.get_json(silent=True)
    if not isinstance(payload, dict):
        return jsonify({"error": "JSON body must be an object"}), 400

    missing = sorted(REQUIRED_FIELDS - payload.keys())
    if missing:
        return jsonify({"error": "Missing required fields", "fields": missing}), 400

    try:
        record = {
            "timestamp_utc": datetime.now(timezone.utc).isoformat(),
            "current": finite_number(payload["current"], "current"),
            "angle": finite_number(payload["angle"], "angle"),
            "status": str(payload["status"]).upper(),
            "lat": finite_number(payload["lat"], "lat"),
            "lon": finite_number(payload["lon"], "lon"),
            "relay_state": int(payload["relay_state"]),
        }
    except (ValueError, TypeError) as exc:
        return jsonify({"error": str(exc)}), 400

    if record["status"] not in {"NORMAL", "DANGER"}:
        return jsonify({"error": "status must be NORMAL or DANGER"}), 400
    if not -90 <= record["lat"] <= 90:
        return jsonify({"error": "lat must be between -90 and 90"}), 400
    if not -180 <= record["lon"] <= 180:
        return jsonify({"error": "lon must be between -180 and 180"}), 400
    if record["relay_state"] not in (0, 1):
        return jsonify({"error": "relay_state must be 0 or 1"}), 400

    DATA_DIR.mkdir(parents=True, exist_ok=True)
    with DATA_FILE.open("a", encoding="utf-8") as data_file:
        data_file.write(json.dumps(record, separators=(",", ":")) + "\n")

    return jsonify({
        "message": "measurement stored",
        "record": record
    }), 201


if __name__ == "__main__":
    # For local LAN testing only. Do not expose this development server
    # directly to the public internet.
    app.run(host="0.0.0.0", port=5000, debug=False)
