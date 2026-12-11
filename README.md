# 🩺 Smart IoT Vital Sign Monitoring Robot

![Status](https://img.shields.io/badge/status-in%20development-orange)
![ESP32](https://img.shields.io/badge/ESP32-IoT%20%2B%20sensors-E7352C?logo=espressif&logoColor=white)
![Raspberry Pi](https://img.shields.io/badge/Raspberry%20Pi-4-A22846?logo=raspberrypi&logoColor=white)
![MQTT](https://img.shields.io/badge/MQTT-IoT-660066?logo=mqtt&logoColor=white)
![Healthcare](https://img.shields.io/badge/domain-healthcare%20robotics-2E7D32)

**An autonomous mobile healthcare and telemedicine platform:** a 1-metre-class robot that goes to a patient, measures their vital signs (touch-free where possible), shows the readings on a touchscreen and streams them to an IoT dashboard that alerts staff when values go out of range.

> B.Tech AI & Robotics · Individual project by **Ritika Mhatre**
> Supervisors: **Prof. Dr. Rabinder Henry** and **Dr. Naresh Kaushik**, Atlas SkillTech University (uGDX School of Technology)

---

## 🛠️ Build progress

<p align="center">
  <img src="docs/images/vital_robot_build.jpg" height="420" alt="Smart IoT Vital Sign Robot build" />
  &nbsp;&nbsp;
  <img src="docs/images/vital_robot_head_turn.gif" height="420" alt="Rotating head test" />
</p>
<p align="center"><i>The physical robot: curved body panels, rotating head with display window, chest-level sensor opening and differential drive base (left) · head rotation test (right)</i></p>

| Stage | Status |
|---|---|
| Body shell: curved base, torso and head panels | ✅ Built |
| Differential drive base (2 rubber wheels + caster) | ✅ Built |
| Rotating head with display window | ✅ Built and tested |
| Chest-level sensor opening | ✅ Built |
| Arms + sensor mounts so every vital-sign sensor fits properly | 🔧 In progress |
| Sensor calibration, IoT dashboard, navigation, voice | ⏳ Next |

---

## ❗ Why
Hospitals and elder-care homes need frequent vitals checks, but manual rounds are slow and labour-intensive, and they put staff in repeated close contact with patients. This robot targets three things:
- **Workflow automation:** frees nurses from routine vitals rounds
- **Infection control:** touch-free acquisition (IR thermal scanning, optional camera-based HR)
- **Tele-presence:** real-time patient data and alerts sent straight to physician dashboards

## 🔄 How it works

```mermaid
flowchart LR
    A["1 · Approach patient<br/>navigate to bedside,<br/>avoid obstacles"] --> B["2 · Acquire vitals<br/>HR · SpO₂ · IR body temp<br/>room temp & RH"]
    B --> C["3 · Display & speak<br/>touchscreen readout<br/>+ voice prompts"]
    C --> D["4 · Upload to cloud<br/>ESP32 → MQTT/HTTP<br/>→ IoT dashboard"]
    D --> E["5 · Alert staff<br/>out-of-range values<br/>flagged instantly"]
```

## 🏗️ System architecture

```mermaid
flowchart TB
    PI["<b>Raspberry Pi 4</b><br/>main controller · vision/ML · UI"] <-- "UART" --> ESP["<b>ESP32</b><br/>IoT + sensors + motor PWM"]
    subgraph SENS["Vital-sign sensor array (I²C / digital)"]
        MAX["MAX30102<br/>HR + SpO₂"]
        MLX["MLX90614<br/>IR body temp"]
        DHT["DHT22<br/>room temp + RH"]
    end
    SENS --> ESP
    ESP --> DRV["L298N → 2 × 12 V DC geared motors"]
    PI --> UI["Touchscreen UI · speaker + mic · alert LEDs"]
    ESP -- "Wi-Fi · MQTT / HTTP (JSON)" --> CLOUD["ThingsBoard / Firebase<br/>dashboard + alerts"]
    BAT["12 V Li-ion 5–8 Ah → fuse + low-voltage cutoff"] --> BUCK["Buck converters<br/>5 V (MCU) · 3.3 V (sensors)"]
```

### Hardware zoning (head → base)
| Module | Contents |
|---|---|
| **Head (interaction)** | 5" touchscreen/LCD, camera for vision ML, speaker + mic, optional Raspberry Pi 4 |
| **Torso (acquisition)** | Chest-level biomedical sensor mount, enclosed wiring for safety and hygiene |
| **Core (power)** | 12 V 5–8 Ah Li-ion pack, buck converters (12 V → 5 V / 3.3 V), ESP32 |
| **Base (mobility)** | 12 V DC geared motors (10–20 kg·cm), L298N driver, 150–200 mm rubber wheels, anti-tip caster |

## 📐 Specifications
| Parameter | Specification |
|---|---|
| Height | 0.9–1.22 m (sensor module at patient chest / bed height) |
| Width / base | 0.40–0.50 m / 300–450 mm diameter |
| Weight | 8–12 kg |
| Drive | Differential (2 wheels + 1 caster) |
| Motors | 12 V DC geared, 10–20 kg·cm |
| Wheels | 150–200 mm rubber |
| Body | Acrylic/metal frame + 3D-printed curved panels (3–4 mm walls, 30–50 % infill) |
| Controllers | ESP32 (IoT + sensors), Raspberry Pi 4 (vision / ML / UI) |
| Vital sensors | MAX30102 (HR, SpO₂), MLX90614 (IR temp), DHT22 (ambient), optional BP cuff |
| IoT | Wi-Fi, MQTT / HTTP REST, ThingsBoard / Firebase |
| Power | 12 V Li-ion, 2 buck converters, inline fuse, low-voltage cutoff |

## 🧮 Mathematical model

**1. Differential-drive kinematics**
$$v = \frac{v_R + v_L}{2}, \qquad \omega = \frac{v_R - v_L}{L}$$

**2. Wheel torque requirement** (m ≈ 8–12 kg, r = 75–100 mm; checked against the 10–20 kg·cm motors)
$$\tau = \frac{r\,(m g C_{rr} + m a)}{2}$$

**3. Heart rate from the PPG signal** (ΔT = mean time between pulse peaks from the MAX30102)
$$HR\,(\text{bpm}) = \frac{60}{\Delta T_{peak}}$$

**4. SpO₂: ratio of ratios** (empirical fit, calibrated against a fingertip pulse oximeter)
$$R = \frac{AC_{red}/DC_{red}}{AC_{IR}/DC_{IR}}, \qquad SpO_2\,(\%) \approx 110 - 25R$$

**5. Battery runtime** (C = 5–8 Ah, η ≈ 0.8, target ≥ 1 h)
$$t\,(h) \approx \frac{C\,\eta}{I_{avg}}$$

## 🚨 Alert thresholds (configurable)
| Vital | Alert when |
|---|---|
| Heart rate | < 50 or > 120 bpm |
| SpO₂ | < 92 % |
| Body temperature | ≥ 38.0 °C |

## 💻 Software in this repo
| Path | What it does |
|---|---|
| `firmware/vitals_esp32/vitals_esp32.ino` | Samples the MAX30102 at 100 Hz in 4 s windows. Computes HR (peak intervals) and SpO₂ (ratio of ratios), and reads MLX90614 body temperature and DHT22 room conditions. Publishes JSON over MQTT, raises threshold alerts, and drives the L298N from Pi UART commands (`M,<left>,<right>`) |
| `dashboard/alert_monitor.py` | Subscribes to the robot's MQTT topics, writes a CSV patient log, shows live vitals and prints staff alerts |

### MQTT topics
| Topic | Payload example |
|---|---|
| `hospital/robot1/vitals` | `{"finger":true,"hr":76,"spo2":98,"body_temp":36.7,"room_temp":27.1,"humidity":58}` |
| `hospital/robot1/alert` | `{"alert":"spo2 ","hr":88,"spo2":90,"body_temp":36.9}` |

### Quick start
1. Install the Arduino libraries **SparkFun MAX3010x**, **Adafruit MLX90614**, **DHT sensor library**, **PubSubClient** and **ArduinoJson**. Set your Wi-Fi and broker in `vitals_esp32.ino`, then flash it to the ESP32.
2. Run the dashboard monitor:
   ```bash
   cd dashboard
   pip install -r requirements.txt
   python alert_monitor.py --host broker.hivemq.com --base hospital/robot1
   ```

## 🧪 Testing & validation plan
| Test | Method | Target |
|---|---|---|
| HR / SpO₂ | Compare with a fingertip pulse oximeter | Close agreement after calibration |
| Body temperature | Repeat IR readings on the same subject vs a manual IR thermometer | Consistent readings |
| Navigation | Indoor corridor/room runs | No collisions |
| IoT link | Cloud logging + alert latency | Reliable logs, prompt alerts |
| Battery | Continuous operation | ≥ 1 hour |

## 🛡️ Safety by design
- **Hygiene:** non-contact sensing preferred; smooth, wipe-clean 3D-printed panels
- **Electrical:** low-voltage electronics only, inline fuses, low-voltage battery cutoff, insulated wiring enclosed in the torso
- **Mechanical:** heavy, wide 450 mm base for a low centre of gravity; external emergency power-cutoff switch

## 📅 16-week plan
| Weeks | Milestone |
|---|---|
| 1–2 | Problem analysis & healthcare sensor study |
| 3–4 | Chassis CAD + 3D printing |
| 5–6 | Motor & wheel (mobility) assembly |
| 7–8 | Vital-sign sensor interfacing & calibration |
| 9–10 | IoT cloud dashboard |
| 11–12 | Navigation + obstacle avoidance (IMU / odometry) |
| 13–14 | Voice assistant + alert LEDs |
| 15–16 | Integration, endurance testing, demo & report |

## 🏥 Use cases
Bedside vitals rounds · hospital ward monitoring · elderly / home care · entrance temperature screening · remote telemedicine

## 🔮 Future enhancements
- Thermal camera for full-face temperature mapping
- Camera-based (remote PPG) heart-rate estimation
- Edge-AI predictive health scoring from logged vitals
- LiDAR/SLAM waypoint navigation with autonomous docking & charging
- Integration with hospital records (EHR) and a mobile app

## 📚 References
1. S. B. Junaid et al., "Artificial Intelligence, Sensors and Vital Health Signs: A Review," *Applied Sciences*, 12(22), 11475, 2022.
2. T. Sivaranjani et al., "Smart Vital Signs Monitoring with Defibrillator and Paralyzed Patient Movement Detection Using IoT," *IJISRT*, 10(5), 2025.
3. *Scientific Reports*, 2024, doi:10.1038/s41598-024-69257-y.

> ⚠️ This is a student research prototype, not a certified medical device.

---
Made by **Ritika Mhatre** · B.Tech AI & Robotics, Atlas SkillTech University
