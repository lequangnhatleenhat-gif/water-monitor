# Water Monitor: triển khai và nạp ESP32

Web: https://water-monitor-cgci.onrender.com

## Wi-Fi và firmware

Firmware đang dùng: `firmware/water_monitor/water_monitor.ino`.
`USE_ORIGINAL_WIFI 0` dùng mạng test; đổi thành `1` rồi biên dịch/nạp lại để về mạng cũ.
Hai cấu hình Wi-Fi nằm trong `firmware/water_monitor/secrets.h` (bị gitignore).
Hai sketch ở thư mục cha được giữ nguyên làm bản tham chiếu; không nạp nhầm các bản cũ.
ESP32 này dùng Wi-Fi 2,4 GHz. Máy tính/điện thoại mở web có thể ở mạng khác.

Sao chép `secrets.example.h` thành `secrets.h` khi thiết lập trên máy khác.
Khóa thiết bị phải khớp WATER_DEVICE_KEY trên Render. Không đưa secrets.h hoặc .env.local lên GitHub.

Arduino libraries: Blynk, LiquidCrystal_I2C, ArduinoJson 7.4.3.
Đã dùng ESP32 Arduino core 4.0.0; HTTPS xác thực bằng bundle CA tích hợp, yêu cầu đồng bộ NTP.
Không dùng setInsecure().

## Render

Docker tự build React rồi đóng gói Spring Boot Java 21.
Cần SPRING_DATASOURCE_URL, SPRING_DATASOURCE_USERNAME, SPRING_DATASOURCE_PASSWORD,
WATER_DEVICE_KEY (ít nhất 32 ký tự).
Dùng Session pooler trong Supabase Connect để hỗ trợ IPv4; URL có dạng
jdbc:postgresql://HOST:5432/postgres?sslmode=require. Lấy username chính xác từ Connect.
Không ghi mật khẩu vào mã nguồn. Mật khẩu cũ từng xuất hiện trong lịch sử Git cần được chủ dự án đổi.

## Giao thức và xác nhận

ESP32 POST /api/status mỗi khoảng 2 giây với X-Device-Key, gửi mực nước, tình trạng cảm biến,
góc nghiêng, trạng thái GPIO relay và appliedRevision. Server trả JSON cấu hình cùng revision.
Web POST /api/control không yêu cầu khóa theo lựa chọn của chủ dự án. Ai có link đều có thể gửi lệnh điều khiển. Khóa riêng của ESP32 vẫn bảo vệ việc gửi dữ liệu.
/api/status, /api/history, /api/health là các API đọc công khai; /api/health trả protocol=2.
Ngưỡng và cấu hình lưu trong PostgreSQL. Lệnh tay ON/OFF hết hạn sau 2 phút.
Mất phản hồi server trên 15 giây: chip về AUTO, vẫn giữ ngưỡng mới nhất.
ON không bật khi cảm biến nước chưa sẵn sàng. OFF tắt relay ngay. Relay ON vẫn tuân thủ khoảng cách đóng/ngắt tối thiểu.
Server không suy đoán trạng thái bơm từ nút nhấn; web chờ telemetry và revision xác nhận.
GPIO bật không chứng minh bơm có điện/chảy nước; cần quan sát mạch thực tế.

## Kiểm thử

- `mvnw.cmd test`: database H2 riêng, kiểm tra xác thực, phân quyền, dữ liệu không hợp lệ,
  chu trình lệnh/telemetry/ack, lưu cấu hình qua khởi tạo lại, hết hạn chế độ tay, API lịch sử.
- `cd frontend` rồi `npm ci` và `npm run build`.
- Biên dịch firmware: `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/water_monitor`.
- Sau khi deploy: /api/health phải UP protocol 2. Serial 115200 phải có HTTP 200 và WEB CONTROL.
- Đổi ngưỡng trên web, chờ appliedRevision bằng revision; trả ngưỡng về 70%/5 độ sau test.
- Khi được phép thử relay: ON ngắn, kiểm tra telemetry, OFF rồi về AUTO. Đảm bảo bơm có điều kiện vận hành phù hợp.
