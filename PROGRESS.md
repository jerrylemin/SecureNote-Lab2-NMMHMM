# Tiến độ SecureNote

## Workspace và build

- Workspace chính thức D:\MEGA\mhmm\Lab 2. Lab02.pdf giữ nguyên tại đây.
- Toàn bộ vcpkg, tải xuống, cache, object, log, tệp tạm, PDB, dữ liệu kiểm thử và sản phẩm đóng gói nằm dưới D:\SecureNote-Build.
- build.bat dùng MSVC Release x64. Prepare-QtPort.ps1 bật FEATURE_cxx20 trong port Qt 6.11.0 để thống nhất ABI coroutine với Drogon và C++/WinRT. Các target SecureNote cùng dùng C++20.
- build.bat trả 0 và đã cập nhật SecureNote.exe tại workspace. run-app.bat mở đúng tệp này.

## Bằng chứng

- test.bat đạt 14/14 CTest, trong đó bài HTTPS dùng hai tài khoản, tệp hơn 1 MiB, SHA-256 bản rõ, private/public share, thu hồi và restart.
- Preset windows-release-clang build thành công bằng Clang-cl 21.1.8, x64, và đạt 14/14 CTest. EXE được phát hành dựng bằng MSVC.
- GUI tải lên và tải về đúng 1 GiB với SHA-256 giống nhau. Thử thêm chuyển vào thùng rác, khôi phục và xóa vĩnh viễn trên ghi chú thử nghiệm đó.
- Lặp bài HTTPS qua IPv4 Wi-Fi của cùng máy đạt 1/1. LAN hai máy vật lý chưa xác minh.
- Verify-SingleExe.ps1 đạt PE x64, phiên bản 1.0.0 và 102 imports hệ thống. Đã mở ứng dụng từ workspace dưới PATH chỉ có thư mục Windows.
- Đã thử trong GUI: chạy/dừng Local, đăng ký, đăng nhập, ghi chú, tải PDF bằng file picker, xem trước văn bản và PDF, share dialog, Security, Crypto Inspector, Host LAN và tìm UDP, tùy chọn sáng/tối và tiếng Anh.
- Đã sửa hành vi chọn hàng bằng UI Automation và chiều rộng bộ lọc thư mục. Build Release và CTest được chạy lại sau khi sửa.
- Installer cài và gỡ thành công trong test-data. Payload trùng SHA-256 với EXE Release. ZIP có đúng ba thư mục và kiểm tra toàn vẹn thành công.
- Báo cáo 13 trang có ảnh thật tại D:\SecureNote-Build\output\project_02_report\SecureNote_Report.pdf.
- Logs dùng khi đối chiếu nằm ở D:\SecureNote-Build\logs. Bằng chứng ảnh nằm ở D:\SecureNote-Build\output\screenshots.

## Bàn giao

Đề môn học, PDF có thông tin sinh viên và ZIP bài nộp chỉ dùng cục bộ. [Release v1.0.0](https://github.com/jerrylemin/SecureNote-Lab2-NMMHMM/releases/tag/v1.0.0) trỏ tới 212c05bfd433d7a160b0055d8bc0794df5963509 và chứa EXE, installer, checksum công khai cùng tài liệu phụ thuộc. Xem docs/REQUIREMENTS_MATRIX.md và docs/LAN_GUIDE.md.

## v1.1.0 · 02/12/2026

- Giao diện tối cố định bằng tiếng Việt. Tùy chọn ghi chú và Cài đặt nâng cao gom các chức năng quản lý. Màn hình kết nối giữ Local Mode, Host LAN, Join LAN và Crypto Inspector.
- `build.bat` và `test.bat` trả 0 trên MSVC Release x64. CTest đạt 14/14, gồm AES-GCM, X25519/HPKE, URL hết hạn và thu hồi. `Verify-SingleExe.ps1` xác nhận PE x64, 102 imports hệ thống và phiên bản 1.1.0.
- GUI với dữ liệu kiểm thử riêng: Local Mode, đăng ký, đăng nhập, tìm kiếm, upload/download có SHA-256 trùng, mở hộp thoại chọn người nhận và thời hạn, xóa khỏi danh sách. Ảnh mới nằm tại D:\SecureNote-Build\output\screenshots-v1.1. Bài LAN trên hai máy vật lý chưa chạy.
- Báo cáo 8 trang và ZIP bài nộp nằm trong D:\SecureNote-Build\output. [Release v1.1.0](https://github.com/jerrylemin/SecureNote-Lab2-NMMHMM/releases/tag/v1.1.0) dùng các gói phân phối công khai.

## v1.2.0 · 03/12/2026

- Live Dashboard Qt Widgets lấy sự kiện client và trace từ tiến trình HTTPS server riêng. Trace server đi theo phản hồi của client gửi yêu cầu. Crypto Inspector dùng trace tắt trong minh họa.
- `build.bat` và `test.bat` trả 0 trên MSVC Release x64. CTest đạt 14/14, gồm ca tích hợp mới kiểm tra Argon2id, JWT và phản hồi từ chối. `Verify-SingleExe.ps1` báo PE x64, 102 imports hệ thống, phiên bản 1.2.0.
- Đã chạy GUI với profile cô lập. Kiểm tra đăng ký, đăng nhập, ghi chú và danh sách mã hóa, tạo liên kết công khai, đối chiếu dữ liệu tải đã giải mã, bố trí hai cửa sổ, mở lại, tạm dừng, xóa lịch sử, thu nhỏ, phóng to, đổi kích thước và đăng xuất. Chia sẻ riêng tư được kiểm tra qua CTest trên một máy.

## v1.4.0 · Host LAN, Join LAN và Global Live Dashboard · 03/12/2026

- Host LAN lọc card Ethernet/Wi-Fi vật lý và chỉ phục vụ localhost hoặc subnet của card ở hồ sơ Private. Windows có thể yêu cầu UAC để thêm quy tắc Firewall giới hạn theo tệp EXE, cổng và subnet. Join LAN khám phá theo từng card và giữ xác minh TLS theo fingerprint đã xác nhận.
- Khi IP máy chủ thay đổi, client LAN tìm lại địa chỉ và kiểm tra cùng fingerprint trước khi đổi đích. Các thao tác đã thất bại cần được thực hiện lại từ giao diện.
- Dashboard cục bộ hiển thị địa chỉ IP do máy chủ quan sát, tài khoản và số phiên theo từng địa chỉ. Kênh telemetry hiện vẫn là Windows named pipe giới hạn theo SID. Truy cập Dashboard từ máy khác đang chờ xác nhận cơ chế cấp quyền giám sát.
- `build.bat` thành công. `test.bat` đạt 14/14 CTest, gồm các ca tích hợp xung đột cổng HTTPS/UDP, xác minh fingerprint và snapshot trạng thái Online/Offline. `Verify-SingleExe.ps1` xác nhận hai EXE x64 chỉ dùng thư viện hệ thống. Cả hai EXE khởi động với PATH chỉ chứa thư mục Windows.
- Chưa nghiệm thu Host/Join trên hai máy vật lý, hộp thoại UAC thực tế và quá trình dò lại sau khi IP thay đổi.
