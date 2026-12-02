# Dựng lại và relink bản tĩnh

Bản Release dùng nguồn Qt Base 6.11.0, vcpkg baseline d015e31e90838a4c9dfa3eed45979bc70d9357fc và MSVC x64. Kèm bản phân phối là mã nguồn SecureNote, tarball Qt tương ứng, port và patch vcpkg áp dụng, cùng các thông báo giấy phép.

## Dựng với Qt phân phối cùng phiên bản

1. Dùng mã nguồn SecureNote đúng commit của bản phát hành.
2. Cài Visual Studio Build Tools MSVC x64 và Windows SDK. Lấy vcpkg tại baseline ghi trên và bootstrap.
3. Đặt qtbase-everywhere-src-6.11.0.tar.xz vào D:\SecureNote-Build\downloads. Prepare-QtPort.ps1 tạo overlay từ port đã pin và bật FEATURE_cxx20. Build dùng triplet x64-windows-static cho host và target.
4. Chạy build.bat rồi test.bat. Kiểm tra PE imports với Verify-SingleExe.ps1.

## Dùng Qt thay đổi

1. Sao chép port Qt và patch sang thư mục overlay riêng. Thay nguồn Qt và checksum tương ứng trong port.data.cmake hoặc bổ sung patch vào danh sách của portfile.cmake.
2. Giữ cấu hình Widgets, Network, plugin Windows, runtime static và FEATURE_cxx20 để tương thích ABI của mã nguồn SecureNote. Dựng Qt và dependency bằng vcpkg với thư mục overlay đã thay đổi.
3. Chạy CMake với preset windows-release và trỏ VCPKG_INSTALLED_DIR tới thư mục vcpkg đã cài Qt thay đổi. Dùng build directory mới để cache CMake nhận thư viện mới, sau đó build target SecureNote. Có thể dùng lệnh dưới đây từ Developer Command Prompt x64 sau khi đã cài các gói.
```bat
cmake --preset windows-release -S project_02_source -B D:\SecureNote-Build\build\relink -DVCPKG_INSTALLED_DIR=D:/SecureNote-Build/vcpkg/installed
cmake --build D:\SecureNote-Build\build\relink --target SecureNote SecureNote-Dashboard
```
4. Khởi động EXE tạo lại và kiểm tra hành vi thay đổi của Qt. Mã nguồn ứng dụng và công thức build đi kèm cho phép bản phân phối được dựng lại với thư viện Qt khác tương thích.

Xem các license Qt trong tarball, thông báo thư viện kèm bản phát hành và [điều khoản Qt nguồn mở](https://www.qt.io/development/open-source-lgpl-obligations).
