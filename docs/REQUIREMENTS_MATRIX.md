# Ma trận yêu cầu Lab02

| Yêu cầu đề chính thức | Module và mã nguồn | Kiểm thử và trạng thái |
|---|---|---|
| Client–server nội bộ | main.cpp, launcher/ServerProcess.cpp, server/application/Server.cpp | PASS trên loopback và IPv4 Wi-Fi của một máy. Host, dừng máy chủ, discovery qua UDP đã quan sát trong GUI |
| Đăng ký, đăng nhập, băm mật khẩu và quản lý phiên | server/auth/Accounts.cpp, server/security, client/network/ApiClient.cpp | PASS GoogleTest và HTTPS. Đã đăng ký và đăng nhập qua GUI |
| Mã hóa AES tại client, DEK riêng, giải mã | crypto/AesGcm.cpp, crypto/FileCipher.cpp, client/notes/NoteTransfer.cpp | PASS known-answer, tag và AAD sai, sai khóa, thiếu chunk, tải hơn 1 MiB và xác nhận SHA-256 plaintext |
| Diffie–Hellman và bảo vệ khóa phiên | crypto/KeyEnvelope.cpp, crypto/EnvelopeSignature.cpp, client/notes/ShareCodec.cpp | PASS HPKE X25519 với hai tài khoản, ngữ cảnh/chữ ký sai, thu hồi chặn chunk tiếp theo |
| Liệt kê, xóa ghi chú và hủy chia sẻ | server/notes/NoteStorage.cpp, server/shares/Shares.cpp | PASS danh sách, ownership và trash/restore/purge ở lớp dịch vụ. PASS thu hồi trong bài HTTPS. Đã xác nhận danh sách và xem trước trên desktop |
| URL tạm thời và cưỡng chế hết hạn | server/shares/Shares.cpp, client/ui/ShareDialogs.cpp | PASS public link không cần tài khoản, chỉ đúng recipient private, mật khẩu sai, hết hạn, vượt lượt, revoke và ticket |
| Thư mục hỗ trợ kiểm thử | project_02_test, test.bat | PASS 14/14 CTest trên MSVC Release |
| Báo cáo và cấu trúc ZIP | project_02_report, project_02_source, project_02_test | Báo cáo PDF v1.1.0 gồm 8 trang đã render. Sản phẩm bàn giao được tạo ở D:\SecureNote-Build\output |

| Đặc tả mở rộng | Bằng chứng và giới hạn |
|---|---|
| Single EXE Windows x64 | PASS dumpbin với 102 imports hệ thống. GUI mở khi PATH chỉ gồm thư mục Windows. Bản chạy thực tế trên Windows 11 Pro |
| Streaming 1 GiB mặc định | Mã hóa tệp và các request dùng chunk 1 MiB. PASS bài tích hợp hơn 1 MiB và truyền qua desktop đúng 1 GiB với SHA-256 trùng khớp |
| DPAPI và backup/restore | PASS xác thực bản sao và giữ vault đích khi sai mật khẩu |
| Local, host, join, UDP, chứng chỉ | PASS GUI host và self-discovery. PASS HTTPS với pin SHA-256 đúng và pin sai. Chưa nghiệm thu hai máy vật lý |
| GUI, locale, preview | v1.1.0 dùng tiếng Việt và giao diện tối cố định. Đã thử Local Mode, đăng ký, đăng nhập, tìm tên, upload/download đối chiếu SHA-256, hộp thoại chia sẻ và thời hạn, xóa ghi chú. Preview TXT/PDF và Crypto Inspector có bằng chứng GUI ở v1.0.0 |
| Installer, relinking và GitHub | v1.0.0 đã kiểm tra cài/gỡ. v1.1.0 cập nhật EXE, installer, checksum, notices và gói relink |
| Secondary compiler | PASS build và 14/14 CTest với Clang-cl 21.1.8. Bản phát hành dùng MSVC |
