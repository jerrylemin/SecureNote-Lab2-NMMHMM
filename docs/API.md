# API nội bộ SecureNote

Tất cả endpoint dùng HTTPS và prefix /api/v1. Qt client pin chứng chỉ SHA-256 xác nhận độc lập và giữ fragment URL chia sẻ ở máy khách. Request xác thực dùng Bearer JWT trong header Authorization. Các token và trường ciphertext JSON truyền với base64 phù hợp từng giao thức.

| Endpoint | Phương thức | Ý nghĩa |
|---|---|---|
| /server/health | GET | Liveness của listener HTTPS |
| /auth/register | POST | username, password và hai public identity key |
| /auth/login | POST | Username/mật khẩu, trả access và refresh token |
| /auth/refresh | POST | Đổi refresh token một lần |
| /auth/logout | POST | Thu hồi phiên từ access token |
| /auth/password | POST | Đổi mật khẩu và thu hồi các phiên tài khoản |
| /users/identity | POST | Tra public identity key bằng username |
| /notes | GET, POST, DELETE | Liệt kê active/trash, tạo draft hoặc soft delete theo ID |
| /notes/metadata | PUT | Ghi metadata đã mã hóa cho owner |
| /notes/restore | POST | Khôi phục ghi chú đã xóa mềm |
| /notes/chunk | GET, PUT | Truyền ciphertext của owner theo id, offset |
| /shares/create | POST | Lưu policy chia sẻ và encrypted envelope |
| /shares/redeem | POST | Xác minh capability, recipient, mật khẩu và cấp ticket |
| /shares/chunk | POST | Đọc ciphertext theo ticket và offset |
| /shares/revoke | POST | Hủy quyền truy cập các chunk tiếp theo |

Chunk tối đa 1 MiB. Tệp SNF1 dùng giới hạn plaintext 1 GiB mặc định. Các endpoint xử lý share có password dùng worker giới hạn số việc đồng thời. SQLite lưu token hash và policy. Trình xử lý không nhận DEK, tên tệp plaintext hoặc private key.
