# 📊 Đánh giá cải tiến: v1 (Monolithic) vs v2 (FreeRTOS Modular)

> Phân tích kỹ thuật chi tiết những thay đổi từ phiên bản gốc (`sketch_apr16a.ino`) sang kiến trúc FreeRTOS modular.

---

## 1. Tổng quan thay đổi

| Tiêu chí | v1 (Cũ) | v2 (Mới) | Cải thiện |
|----------|---------|----------|-----------|
| Số file | 5 files | 18 files | Modular hóa |
| Kiến trúc | Monolithic | FreeRTOS multi-task | ✅ Đúng chuẩn nhúng |
| Blocking code | Nhiều chỗ | Không có | ✅ Non-blocking hoàn toàn |
| Offline capable | ❌ Treo khi mất WiFi | ✅ Hoạt động offline | ✅ Fault-tolerant |
| State machine | ❌ Không có (dùng flag) | ✅ FSM 3 trạng thái | ✅ |
| Bảo mật MQTT | ❌ Topic cố định | ✅ Topic theo MAC | ✅ |
| Lọc nhiễu cân | ❌ Không có | ✅ EMA filter | ✅ |
| Tái sử dụng code | ❌ Thấp | ✅ Cao | ✅ |

---

## 2. So sánh từng vấn đề kỹ thuật

---

### 2.1 ❌ Vấn đề: `Blynk.begin()` Blocking

#### Code cũ (v1)
```cpp
// sketch_apr16a.ino — setup()
void setup() {
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);  // ← BLOCKING!
  // Nếu không có WiFi hoặc Blynk server lỗi
  // → chương trình kẹt MÃI tại đây
  // → HX711 KHÔNG BAO GIỜ được init
  // → Hệ thống chống trộm KHÔNG hoạt động
  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
}
```

**Hậu quả**: Mang hệ thống đến chỗ không có WiFi → cắm điện → không làm gì cả.

#### Code mới (v2)
```cpp
// tasks/BlynkTask.cpp
void blynkTask(void* pvParameters) {
  Blynk.config(BLYNK_AUTH_TOKEN);  // ← Chỉ cấu hình, KHÔNG connect

  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!Blynk.connected()) {
        Blynk.connect(3000);        // ← Timeout 3s, không treo task khác
      } else {
        Blynk.run();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));  // ← Nhường CPU cho tasks khác
  }
}
```

**Kết quả**: Cảm biến và còi hoạt động ngay lập tức. Blynk tự kết nối khi có mạng.

---

### 2.2 ❌ Vấn đề: `getLocalTime()` Block 5 Giây

#### Code cũ (v1)
```cpp
// ScheduleControl.cpp
void handleSchedule() {
  struct tm ti;
  if (!getLocalTime(&ti)) {
    // getLocalTime() mặc định đợi 5000ms nếu không có giờ
    // → Mỗi lần mất mạng: loop() bị trễ 5 GIÂY
    // → Trong 5 giây đó: cân không đọc, còi không kêu kịp
    Serial.println("Dang cho Internet cap nhat gio...");
    return;
  }
}
```

**Hậu quả**: Kẻ trộm lấy đồ trong 5 giây, hệ thống không phản hồi.

#### Code mới (v2)
```cpp
// tasks/ScheduleTask.cpp
if (!getLocalTime(&ti, 10)) {   // ← Timeout CHỈ 10ms
  // Trả về false ngay lập tức nếu NTP chưa sync
  // Task khác KHÔNG bị ảnh hưởng
  vTaskDelay(pdMS_TO_TICKS(1000));
  continue;
}
```

**Kết quả**: NTP chậm / mất mạng → ScheduleTask tự retry sau 1s. SensorTask vẫn chạy đều 200ms.

---

### 2.3 ❌ Vấn đề: MQTT Reconnect Blocking

#### Code cũ (v1)
```cpp
// network/MqttMangager.cpp (typo cũ)
void reconnectMQTT() {
  while (!client.connected()) {     // ← Vòng lặp vô hạn
    if (client.connect("ESP32Client")) {
      client.subscribe(MQTT_TOPIC);
    } else {
      delay(2000);                  // ← Block 2 giây TRONG vòng lặp vô hạn
      // → Nếu MQTT broker chết: toàn bộ hệ thống ĐỨNG
    }
  }
}
```

