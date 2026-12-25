# Điều khiển còi ESP32

- **Âm web** chỉ bật/tắt tiếng phát trên trình duyệt hoặc web cài trên iPhone.
- **Còi ESP32** điều khiển còi gắn trên GPIO 27: `POST /api/control` với `{"buzzerEnabled":false}` để tắt, `true` để bật lại.
- Backend lưu lựa chọn trong PostgreSQL và gửi cho chip qua phản hồi `POST /api/status`. Firmware áp dụng lựa chọn cho cả cảnh báo nghiêng, nước và lỗi cảm biến. Đèn, ghi lịch sử và điều khiển bơm vẫn hoạt động.
- Chip gửi lại `buzzerEnabled` và `appliedRevision`; giao diện chỉ báo đã xác nhận sau khi nhận phản hồi của chip. Cấu hình server vẫn tồn tại qua khởi động lại; chip mặc định bật còi lúc khởi động và nhận lại cấu hình khi kết nối server.
- Cần deploy backend/giao diện và nạp lại `firmware/water_monitor/water_monitor.ino`. Firmware cũ vẫn gửi telemetry được nhưng giao diện sẽ hiện yêu cầu nạp firmware, không giả lập xác nhận tắt còi.
- Máy chủ mất kết nối: không gửi được lệnh mới. Chip giữ lựa chọn còi gần nhất cho đến khi khởi động lại hoặc nhận cấu hình mới.

Kiểm tra: `mvnw.cmd test`, build frontend bằng `npm run build`, biên dịch ESP32 bằng Arduino CLI. Sau khi nạp, tắt còi trên web và kiểm tra `actualBuzzerEnabled=false`, `appliedRevision=revision`. Kiểm tra âm thanh thực tế bằng cách nghiêng thiết bị; bật lại còi khi kết thúc nếu muốn tiếp tục cảnh báo bằng âm thanh.
