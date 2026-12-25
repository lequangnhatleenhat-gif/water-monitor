# Thông báo web và email

Thông báo trên web/app web iPhone trượt từ trên xuống khi trạng thái thay đổi: ngập, sạt lở, cả hai hoặc trở lại an toàn. Tối đa bốn thông báo, mới nhất ở trên, tự ẩn sau 10 giây hoặc bấm đóng. Mở web khi đang có cảnh báo cũng hiện thông báo; các lần lấy dữ liệu lặp lại không tạo thêm. Lịch sử cảnh báo vẫn lưu trên server. Đây là thông báo trong trang khi đang mở, không phải push của iOS khi đóng app.

Email dùng Resend HTTP API qua HTTPS, không dùng Blynk hoặc SMTP bị chặn trên Render Free. Khi chưa cấu hình, tính năng email tắt và web vẫn hoạt động bình thường.

Khi còn nguy hiểm, web đang hiển thị sẽ nhắc lại khoảng mỗi 15 giây, dùng dữ liệu vừa nhận trong vòng 8 giây. Không nhắc dựa trên dữ liệu cũ khi mất mạng, không tạo hàng loạt thông báo bù khi quay lại trang. Khi an toàn, dừng nhắc. Blynk gửi ngay khi bắt đầu đợt nguy hiểm rồi nhắc lại mỗi 60 giây, tối đa 3 lần tổng cộng cho đợt đó; chuyển giữa ngập/sạt lở/cả hai vẫn là cùng đợt. Trở lại an toàn mới đặt lại số lần. Có khoảng cách tối thiểu 5 giây giữa hai đợt để tránh spam khi cảm biến dao động. Firmware lưu giới hạn 90 sự kiện/ngày UTC vào ESP32 để không mất bộ đếm khi khởi động lại.

Để Blynk hiện push khi đóng app: trong template, bật Notifications/Push cho cả `canhbaolulut`, `canhsatlo`, `lulu_satlo`, chọn người nhận và cho phép thông báo Blynk trong iPhone. Event Counter đặt 1; Limit Period không lớn hơn 1 phút nếu muốn nhận lần nhắc mỗi phút. Firmware gọi logEvent không chứng minh điện thoại đã nhận push; còn phụ thuộc kết nối, giới hạn Blynk và cài đặt tài khoản. Tắt còi ESP32 không tắt các thông báo này. Email vẫn theo giới hạn 10 phút mỗi loại, không gửi mỗi 15 giây.

## Cấu hình Render Environment

| Biến | Giá trị |
| --- | --- |
| `WATER_EMAIL_ENABLED` | `true` |
| `WATER_ALERT_EMAIL` | Email người nhận |
| `RESEND_API_KEY` | Khóa API Resend, nhập trực tiếp vào Render; không commit vào Git |
| `WATER_EMAIL_FROM` | Mặc định `onboarding@resend.dev` |

Không cần mật khẩu Gmail. Nếu chưa có tên miền gửi đã xác minh, dùng tài khoản Resend đăng ký bằng chính email nhận; sender thử nghiệm chỉ gửi được tới email chủ tài khoản. Muốn gửi cho người khác cần xác minh tên miền theo yêu cầu Resend. Gói Free và giới hạn xem tại https://resend.com/pricing.

Email chỉ tạo khi chuyển sang FLOOD/LANDSLIDE/BOTH; không gửi mỗi lần chip POST dữ liệu. Giới hạn mỗi loại cảnh báo cách nhau 10 phút, tổng tối đa 20 email/ngày UTC từ ứng dụng này. Hàng đợi lưu PostgreSQL để tồn tại qua restart. Lỗi mạng/429/5xx thử lại tối đa 5 lần với cùng Idempotency-Key; lỗi cấu hình 4xx cần sửa cài đặt. Mail quá 1 giờ không gửi nữa. API chấp nhận gửi không đảm bảo thư đã tới Inbox: kiểm tra Spam và trạng thái giao thư tại Resend.

`GET /api/notifications/status` chỉ trả `emailConfigured`, không lộ địa chỉ hoặc khóa. `true` cho biết đã có cấu hình, không phải bằng chứng đã giao thư. Không có API gửi mail thử công khai. Để thử thực tế, tạo một chuyển trạng thái cảnh báo thật rồi kiểm tra Inbox/Spam và Resend Logs. Chưa có tài khoản/khóa thì chỉ kiểm thử tự động với máy chủ email giả tại localhost.

Email chạy trên tác vụ nền, không chặn phản hồi điều khiển ESP32. Chip cần có mạng và gửi telemetry thành công tới backend; khi Render ngủ, cảnh báo email có thể chậm tới khi server hoạt động lại. Việc tắt còi không tắt email.