#### Code mới (v2)
```cpp
// network/MqttManager.cpp
void ensureMqtt() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (s_client.connected()) { s_client.loop(); return; }

  unsigned long now = millis();
  if (now - s_lastReconnect < MQTT_RECONNECT_INTERVAL_MS) return;
  // ↑ Chỉ thử lại sau 5 giây — không block gì cả

  s_lastReconnect = now;
  if (s_client.connect(s_clientId)) {
    s_client.subscribe(s_topicControl);
  }
  // Dù thành công hay thất bại → hàm vẫn return ngay
}
```

**So sánh thời gian block**:

| Tình huống | v1 | v2 |
|-----------|----|----|
| MQTT broker down | ∞ (treo mãi) | 0ms (skip, retry sau 5s) |
| WiFi mất | ∞ (treo mãi) | 0ms (check status rồi return) |
| Kết nối thành công | ~200ms | ~200ms |

---

### 2.4 ❌ Vấn đề: Đọc Cân Chậm và Nhiễu

#### Code cũ (v1)
```cpp
// sketch_apr16a.ino
float weight = scale.get_units(5);  // ← Đọc 5 mẫu, lấy trung bình
// HX711 chạy 10Hz → 5 mẫu = 500ms
// → Mỗi vòng loop() tốn 500ms chỉ để đọc cân
// → Thời gian phản hồi tối thiểu: 500ms + các thứ khác
```

#### Code mới (v2)
```cpp
// drivers/Sensor.cpp
float readWeightEMA() {
  float raw = scale.get_units(1);   // ← Chỉ 1 mẫu = 100ms
  // EMA filter: giảm nhiễu mà không cần nhiều mẫu
  s_emaWeight = (1.0f - WEIGHT_EMA_ALPHA) * s_emaWeight
              +          WEIGHT_EMA_ALPHA  * raw;
  //          = 0.8 × giá_trị_cũ + 0.2 × giá_trị_mới
  return s_emaWeight;
}
```

**So sánh hiệu suất**:

| Tiêu chí | v1 | v2 |
|---------|----|-----|
| Thời gian đọc 1 lần | 500ms | 100ms |
| Tần suất đọc tối đa | 2 Hz | 5–10 Hz |
| Lọc nhiễu | Trung bình 5 mẫu | EMA liên tục |
| Thời gian phản hồi tối thiểu | ~500ms | ~200ms |

---

### 2.5 ❌ Vấn đề: Không có State Machine

#### Code cũ (v1)
```cpp
// sketch_apr16a.ino — quản lý bằng flags rời rạc
bool isSystemArmed = true;
bool isAlertActive = false;
unsigned long lastObjectDetectedTime = 0;

void loop() {
  if (isSystemArmed) {
    if (scale.is_ready()) {
      float weight = scale.get_units(5);
      if (weight >= threshold_weight) {
        lastObjectDetectedTime = millis();
        if (isAlertActive) stopAlert();       // ← Logic rối: tại sao đang alert mà vật lại có?
        else { /* LED xanh */ }
      } else {
        if (millis() - lastObjectDetectedTime > delayTime) {
          if (!isAlertActive) startAlert();
        }
      }
    }
  } else {
    if (isAlertActive) stopAlert();
    // ← Tắt hết LED — nhưng không clear lastObjectDetectedTime!
  }
}
```

**Vấn đề logic**: Khi `isAlertActive=true` mà vật được đặt trở lại → gọi `stopAlert()` thay vì về ARMED. Code không rõ ràng về state transitions.

