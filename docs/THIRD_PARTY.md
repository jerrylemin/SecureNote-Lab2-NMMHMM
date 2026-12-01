# Phụ thuộc và phân phối

SecureNote dùng MSVC x64, Ninja và vcpkg ở baseline d015e31e90838a4c9dfa3eed45979bc70d9357fc. Triplet x64-windows-static áp dụng cho target và host build. Bảng dưới đây ghi theo manifest hoặc port của baseline.

| Thành phần | Phiên bản | Điều khoản nguồn |
|---|---|---|
| Qt Base (Core, Gui, Widgets, Network) | 6.11.0 | Các lựa chọn LGPL/GPL hoặc thương mại của Qt. Xem LICENSES trong nguồn và giấy phép từng plugin |
| OpenSSL | 3.6.2 | Apache-2.0 |
| libsodium | 1.0.22 | ISC |
| Drogon | 1.9.13 | MIT |
| Trantor | 1.5.28 | BSD-2-Clause |
| SQLite | 3.53.1 | Public domain theo tài liệu SQLite |
| GoogleTest | 1.17.0 | BSD-3-Clause, công cụ kiểm thử |
| Inno Setup | 6.7.3 | Điều khoản của Inno Setup, dùng khi tạo installer |

Danh sách hoàn chỉnh phụ thuộc vào closure thực sự được link. Dùng danh sách vcpkg và file share/<port>/copyright để thu notices. Đối chiếu plugin Qt, code vendored và thư viện Windows được link trước khi đóng gói.

Với phương án phân phối theo giấy phép Qt nguồn mở, chuẩn bị các văn bản giấy phép, nguồn Qt tương ứng gồm patch của vcpkg, hướng dẫn build/relink và vật liệu cần thiết để người nhận thay Qt rồi link lại. Xác nhận quy trình bằng một bản Qt thay đổi có thể quan sát. Giữ LICENSE hiện có của repository và kiểm tra phạm vi của nó trước khi tuyên bố điều khoản cho bản phân phối. Tình trạng xác minh ghi tại PROGRESS.md.

Tham khảo [Qt Licensing](https://doc.qt.io/qt-6/licensing.html), [nghĩa vụ mã nguồn mở của Qt](https://www.qt.io/development/open-source-lgpl-obligations) và [xác minh Inno Setup](https://jrsoftware.org/inno-setup/downloads/verify).
