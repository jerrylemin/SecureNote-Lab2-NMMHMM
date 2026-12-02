# Nghiệm thu LAN

Trạng thái nghiệm thu trên hai máy vật lý: **chưa xác minh**.

1. Chép cùng bản Release của SecureNote.exe sang hai máy Windows x64. Chạy Get-FileHash -Algorithm SHA256 trên cả hai máy và so sánh.
2. Kết nối vào cùng mạng riêng. Máy A chọn **Host LAN** và cổng 8443. Sao chép địa chỉ và fingerprint hiển thị trên máy A qua một kênh độc lập.
3. Nếu Windows Firewall chặn kết nối, chỉ cho phép chương trình với mạng Private và LocalSubnet. Script Configure-Firewall.ps1 hỗ trợ tạo hai rule riêng cho TCP HTTPS và UDP discovery 45542 khi chạy với quyền Administrator.
4. Máy B chọn **Join LAN** hoặc nhập địa chỉ trực tiếp. Đối chiếu fingerprint với máy A rồi mới đăng nhập. Thử một fingerprint sai và ghi nhận yêu cầu bị từ chối.
5. Đăng ký hai tài khoản, tải một tệp nhị phân ở A. Tạo liên kết công khai và xác minh tải ở B khi chưa đăng nhập.
6. Với chia sẻ riêng tư, đăng nhập B, chuyển fingerprint bộ khóa của B sang A qua kênh độc lập, rồi tạo liên kết dành cho B. Đối chiếu khóa ký A khi mở ở B.
7. Tính SHA-256 của tệp trước upload và sau download. Ghi nhận kích thước, mã hash, phiên bản EXE, cổng, kết quả discovery và kết quả hai cách truy cập.
8. Kiểm tra mật khẩu sai, lượt thứ hai khi giới hạn một lượt, URL đã hết hạn và URL sau thu hồi. Kết quả hợp lệ là máy B không nhận được tệp mới.
9. Dừng và khởi động lại A. Kiểm tra tệp còn trong danh sách chủ sở hữu và xác minh quyền của liên kết cũ được thực thi đúng trạng thái đã lưu.

Trong biên bản chỉ ghi tên test, kết quả, mã hash tệp kiểm thử và ảnh đã che dữ liệu nhạy cảm. Không ghi tài khoản thật, mật khẩu, token, hoặc fragment.