#### Code mới (v2)
```cpp
// core/StateMachine.cpp — FSM rõ ràng
static void _applyState(SystemState_t newState) {
  if (newState == s_state) return;   // Idempotent
  s_state = newState;

  switch (s_state) {
    case STATE_IDLE:  stopAlarm(); setIdleLEDs();  break;
    case STATE_ARMED: stopAlarm(); setArmedLEDs(); break;
    case STATE_ALERT: triggerAlarm();              break;
  }
}

static void _handleWeightUpdate(float weight) {
  if (s_state != STATE_ARMED) return;   // Chỉ xử lý khi đang ARMED

  if (weight >= WEIGHT_THRESHOLD_G) {
    s_objectPresent = true;             // Reset timer
    s_objectGoneAt  = 0;
  } else {
    if (s_objectPresent) {
      s_objectPresent = false;
      s_objectGoneAt  = millis();       // Bắt đầu đếm
    } else if ((millis() - s_objectGoneAt) >= WEIGHT_ABSENT_DELAY_MS) {
      _applyState(STATE_ALERT);         // Chỉ chuyển ALERT sau đủ thời gian
    }
  }
}
```

**Lợi ích FSM**:
- Mỗi state có hành vi rõ ràng, không bị overlap
- Transition chỉ xảy ra 1 lần (idempotent check)
- Dễ thêm state mới (ví dụ: `STATE_TAMPER`, `STATE_TEST`)
- Dễ debug: log rõ từng transition

---

### 2.6 ❌ Vấn đề: Bảo mật MQTT Yếu

#### Code cũ (v1)
```cpp
// MqttControl.cpp
const char* mqtt_server = "broker.hivemq.com";
// Topic cố định — bất kỳ ai cũng có thể:
mqttClient.subscribe("chongtrom/control");
// → Gửi "OFF" → hệ thống chống trộm bị tắt từ xa
// → Gửi "ON" → báo động giả liên tục
```

#### Code mới (v2)
```cpp
// network/MqttManager.cpp
uint8_t mac[6];
WiFi.macAddress(mac);
snprintf(s_topicControl, sizeof(s_topicControl),
         "chongtrom/%02X%02X%02X/control",
         mac[3], mac[4], mac[5]);
// Topic ví dụ: "chongtrom/A1B2C3/control"
// → Unique per chip, không thể đoán được
```

**So sánh bảo mật**:

| Tiêu chí | v1 | v2 |
|---------|----|-----|
| Topic | Cố định, ai cũng biết | Dùng MAC, khó đoán |
| Client ID | `"ESP32_AntiTheft_Client"` (cố định) | `ESP32_{MAC}` (unique) |
| Xác thực | Không | Không (cần nâng cấp thêm TLS) |
| Rủi ro bị tấn công | Cao | Trung bình |

---

### 2.7 ❌ Vấn đề: Dùng `extern` Kết nối Trực Tiếp

#### Code cũ (v1)
```cpp
// MqttControl.cpp
extern bool isSystemArmed;      // ← Trỏ trực tiếp vào biến của .ino
extern void armSystem(bool arm);

// ScheduleControl.cpp
extern void armSystem(bool arm);  // ← Lại extern lần nữa
```

**Hậu quả**:
- Tất cả files phụ thuộc lẫn nhau qua `extern`
- Không thể test từng module riêng lẻ
- Thay đổi tên biến → phải sửa tất cả files

#### Code mới (v2)
```cpp
// Không có extern nào giữa modules
// MqttTask gửi command qua queue:
SystemEvent_t evt = { .type = EVT_MQTT_ARM, .data.armState = true };
xQueueSend(eventQueue, &evt, 0);

// ScheduleTask tương tự:
SystemEvent_t evt = { .type = EVT_SCHEDULE_ARM };
xQueueSend(eventQueue, &evt, 0);

// StateMachine nhận và xử lý — không cần biết ai gửi
```

**Nguyên tắc đạt được**: *Separation of Concerns* — mỗi module chỉ biết về interface của mình.

---

### 2.8 ❌ Vấn đề: `isScheduleActive = true` Hard-code

#### Code cũ (v1)
```cpp
// ScheduleControl.cpp
void setupNTP() {
  prefs.begin("alarm", false);
  isScheduleActive = prefs.getBool("active", false);  // ← Đọc từ NVS
  // ...
  isScheduleActive = true;  // ← ÉP NÓ LUÔN BẬT — ghi đè giá trị vừa đọc!
  // → NVS persistence vô nghĩa
  // → Không tắt được schedule từ MQTT
  Serial.println("[NTP] DA EP CHE DO HEN GIO SANG ON!");
}
```

