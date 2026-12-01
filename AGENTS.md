# SecureNote

Mã nguồn, tài nguyên, kiểm thử và tài liệu dự án nằm trong workspace MEGA. Giữ nguyên đề bài và tài liệu đầu vào. Sau khi dựng Release thành công, workspace nhận đúng tệp SecureNote.exe ở thư mục gốc.

Dùng D:\SecureNote-Build cho CMake, Ninja, vcpkg, thư viện, cache, tải xuống, tệp tạm, log, ký hiệu debug, dữ liệu kiểm thử và bàn giao. Chỉ đặt biến môi trường trong tiến trình build hoặc test. Dùng run-app.bat để mở EXE tại workspace.

Mã hóa nội dung và gói khóa tại client. Máy chủ chỉ nhận ciphertext, encrypted key envelope và metadata kiểm soát truy cập. Kiểm tra danh tính TLS và fingerprint khóa người nhận trước khi truyền dữ liệu nhạy cảm. Lưu khóa riêng theo phạm vi người dùng. Tách trách nhiệm theo module và ghi chú tiếng Việt tại các điểm cần giải thích.

Đối chiếu từng yêu cầu với đề gốc và đặc tả mở rộng. Chỉ ghi PASS khi có kết quả thực chạy. Giữ báo cáo có thông tin sinh viên, ZIP bài nộp và đề môn học ở máy cục bộ.
