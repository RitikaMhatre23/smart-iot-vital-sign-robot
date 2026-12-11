"""
IoT dashboard backend / staff alert monitor for the Smart IoT Vital Sign Robot.

Subscribes to the robot's MQTT topics, logs every reading to a CSV patient log,
prints a live view and raises alerts when vitals go out of range.

Usage:
    pip install -r requirements.txt
    python alert_monitor.py --host broker.hivemq.com --base hospital/robot1
"""
import argparse
import csv
import json
import os
from datetime import datetime

import paho.mqtt.client as mqtt

FIELDS = ["time", "hr", "spo2", "body_temp", "room_temp", "humidity"]


def on_connect(client, userdata, flags, reason_code, properties=None):
    base = userdata["base"]
    client.subscribe(f"{base}/vitals")
    client.subscribe(f"{base}/alert")
    print(f"Connected, listening on {base}/vitals and {base}/alert")


def on_message(client, userdata, msg):
    try:
        data = json.loads(msg.payload.decode())
    except json.JSONDecodeError:
        return
    now = datetime.now().strftime("%Y-%m-%d %H:%M:%S")

    if msg.topic.endswith("/alert"):
        print(f"[{now}] ALERT: {data.get('alert', '').strip()} -> "
              f"HR {data.get('hr')} bpm, SpO2 {data.get('spo2')} %, "
              f"Temp {data.get('body_temp')} C")
        return

    row = {"time": now, **{k: data.get(k, "") for k in FIELDS[1:]}}
    with open(userdata["log"], "a", newline="") as fh:
        csv.DictWriter(fh, fieldnames=FIELDS).writerow(row)

    if data.get("finger"):
        print(f"[{now}] HR {row['hr']} bpm | SpO2 {row['spo2']} % | "
              f"Body {row['body_temp']} C | Room {row['room_temp']} C, {row['humidity']} %RH")
    else:
        print(f"[{now}] Waiting for finger on sensor... Body {row['body_temp']} C")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="broker.hivemq.com")
    ap.add_argument("--port", type=int, default=1883)
    ap.add_argument("--base", default="hospital/robot1")
    ap.add_argument("--log", default="patient_log.csv")
    args = ap.parse_args()

    if not os.path.exists(args.log):
        with open(args.log, "w", newline="") as fh:
            csv.writer(fh).writerow(FIELDS)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,
                         userdata={"base": args.base, "log": args.log})
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect(args.host, args.port, keepalive=60)
    client.loop_forever()


if __name__ == "__main__":
    main()