#### Code mới (v2)
```cpp
// tasks/ScheduleTask.cpp
static void _loadFromNVS() {
  Preferences prefs;
  prefs.begin("alarm", true);
  s_active = prefs.getBool("active", false);  // ← Đọc và GIỮ nguyên
  s_hour   = prefs.getInt("h",  -1);
  s_minute = prefs.getInt("m",  -1);
  prefs.end();
}
// Không có dòng nào ghi đè s_active sau đó
```

---

## 3. So sánh kiến trúc tổng thể

### v1: Monolithic Loop

```
loop() {                         Thời gian mỗi vòng:
  Blynk.run();          ~5ms    ┐
  handleMQTT();         ~200ms  │ Nếu MQTT mất: ∞
  handleSchedule();     ~5000ms │ Nếu NTP miss: 5000ms
  scale.get_units(5);   ~500ms  │
  delay(100);           100ms   ┘
  ─────────────────────────────
  Tổng tối thiểu:       ~5805ms/vòng khi mất mạng
}
```

### v2: FreeRTOS Multi-Task

```
SensorTask (P3):  Đọc cân + FSM    200ms cố định (vTaskDelayUntil)
MqttTask   (P2):  WiFi+MQTT loop   100ms, yield nếu không có gì làm
BlynkTask  (P2):  Blynk.run()       50ms, yield khi Blynk offline
ScheduleTask(P1): NTP check        500ms, non-blocking

→ SensorTask KHÔNG BAO GIỜ bị chặn bởi network tasks
→ Thời gian phản hồi sensor: ĐẢM BẢO ≤ 200ms
```

---

## 4. Đánh giá theo tiêu chí môn Lập trình nhúng

| Tiêu chí | v1 | v2 | Điểm cải thiện |
|----------|----|----|----------------|
| **Real-time** | ❌ Không đảm bảo | ✅ Guaranteed 200ms | +++ |
| **Modularity** | ❌ 1 file 87 dòng | ✅ 18 files, tách rõ layers | +++ |
| **Fault Tolerance** | ❌ Treo khi mất mạng | ✅ Hoạt động offline | +++ |
| **ISR Usage** | ⚠️ Có nhưng chỉ toggle flag | ✅ ISR → Queue (đúng chuẩn RTOS) | ++ |
| **Resource Management** | ❌ Không rõ ràng | ✅ Stack/Priority được tính toán | ++ |
| **State Management** | ❌ Dùng flag rời rạc | ✅ Formal FSM | +++ |
| **Thread Safety** | ❌ Không cần (1 thread) | ✅ Queue-based, no data race | +++ |
| **Persistence (NVS)** | ⚠️ Có nhưng bị ghi đè | ✅ Đọc/ghi đúng | + |
| **Security** | ❌ Topic cố định | ✅ MAC-based topic | ++ |
| **Code Quality** | ❌ Comment tiếng Việt không chuẩn | ✅ Tài liệu rõ ràng | ++ |

### Tổng kết: **8/10 tiêu chí được cải thiện đáng kể**

---

## 5. Những hạn chế còn lại (Có thể cải thiện tiếp)

| Hạn chế | Giải pháp đề xuất |
|---------|------------------|
| MQTT không có TLS/SSL | Dùng `WiFiClientSecure` với HiveMQ Cloud (free tier) |
| Blynk và MQTT cùng dùng network | Có thể thêm semaphore nếu xảy ra conflict |
| WiFi password lưu plaintext | Dùng `WiFiManager` lib để nhập qua web portal |
| Không có watchdog timer | Thêm `esp_task_wdt_init()` để reset nếu task treo |
| Calibration cân cố định | Cho phép calibrate qua MQTT/Blynk command |
| Không có unit test | Thêm mock hardware để test StateMachine offline |

---

*File này được tạo để phục vụ báo cáo đồ án môn Lập trình nhúng.*
*So sánh dựa trên code gốc `sketch_apr16a.ino` và kiến trúc refactored v2.0*
