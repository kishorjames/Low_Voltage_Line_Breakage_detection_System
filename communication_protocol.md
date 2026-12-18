# Communication Protocol

## LoRa application payload

CSV fields, in order:

`current,angle,status,latitude,longitude`

Example:

`0.035,18.5,NORMAL,11.450000,77.680000`

- `current`: measured current in amperes.
- `angle`: inclination in degrees.
- `status`: transmitter-side informational status; receiver does not use it for final classification.
- `latitude`, `longitude`: decimal degrees.

Both radios must use matching LoRa PHY settings. The example firmware configures 433 MHz and otherwise relies on library defaults. For a robust deployment, document and explicitly configure spreading factor, bandwidth, coding rate, sync word, preamble length and CRC on both ends.

## Backend JSON

`POST /api/data`

Required keys: `current`, `angle`, `status`, `lat`, `lon`, `relay_state`.

See `backend/app.py` for validation and storage behavior.
