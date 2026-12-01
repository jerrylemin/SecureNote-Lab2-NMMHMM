# SecureNote

Ứng dụng C++20 và Qt Widgets để mã hóa tệp trên máy người dùng, lưu ciphertext trên máy chủ HTTPS và chia sẻ bằng liên kết có hạn. Xem [ma trận yêu cầu](docs/REQUIREMENTS_MATRIX.md) và [tiến độ kiểm thử](PROGRESS.md) để biết mức xác minh của checkout này.

Tải bản [SecureNote v1.0.0](https://github.com/jerrylemin/SecureNote-Lab2-NMMHMM/releases/tag/v1.0.0), gồm EXE độc lập, installer, checksum và tài liệu relink.

## Build trên Windows x64

Mục tiêu Windows 10 từ 1809 hoặc Windows 11. [Cấu hình hỗ trợ của Qt 6.11](https://doc.qt.io/qt-6.11/windows-building.html)

Cài Visual Studio Build Tools với workload Desktop Development with C++, Windows SDK, CMake và Ninja. Đặt vcpkg vào D:\SecureNote-Build\vcpkg, checkout tag 2026.05.25 rồi chạy bootstrap-vcpkg.bat. Từ workspace chạy:

```bat
build.bat
test.bat
run-app.bat
```

Qt được dựng với FEATURE_cxx20 để tương thích ABI coroutine với Drogon. Build đặt dependency, cache, tải xuống, object, tệp tạm và logs trong D:\SecureNote-Build. Sau khi build Release thành công, build.bat sao chép SecureNote.exe vào workspace. test.bat lưu kết quả ở D:\SecureNote-Build\logs\tests.log.

## Sử dụng

- **Cục bộ.** Mở SecureNote.exe, chọn **Chế độ cục bộ** rồi đăng ký và đăng nhập. Ứng dụng dùng cùng EXE để chạy máy chủ loopback.
- **Máy chủ LAN.** Chọn **Máy chủ LAN**, chọn cổng và gửi địa chỉ HTTPS cùng fingerprint SHA-256 cho máy thứ hai qua kênh độc lập. Nếu hệ thống hiện hộp thoại firewall, chỉ cho phép trên mạng riêng được tin cậy.
- **Kết nối LAN.** Dùng **Tìm trên LAN** hoặc nhập địa chỉ HTTPS. Đối chiếu fingerprint trước khi gửi thông tin đăng nhập. Discovery dùng UDP 45542 và chỉ cung cấp địa chỉ.
- **Tệp.** Đăng nhập rồi chọn **Tải tệp lên**. Viết ghi chú hoặc kéo thả tệp. Tìm theo tên ở máy khách, đổi tên, tải về, xem trước hoặc chuyển vào thùng rác.
- **Chia sẻ.** Chọn ghi chú và **Chia sẻ**. Nhập người nhận nếu cần mã hóa riêng tư, rồi xác định thời hạn, số lượt và mật khẩu tùy chọn. Người nhận mở URL trong SecureNote. Để thu hồi, dán URL vào **Thu hồi liên kết**.
- **Xác minh khóa riêng tư.** Mỗi bên lấy fingerprint trong cửa sổ ghi chú và gửi qua kênh độc lập. Người gửi xác minh bộ khóa người nhận. Người nhận xác minh khóa ký của người gửi.

Mỗi lượt được tính khi máy chủ cấp ticket tải hợp lệ. Các chunk tiếp theo vẫn kiểm tra thời hạn và trạng thái thu hồi. File plaintext đã lưu trước khi thu hồi vẫn nằm ở máy người nhận. Nếu kết nối lỗi, kiểm tra đúng cổng, cài đặt mạng riêng, và fingerprint. Vault DPAPI thuộc về người dùng Windows đã tạo tài khoản. Để dùng khóa ở máy khác, chọn Sao lưu vault, đặt mật khẩu riêng và nhập bản sao mã hóa bằng Khôi phục vault trên máy đích. Đối chiếu fingerprint tài khoản sau khi khôi phục.

## Kiểm thử và đóng gói

test.bat chạy GoogleTest và bài kiểm thử tích hợp HTTPS trên một máy. Nghiệm thu vật lý dùng quy trình trong hướng dẫn LAN. Khi có EXE Release và báo cáo hoàn chỉnh tại D:\SecureNote-Build\output\project_02_report, package.bat nhận tên ZIP theo thứ tự MSSV và ghi sản phẩm vào D:\SecureNote-Build\output. Nếu có ISCC, script tạo thêm installer.

## Tài liệu kỹ thuật

- [Hướng dẫn đọc mã](CODE_GUIDE.md)
- [Kiến trúc và định dạng mật mã](docs/ARCHITECTURE.md)
- [Ma trận Lab02](docs/REQUIREMENTS_MATRIX.md)
- [API](docs/API.md)
- [Hướng dẫn nghiệm thu LAN](docs/LAN_GUIDE.md)
- [Thư viện và phân phối](docs/THIRD_PARTY.md)
