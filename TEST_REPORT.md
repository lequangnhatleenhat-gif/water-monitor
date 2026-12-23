# Kết quả kiểm thử web và ESP32 — 23/12/2026

## Trạng thái bàn giao

- Web: https://water-monitor-cgci.onrender.com — Render Live, backend commit e74b0b5, API protocol 2.
- ESP32-D0WD-V3, flash 4 MB, USB CH340 COM4, Serial 115200.
- Đã nạp firmware mới và bản tối ưu giữ kết nối HTTPS; esptool xác minh dữ liệu ghi thành công.
- Chip dùng mạng test Xiaomi 13 ở 2,4 GHz. Mạng cũ XETUHANH1 và mật khẩu được giữ trong secrets.h, chưa đổi trở lại.
- Cuối lượt test: connected=true, pumpMode=AUTO, waterThreshold=70, tiltThreshold=5, pumpRunning=false,
  revision=11, appliedRevision=11, controlPending=false.

## Đã kiểm tra thực tế

1. Wi-Fi kết nối, đồng bộ thời gian NTP, HTTPS xác thực CA và POST /api/status trả HTTP 200.
2. HC-SR04 hiệu chuẩn thành công; khoảng cách mốc khoảng 20,77 cm, mực nước hiện gần 0%.
3. MPU6050 trả số đo góc X/Y thực tế; web hiển thị ESP32 ONLINE, hai cảm biến OK.
4. API điều khiển không có khóa bị từ chối HTTP 401.
5. Lệnh đổi ngưỡng 71% / 6 độ: ESP32 nhận và trả appliedRevision=5.
6. Lệnh ON: Serial có DA BAT MAY BOM, telemetry pumpRunning=true và appliedRevision=6.
7. Lệnh OFF: Serial có DA TAT MAY BOM, telemetry pumpRunning=false và appliedRevision=7.
8. Khôi phục AUTO, 70% / 5 độ: ESP32 xác nhận appliedRevision=8, relay tắt.
9. API lịch sử đọc được 187 bản ghi tại thời điểm test.
10. Script scripts/verify-live.mjs --allow-relay kết thúc exit code 0 sau tối ưu.

Thời gian tới telemetry xác nhận trong lượt sau tối ưu: đổi ngưỡng khoảng 5,5 giây,
ON khoảng 5,5 giây, OFF khoảng 6,4 giây, khôi phục cấu hình khoảng 5,4 giây.
Số đo phụ thuộc mạng và chu kỳ lấy mẫu, không phải cam kết thời gian đáp ứng.
Lượt đầu có một lần mạng gián đoạn làm quá hạn chờ xác nhận khôi phục; kiểm tra lại cho thấy chip đã nhận AUTO.
Bản giữ kết nối HTTPS được nạp sau đó và toàn bộ lượt kiểm thử lại thành công.

## Cảnh báo cảm biến quan sát được

Sau lần nạp cuối, góc X khoảng -5,2 đến -5,5 độ so với mốc hiệu chuẩn.
Ở ngưỡng 5 độ, trạng thái LANDSLIDE; tăng tạm ngưỡng lên 6 độ chuyển SAFE;
khôi phục 5 độ lại LANDSLIDE. Relay vẫn tắt: nghiêng đơn thuần không tự bật bơm.
Cần đặt cảm biến ở vị trí mốc, giữ yên khi khởi động/hiệu chuẩn nếu muốn đánh giá trạng thái an toàn ban đầu.
Không tự thay ngưỡng để che cảnh báo.

## Kiểm thử phần mềm

- Maven integration test: 1 luồng tích hợp, 0 lỗi; dùng H2 riêng, không tác động dữ liệu Supabase.
  Bao gồm phân quyền admin/device, input không hợp lệ không sửa một phần cấu hình,
  không báo relay ON khi chỉ mới gửi lệnh, xác nhận revision, lưu cấu hình qua khởi tạo lại,
  lệnh tay hết hạn, API health và history.
- React/Vite build thành công; Docker tự build React trước khi đóng gói backend.
- Firmware core ESP32 4.0.0, ArduinoJson 7.4.3, Blynk, LiquidCrystal_I2C;
  bản cuối dùng 1.229.143 byte chương trình (93% phân vùng ứng dụng), 54.580 byte biến toàn cục (16%).
- PWA có service worker cho giao diện; API không được cache, mất mạng không giả trạng thái online.

## Giới hạn

Xác nhận relay dựa vào GPIO và Serial từ ESP32. Chưa có cảm biến lưu lượng/dòng điện để chứng minh bơm chảy nước.
Chưa thực hiện thử ngập thật, thử tải bơm kéo dài hoặc thử mất Wi-Fi trên mạch.
Fail-safe mất phản hồi trên 15 giây trở về AUTO có trong firmware; thời hạn lệnh tay 2 phút được kiểm tra trong test backend.
Không đổi mật khẩu Supabase trong lần này; mật khẩu từng xuất hiện trong lịch sử Git cần chủ dự án đổi riêng.

## Sao lưu và đổi về Wi-Fi cũ

Bản flash trước khi nạp nằm ngoài Git tại:
D:/DoAnTotnghiep/device-backups/esp32-before-test-20261223.bin

Không cần khôi phục firmware cũ để dùng lại mạng cũ. Khi người dùng yêu cầu,
đổi USE_ORIGINAL_WIFI từ 0 sang 1 trong firmware/water_monitor/water_monitor.ino,
biên dịch và nạp lại. Vẫn giữ giao thức web mới và các bản sửa.
Khóa người điều khiển nằm ở .env.local (không đưa lên Git); đã điền vào phiên web đang mở.

## Lượt bật ngắn sau khi người dùng cấp điện cho bơm

Người dùng xác nhận đã nghe relay đóng/ngắt ở lượt trước, sau đó xác nhận đã cấp điện để thử bơm.
Đã gửi ON revision 9 và nhận telemetry relay ON; gửi OFF revision 10 và nhận relay OFF; trả AUTO revision 11.
Chưa có xác nhận quan sát bơm chảy nước từ người dùng.

## Cập nhật theo yêu cầu chủ dự án

Đã bỏ khóa điều khiển web và yêu cầu X-Admin-Key. GET/POST /api/control công khai; người có link có thể điều khiển. POST /api/status vẫn yêu cầu khóa ESP32. Không cần nạp lại chip cho thay đổi này.

## Kiểm tra sau deploy bỏ khóa và trả Wi-Fi cũ — 24/12/2026

Giao diện public không còn ô khóa; GET/POST /api/control không yêu cầu khóa.
Chip online qua Xiaomi 13 và xác nhận thay ngưỡng 71%/6 độ (revision 12), rồi khôi phục AUTO 70%/5 độ, relay tắt (revision 13, ack 13). Không bật bơm trong lượt này.
Đã chuyển USE_ORIGINAL_WIFI=1, biên dịch và nạp thành công qua COM4; esptool xác minh dữ liệu ghi.
Serial xác nhận chip tìm XETUHANH1, hiệu chuẩn cảm biến thành công. Chưa kết nối được Wi-Fi cũ do hotspot đó chưa có tại nơi test; cần bật XETUHANH1 ở 2,4 GHz với mật khẩu cũ để chip tự online.
Bản firmware vẫn dùng server water-monitor-cgci.onrender.com và giữ toàn bộ chức năng web–chip mới.
