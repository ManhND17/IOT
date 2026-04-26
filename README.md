# 🔒 Anti-Theft Scale — ESP32 FreeRTOS Edition

> Hệ thống cân chống trộm thông minh dùng ESP32, tích hợp FreeRTOS đa nhiệm, MQTT, Blynk và hẹn giờ NTP.

---

## 📋 Mục lục

1. [Giới thiệu](#1-giới-thiệu)
2. [Phân tích yêu cầu](#2-phân-tích-yêu-cầu)
3. [Kiến trúc hệ thống](#3-kiến-trúc-hệ-thống)
4. [State Machine](#4-state-machine)
5. [Luồng dữ liệu](#5-luồng-dữ-liệu)
6. [Cấu trúc thư mục & ý nghĩa từng file](#6-cấu-trúc-thư-mục--ý-nghĩa-từng-file)
7. [Sơ đồ phần cứng](#7-sơ-đồ-phần-cứng)
8. [Cài đặt & Chạy](#8-cài-đặt--chạy)
9. [Hướng dẫn dùng MQTT](#9-hướng-dẫn-dùng-mqtt)
10. [Cấu hình Blynk](#10-cấu-hình-blynk)
11. [Troubleshooting](#11-troubleshooting)

---

## 1. Giới thiệu

Hệ thống đặt một vật lên cân (HX711). Khi vật bị lấy đi quá 2 giây, hệ thống kích hoạt còi báo động và đèn đỏ, đồng thời gửi thông báo qua **Blynk** và publish trạng thái qua **MQTT**.

### Tính năng chính

| Tính năng | Mô tả |
|-----------|-------|
| Phát hiện trộm | HX711 đọc cân, báo động khi vật biến mất > 2 giây |
| Hoạt động offline | Core system (cân + còi + đèn) hoạt động ngay cả khi mất WiFi |
| MQTT Control | Bật/tắt hệ thống từ xa qua MQTT broker |
| Blynk Monitor | Xem trạng thái, giá trị cân, nhận alert trên điện thoại |
| Hẹn giờ | Tự động bật hệ thống theo giờ đặt trước (NTP UTC+7) |
| FreeRTOS | 4 task độc lập, non-blocking hoàn toàn |
| Reconnect tự động | WiFi và MQTT tự kết nối lại khi mất mạng |
| Bảo mật MQTT | Topic dùng MAC address riêng từng chip |

---

## 2. Phân tích yêu cầu

### 2.1 Yêu cầu chức năng

```
FR-01: Đọc trọng lượng từ cảm biến HX711 với bộ lọc nhiễu EMA
FR-02: Phát hiện vật bị lấy và kích hoạt còi báo động sau 2 giây
FR-03: Điều khiển Arm/Disarm qua nút nhấn vật lý (interrupt)
FR-04: Điều khiển Arm/Disarm từ xa qua MQTT
FR-05: Điều khiển Arm/Disarm từ app Blynk
FR-06: Hẹn giờ tự động ARM theo thời gian NTP
FR-07: Lưu cấu hình hẹn giờ vào NVS (không mất khi mất điện)
FR-08: Hiển thị trạng thái và cân nặng trên Blynk app
FR-09: Publish trạng thái hệ thống lên MQTT mỗi 10 giây
```

### 2.2 Yêu cầu phi chức năng

```
NFR-01: Hệ thống phát hiện trộm phải hoạt động khi mất WiFi (offline-first)
NFR-02: Không có blocking delay trong main loop — dùng FreeRTOS vTaskDelay
NFR-03: Blynk không được ảnh hưởng tới core sensor logic
NFR-04: MQTT reconnect không làm trễ vòng đọc cảm biến
NFR-05: Thời gian phản hồi sensor ≤ 200ms
NFR-06: NTP getLocalTime timeout ≤ 10ms để không block task
```

### 2.3 Vấn đề của thiết kế cũ (v1)

| Vấn đề | Hậu quả | Giải pháp v2 |
|--------|----------|--------------|
| `Blynk.begin()` blocking | Treo ở setup nếu mất WiFi | `Blynk.config()` + connect trong task riêng |
| `getLocalTime()` mặc định 5s | Mỗi vòng loop bị trễ 5s khi mất mạng | Timeout 10ms |
| `while(!connected) delay(2000)` trong MQTT | Block toàn bộ hệ thống | Non-blocking 5s interval retry |
| `scale.get_units(5)` | Chờ 5 mẫu HX711 × 100ms = 0.5s | `get_units(1)` + EMA filter trong code |
| `extern` kết nối trực tiếp giữa files | Coupling cao, khó test | Queue-based communication |
| Topic MQTT cố định | Bất kỳ ai cũng có thể gửi OFF | Topic = `chongtrom/{MAC}/xxx` |

---

## 3. Kiến trúc hệ thống

```
┌─────────────────────────────────────────────────────────────────┐
│                         main.ino                                │
│   setup(): tạo Queue → init phần cứng → spawn 4 FreeRTOS Tasks │
│   loop():  trống (FreeRTOS scheduler chiếm CPU)                 │
└────────────────────────┬────────────────────────────────────────┘
                         │ xTaskCreate × 4
         ┌───────────────┼───────────────────────┐
         │               │                       │
  ┌──────▼──────┐ ┌──────▼──────┐ ┌─────────────▼──────────────┐
  │ SensorTask  │ │  MqttTask   │ │         BlynkTask           │
  │  Priority 3 │ │  Priority 2 │ │         Priority 2          │
  │  4KB stack  │ │  8KB stack  │ │         8KB stack           │
  │             │ │             │ │  Blynk.run() ONLY HERE      │
  │ readWeight()│ │ ensureWifi()│ └──────────────┬──────────────┘
  │ EMA filter  │ │ ensureMqtt()│                │
  │             │ │ publishState│        ┌───────▼────────┐
  └──────┬──────┘ └──────┬──────┘        │ ScheduleTask   │
         │               │               │  Priority 1    │
         │               │               │  NTP sync      │
         │               │               │  NVS persist   │
         │               │               └───────┬────────┘
         │               │                       │
         └───────────────▼───────────────────────┘
                         │
              ┌──────────▼──────────┐
              │   eventQueue        │  ← SystemEvent_t
              │   (10 items)        │     EVT_WEIGHT_UPDATE
              └──────────┬──────────┘     EVT_BUTTON_PRESS
                         │               EVT_MQTT_ARM
              ┌──────────▼──────────┐     EVT_SCHEDULE_ARM
              │   StateMachine      │
              │   IDLE/ARMED/ALERT  │
              └──────────┬──────────┘
                         │
              ┌──────────▼──────────┐
              │   blynkQueue        │  ← BlynkNotify_t
              │   (5 items)         │
              └─────────────────────┘
```

### 3.1 FreeRTOS Task Map

| Task | Priority | Stack | Chu kỳ | Trách nhiệm |
|------|----------|-------|--------|-------------|
| `SensorTask` | 3 (cao nhất) | 4KB | 200ms | Đọc HX711, chạy State Machine |
| `MqttTask` | 2 | 8KB | 100ms | WiFi reconnect, MQTT loop, publish |
| `BlynkTask` | 2 | 8KB | 50ms | Blynk.run(), gửi notify lên app |
| `ScheduleTask` | 1 (thấp nhất) | 4KB | 500ms | NTP sync, kiểm tra giờ hẹn |

### 3.2 Tại sao SensorTask xử lý State Machine?

StateMachine được thiết kế **single-threaded** — tất cả transitions xảy ra trong context của SensorTask (priority cao nhất). Các task khác **không gọi StateMachine trực tiếp**, thay vào đó gửi event vào `eventQueue`. SensorTask drain queue và xử lý. Điều này loại bỏ hoàn toàn race condition mà không cần mutex phức tạp.

---

## 4. State Machine

```
        ┌─────────────┐
        │    IDLE      │  LED: Tắt hết
        │  (Disarmed)  │  Buzzer: OFF
        └──────┬───────┘
               │ EVT_BUTTON_PRESS
               │ EVT_MQTT_ARM (arm=true)
               │ EVT_SCHEDULE_ARM
               ▼
        ┌─────────────┐
        │   ARMED      │  LED: GREEN ON
        │ (Monitoring) │  Buzzer: OFF
        └──────┬───────┘
               │ weight < threshold
               │ for > 2000ms
               ▼
        ┌─────────────┐
        │   ALERT      │  LED: RED ON
        │  (Alarm!)    │  Buzzer: ON
        └──────┬───────┘
               │ EVT_BUTTON_PRESS
               │ EVT_MQTT_ARM (arm=false)
               └──────────────────────────► IDLE
```

### Điều kiện chuyển trạng thái

| Từ | Sang | Điều kiện |
|----|------|-----------|
| IDLE | ARMED | Nhấn nút / MQTT ON / Hẹn giờ |
| ARMED | ALERT | Cân < 10g trong > 2000ms |
| ARMED | IDLE | Nhấn nút / MQTT OFF |
| ALERT | IDLE | Nhấn nút / MQTT OFF |
| ALERT | *(tự giữ)* | Không có vật → tiếp tục báo động |

---

## 5. Luồng dữ liệu

```
[HX711 Sensor]
      │ get_units(1) mỗi 200ms
      ▼
[EMA Filter]  w = 0.8×prev + 0.2×raw
      │
      ▼  EVT_WEIGHT_UPDATE
[eventQueue] ◄─── Button ISR (EVT_BUTTON_PRESS)
      │       ◄─── MQTT callback (EVT_MQTT_ARM)
      │       ◄─── ScheduleTask (EVT_SCHEDULE_ARM)
      ▼
[StateMachine.processEvents()]   ← runs in SensorTask
      │
      ├──► [Alarm Driver]    LED + Buzzer trực tiếp (không qua queue)
      │
      └──► [blynkQueue]  ◄── BLYNK_NOTIFY_ALERT
                │             BLYNK_NOTIFY_STATE_CHANGE
                │             BLYNK_NOTIFY_WEIGHT
                ▼
          [BlynkTask]
                │
                ├── Blynk.logEvent("thief_alert")
                ├── Blynk.virtualWrite(V1, state)
                └── Blynk.virtualWrite(V2, weight)
```

---

## 6. Cấu trúc thư mục & ý nghĩa từng file

```
d:\IOT\
├── main.ino                    ← Entry point duy nhất
│
├── config/
│   └── config.h                ← Toàn bộ cấu hình (pins, WiFi, MQTT, thresholds)
│
├── core/                       ← Logic nghiệp vụ (không phụ thuộc phần cứng cụ thể)
│   ├── SharedResources.h       ← Kiểu dữ liệu dùng chung: SystemEvent_t, BlynkNotify_t
│   ├── StateMachine.h/.cpp     ← FSM: IDLE/ARMED/ALERT, xử lý events từ queue
│   └── Alarm.h/.cpp            ← Điều khiển LED_RED, LED_GREEN, BUZZER
│
├── drivers/                    ← Giao tiếp trực tiếp phần cứng
│   ├── Sensor.h/.cpp           ← HX711 driver: init, tare, EMA filter
│   └── Button.h/.cpp           ← GPIO interrupt: ISR gửi event vào queue
│
├── network/                    ← Tầng mạng (WiFi + MQTT)
│   ├── WifiManager.h/.cpp      ← initWifi(), ensureWifi() non-blocking
│   └── MqttManager.h/.cpp      ← initMqtt(), ensureMqtt(), mqttPublish()
│
└── tasks/                      ← FreeRTOS tasks
    ├── SensorTask.h/.cpp       ← P3: đọc cân + drive state machine
    ├── MqttTask.h/.cpp         ← P2: WiFi/MQTT lifecycle + command dispatch
    ├── BlynkTask.h/.cpp        ← P2: Blynk.run() + notify handler
    └── ScheduleTask.h/.cpp     ← P1: NTP sync + hẹn giờ + NVS
```

### Chi tiết từng file quan trọng

#### `config/config.h`
File cấu hình trung tâm. **Chỉ cần sửa file này** khi thay WiFi, đổi chân GPIO, hoặc thay Blynk token.

#### `core/SharedResources.h`
Định nghĩa 2 kiểu struct dùng chung giữa tất cả tasks:
- `SystemEvent_t`: event gửi vào `eventQueue`
- `BlynkNotify_t`: thông báo gửi tới `blynkQueue`

#### `core/StateMachine.cpp`
Trái tim của hệ thống. Nhận events từ queue và thực hiện transitions. **Không có blocking call nào** ở đây.

#### `tasks/BlynkTask.cpp`
File quan trọng nhất về kiến trúc. Blynk được **cô lập hoàn toàn** — `Blynk.run()` chỉ được gọi trong task này. Các task khác muốn notify Blynk → gửi vào `blynkQueue`, không gọi Blynk API trực tiếp.

#### `network/MqttManager.cpp`
Xây dựng MQTT topic tự động từ MAC address chip: `chongtrom/{MAC3}{MAC4}{MAC5}/control`. Mỗi con ESP32 sẽ có topic riêng, tránh bị người lạ điều khiển.

---

## 7. Sơ đồ phần cứng

```
ESP32 DevKit
┌────────────────────────────────────┐
│                                    │
│  GPIO 4  ──────── HX711 DOUT      │
│  GPIO 5  ──────── HX711 SCK       │
│  GPIO 12 ──[220Ω]── LED_GREEN(+)  │
│  GPIO 13 ──[220Ω]── LED_RED(+)    │
│  GPIO 27 ──────── BUZZER(+)       │
│  GPIO 0  ──────── BUTTON ── GND   │  (Boot button — đã có sẵn)
│  GND     ──────── Chung           │
│  3.3V/5V ──────── HX711 VCC       │
│                                    │
└────────────────────────────────────┘

HX711 Module:
  VCC  → 3.3V hoặc 5V ESP32
  GND  → GND
  DT   → GPIO 4
  SCK  → GPIO 5
  E+/E-/A+/A- → Load cell 4 dây
```

---

## 8. Cài đặt & Chạy

### 8.1 Yêu cầu phần mềm

| Phần mềm | Phiên bản | Link |
|----------|-----------|------|
| Arduino IDE | ≥ 2.0 | https://www.arduino.cc/en/software |
| ESP32 Board Package | ≥ 3.0 | Boards Manager: `esp32 by Espressif` |

### 8.2 Cài thư viện (Library Manager)

Mở **Tools → Manage Libraries** và cài:

| Thư viện | Tác giả | Tìm kiếm |
|----------|---------|----------|
| `Blynk` | Volodymyr Shymanskyy | `blynk` |
| `PubSubClient` | Nick O'Leary | `pubsubclient` |
| `HX711` | bogde | `hx711 bogde` |

### 8.3 Cấu hình trước khi nạp

Mở file `config/config.h` và chỉnh:

```cpp
// WiFi của bạn
#define WIFI_SSID  "TenWifi"
#define WIFI_PASS  "MatKhauWifi"

// Blynk (lấy từ Blynk Console)
#define BLYNK_TEMPLATE_ID   "TMPLxxxxxxx"
#define BLYNK_TEMPLATE_NAME "Ten Template"
#define BLYNK_AUTH_TOKEN    "xxxxxxxxxxxxxxxxx"

// Hiệu chỉnh cân (đo bằng vật chuẩn)
#define LOADCELL_CALIB_FACTOR   -231.15f   // Thay bằng giá trị của bạn
#define WEIGHT_THRESHOLD_G       10.0f     // Ngưỡng báo động (gram)
```

### 8.4 Hiệu chỉnh cân (Calibration)

```
1. Nạp code, mở Serial Monitor (115200 baud)
2. Không đặt gì lên cân → xem giá trị raw
3. Đặt vật chuẩn (ví dụ 500g)
4. calibration_factor = (raw_with_weight - raw_empty) / known_weight
5. Cập nhật LOADCELL_CALIB_FACTOR trong config.h
6. Nạp lại
```

### 8.5 Nạp code

```
1. Cắm ESP32 vào máy tính qua USB
2. Tools → Board → ESP32 Arduino → ESP32 Dev Module
3. Tools → Port → Chọn COM port của ESP32
4. Tools → Upload Speed → 115200
5. Sketch → Upload (Ctrl+U)
6. Mở Serial Monitor (115200 baud) để xem log boot
```

### 8.6 Kiểm tra hoạt động (Serial Monitor)

Khi boot thành công, bạn thấy:
```
╔══════════════════════════════════════╗
║  Anti-Theft Scale v2.0 — FreeRTOS   ║
╚══════════════════════════════════════╝
[BOOT] Queues created.
[SENSOR] HX711 ready, tared.
[BUTTON] Interrupt attached on GPIO0
[FSM] → ARMED
[BOOT] All tasks spawned. FreeRTOS scheduler running.
[WiFi] Connecting to "Milo"...
[MQTT] ClientID : ESP32_A1B2C3
[MQTT] Sub topic: chongtrom/A1B2C3/control
[Schedule] Loaded from NVS: active=0, time=-1:-1
[Schedule] 07:30:00 | Alarm=-1:-1 | Active=NO
```

---

## 9. Hướng dẫn dùng MQTT

### 9.1 Tìm topic của bạn

Xem Serial Monitor sau khi boot:
```
[MQTT] Sub topic: chongtrom/A1B2C3/control
[MQTT] Pub topic: chongtrom/A1B2C3/status
```

### 9.2 MQTT Client gợi ý

- **Desktop**: [MQTT Explorer](http://mqtt-explorer.com/) (miễn phí)
- **Mobile**: IoT MQTT Panel (Android/iOS)
- **Broker**: `broker.hivemq.com:1883` (public, không cần tài khoản)

### 9.3 Danh sách lệnh

Publish tới topic `chongtrom/{MAC}/control`:

| Lệnh | Chức năng |
|------|-----------|
| `ON` | Bật hệ thống (IDLE → ARMED) |
| `OFF` | Tắt hệ thống (về IDLE) |
| `SCH_ON` | Bật chế độ hẹn giờ |
| `SCH_OFF` | Tắt chế độ hẹn giờ |
| `SET_TIME:07:30` | Đặt hẹn giờ bật lúc 07:30 (UTC+7) |

### 9.4 Subscribe nhận trạng thái

Subscribe tới `chongtrom/{MAC}/status` → nhận: `IDLE` / `ARMED` / `ALERT`

---

## 10. Cấu hình Blynk

### 10.1 Tạo Template trên Blynk Console

1. Vào https://blynk.cloud → New Template
2. Chọn Hardware: **ESP32**, Connection: **WiFi**
3. Tạo Datastreams:

| Virtual Pin | Tên | Kiểu | Ghi chú |
|-------------|-----|------|---------|
| V0 | Arm Switch | Integer (0/1) | Button widget |
| V1 | Status Text | String | Label widget |
| V2 | Weight | Double | Gauge widget (0–5000g) |

4. Tạo Event: `thief_alert` với notification

### 10.2 Tạo Dashboard (Mobile)

- **Button** → V0: chế độ Switch → ARM / DISARM
- **Label** → V1: hiển thị IDLE / ARMED / ALERT
- **Gauge** → V2: hiển thị cân nặng (gram)

---

## 11. Troubleshooting

| Triệu chứng | Nguyên nhân | Giải pháp |
|-------------|-------------|-----------|
| Cân luôn báo 0 | Sai chân DOUT/SCK | Kiểm tra PIN_HX711_DOUT/SCK trong config.h |
| Cân báo số âm lớn | Sai calibration_factor | Đổi dấu: `LOADCELL_CALIB_FACTOR = +231.15f` |
| Không kết nối WiFi | Sai SSID/pass | Kiểm tra WIFI_SSID, WIFI_PASS trong config.h |
| Không nhận MQTT | Topic sai | Xem log Serial để lấy đúng topic có MAC |
| Blynk không connect | Sai Auth Token | Kiểm tra BLYNK_AUTH_TOKEN trong config.h |
| Báo động ngay khi bật | Ngưỡng quá cao | Giảm WEIGHT_THRESHOLD_G hoặc calibrate lại |
| Hẹn giờ không chạy | NTP chưa sync | Đợi 30s sau khi có WiFi; xem log Schedule |
| `[FATAL] Queue creation failed` | Heap không đủ | Giảm stack size trong config.h |

---

## 📐 Thư viện sử dụng

| Thư viện | Mục đích | License |
|----------|----------|---------|
| `esp32 Arduino Core` | FreeRTOS, WiFi, Preferences, time.h | LGPL |
| `Blynk` | Cloud IoT platform | MIT |
| `PubSubClient` | MQTT client | MIT |
| `HX711` (bogde) | Load cell ADC driver | MIT |

---

*Phiên bản: 2.0 — Refactored với FreeRTOS kiến trúc modular*
*Môn: Lập trình nhúng — ESP32 IoT System*
