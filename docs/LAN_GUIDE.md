# Nghiệm thu LAN

Trạng thái nghiệm thu trên hai máy vật lý: **chưa xác minh**.

1. Chép cùng bản Release của SecureNote.exe sang hai máy Windows x64 rồi mở tệp trên mỗi máy.
2. Kết nối hai máy vào cùng Wi-Fi hoặc Ethernet tin cậy. Trên máy A, đặt hồ sơ mạng thành **Private** trong Cài đặt Windows nếu ứng dụng yêu cầu.
3. Trên máy A, nhấn **Host LAN**. Khi Windows yêu cầu cấp quyền, chấp thuận để SecureNote thêm quy tắc cho chính tệp EXE trên mạng Private và subnet nội bộ. Ứng dụng tự chọn cổng và hiển thị địa chỉ cùng fingerprint.
4. Trên máy B, nhấn **Join LAN**. Đối chiếu fingerprint SHA-256 hiển thị trên máy A qua kênh tin cậy rồi nhập fingerprint và đăng nhập. Thử một fingerprint sai và ghi nhận yêu cầu bị từ chối.
5. Đăng ký hai tài khoản, tải một tệp nhị phân ở A. Tạo liên kết công khai và xác minh tải ở B khi chưa đăng nhập.
6. Với chia sẻ riêng tư, đăng nhập B, chuyển fingerprint bộ khóa của B sang A qua kênh độc lập, rồi tạo liên kết dành cho B. Đối chiếu khóa ký A khi mở ở B.
7. Tính SHA-256 của tệp trước upload và sau download. Ghi nhận kích thước, mã hash, phiên bản EXE, cổng, kết quả discovery và kết quả hai cách truy cập.
8. Kiểm tra mật khẩu sai, lượt thứ hai khi giới hạn một lượt, URL đã hết hạn và URL sau thu hồi. Kết quả hợp lệ là máy B không nhận được tệp mới.
9. Dừng và khởi động lại A. Kiểm tra tệp còn trong danh sách chủ sở hữu và xác minh quyền của liên kết cũ được thực thi đúng trạng thái đã lưu.

## Khi mất kết nối

- Nếu Join LAN không tìm thấy máy chủ, xác nhận hai máy ở cùng subnet IPv4 và Host LAN vẫn chạy trên mạng Private. Kiểm tra router hoặc điểm truy cập có bật chế độ cô lập thiết bị hay không. Có thể nhập địa chỉ HTTPS và fingerprint hiển thị trên máy A.
- Nếu IP máy A thay đổi, client tìm lại host và chỉ chuyển đích khi fingerprint TLS khớp giá trị đã xác nhận. Thực hiện lại thao tác đã báo thất bại sau khi kết nối được khôi phục. Nếu fingerprint thay đổi, xác minh lại với máy A qua kênh độc lập trước khi kết nối.
- Khi nghiệm thu, ghi riêng kết quả của hộp thoại Firewall, discovery, xác minh TLS và khôi phục sau đổi IP.

Trong biên bản chỉ ghi tên test, kết quả, mã hash tệp kiểm thử và ảnh đã che dữ liệu nhạy cảm. Không ghi tài khoản thật, mật khẩu, token, hoặc fragment.
