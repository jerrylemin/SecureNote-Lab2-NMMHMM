# SecureNote

Ứng dụng C++20 và Qt Widgets để mã hóa tệp trên máy người dùng, lưu ciphertext trên máy chủ HTTPS và chia sẻ bằng liên kết có hạn. Xem [ma trận yêu cầu](docs/REQUIREMENTS_MATRIX.md) và [tiến độ kiểm thử](PROGRESS.md) để biết mức xác minh của checkout này.

Tải bản [SecureNote v1.4.0](https://github.com/jerrylemin/SecureNote-Lab2-NMMHMM/releases/tag/v1.4.0), gồm SecureNote.exe, SecureNote-Dashboard.exe, SHA-256 và tài liệu relink.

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

- **Cục bộ.** Mở SecureNote.exe, chọn **Local Mode** rồi đăng ký và đăng nhập. Ứng dụng dùng cùng EXE để chạy máy chủ loopback.
- **Máy chủ LAN.** Chọn **Host LAN**, chọn cổng và gửi địa chỉ HTTPS cùng fingerprint SHA-256 cho máy thứ hai qua kênh độc lập. Nếu hệ thống hiện hộp thoại firewall, chỉ cho phép trên mạng riêng được tin cậy.
- **Kết nối LAN.** Trên máy chủ, nhấn **Host LAN** và chấp thuận yêu cầu Firewall của Windows nếu có. Trên máy còn lại, nhấn **Join LAN**, đối chiếu fingerprint SHA-256 với máy chủ rồi đăng nhập. Host LAN cần mạng Private tin cậy. SecureNote tự chọn cổng HTTPS trong dải 8443–8450 và khám phá địa chỉ qua UDP 45542–45545.
- **Tệp.** Đăng nhập rồi chọn **Tải tệp lên**, viết ghi chú hoặc kéo thả tệp. SecureNote mã hóa tệp bằng AES-256-GCM trên máy khách. Danh sách hiển thị tên, dung lượng bản mã và trạng thái mã hóa. Dùng ô tìm kiếm để lọc theo tên. Tên tài khoản và **Đăng xuất** nằm ở thanh bên. Chọn ghi chú để xem trước, tải về hoặc xóa. **Tùy chọn ghi chú** chứa đổi tên, chuyển thư mục, bộ lọc, sắp xếp, dạng lưới và thùng rác.
- **Chia sẻ.** Chọn ghi chú và **Tạo liên kết chia sẻ**, rồi chọn **Công khai** hoặc **Riêng tư bằng Diffie–Hellman**. Chế độ riêng tư dùng X25519 (Diffie–Hellman) để bảo vệ khóa của ghi chú cho người nhận được chỉ định. Chọn thời hạn, số lượt và mật khẩu tùy chọn. Người nhận dùng **Mở liên kết tạm thời**. Để thu hồi, dán URL vào **Thu hồi liên kết**.
- **Xác minh khóa riêng tư.** Mỗi bên mở **Cài đặt nâng cao → Fingerprint danh tính** trong cửa sổ ghi chú và gửi qua kênh độc lập. Người gửi xác minh bộ khóa người nhận. Người nhận xác minh khóa ký của người gửi.

Mỗi lượt được tính khi máy chủ cấp ticket tải hợp lệ. Các chunk tiếp theo vẫn kiểm tra thời hạn và trạng thái thu hồi. File plaintext đã lưu trước khi thu hồi vẫn nằm ở máy người nhận. Nếu kết nối lỗi, kiểm tra đúng cổng, cài đặt mạng riêng, và fingerprint. Giao diện cố định tiếng Việt và chế độ tối. **Crypto Inspector** nằm ở màn hình kết nối. **Cài đặt nâng cao** trên màn hình này chứa sao lưu vault, khôi phục vault và khôi phục phiên. Sau khi đăng nhập, menu cùng tên chứa đổi mật khẩu và quản lý phiên đăng nhập.

Vault DPAPI thuộc về người dùng Windows đã tạo tài khoản. Để dùng khóa ở máy khác, chọn Sao lưu vault, đặt mật khẩu riêng và nhập bản sao mã hóa bằng Khôi phục vault trên máy đích. Đối chiếu fingerprint tài khoản sau khi khôi phục.

## Live Dashboard

Nhấn **Live Dashboard** ở màn hình kết nối hoặc cửa sổ ghi chú để mở cửa sổ độc lập. Có thể thu nhỏ, phóng to, đổi kích thước và mở lại bằng cùng nút. Cuộn để zoom, kéo nền để di chuyển và chọn node để xem mô tả. **Tạm dừng** giữ nguyên phần hiển thị. **Xóa lịch sử** xóa nhật ký và trạng thái sơ đồ.

Bật dashboard trước khi đăng ký hoặc đăng nhập. Sau đó tải một tệp lên, tải về và thử tạo liên kết công khai hoặc riêng tư. Nhật ký phân biệt sự kiện client/máy chủ, tiến độ, thời gian và kết quả. Server gửi các bước đã thực thi trong phản hồi HTTPS tương ứng. Client A đại diện cho cửa sổ đang thao tác và Client B đại diện cho vai trò mở liên kết tại máy đang quan sát. Mỗi máy tham gia LAN có thể mở dashboard để quan sát yêu cầu của chính nó. Khi mở danh sách liên kết, dashboard ghi nhận liên kết hết hạn theo thời gian máy chủ trả về. Truy cập bị từ chối có thông báo chung.

Màu xám biểu thị node chưa hoạt động, vàng biểu thị đang xử lý, xanh lá biểu thị thành công và đỏ biểu thị thất bại. Dashboard chạy trong SecureNote.exe. Đóng cửa sổ dừng thu thập mới, animation và rendering.

Để xem lại, chọn một dòng nhật ký. **Replay Mode** hiển thị các node, đường kết nối và danh sách bước đã ghi của cùng thao tác. Chọn một bước để xem đường đi, thời gian và kết quả. Có thể tạm dừng, phát lại từ đầu hoặc đổi tốc độ từ 0,5× đến 4×. Nhấn **Live Mode** để quay lại nhật ký đang cập nhật. Khi chọn một luồng còn chạy, Replay hiển thị các bước đã có tại thời điểm chọn.

## Kiểm thử và đóng gói

test.bat chạy GoogleTest và bài kiểm thử tích hợp HTTPS trên một máy. Nghiệm thu vật lý dùng quy trình trong hướng dẫn LAN. Khi có EXE Release và báo cáo hoàn chỉnh tại D:\SecureNote-Build\output\project_02_report, package.bat nhận tên ZIP theo thứ tự MSSV và ghi sản phẩm vào D:\SecureNote-Build\output. Nếu có ISCC, script tạo thêm installer.

## Tài liệu kỹ thuật

- [Hướng dẫn đọc mã](CODE_GUIDE.md)
- [Kiến trúc và định dạng mật mã](docs/ARCHITECTURE.md)
- [Ma trận Lab02](docs/REQUIREMENTS_MATRIX.md)
- [API](docs/API.md)
- [Hướng dẫn nghiệm thu LAN](docs/LAN_GUIDE.md)
- [Thư viện và phân phối](docs/THIRD_PARTY.md)

### Điều khiển cửa sổ kết nối

Nhấn Enter trong các ô đăng nhập để gửi yêu cầu. **Đăng ký** mở hộp thoại riêng có ô xác nhận mật khẩu. Biểu tượng con mắt cho phép kiểm tra mật khẩu trước khi gửi.

Cửa sổ kết nối tự ẩn khi mở được cửa sổ ghi chú sau khi đăng nhập. Dùng **Hiện/ẩn cửa sổ kết nối** ở thanh bên để mở lại cửa sổ này. Máy chủ cục bộ tiếp tục chạy khi cửa sổ kết nối ẩn.

**Ghi nhớ tài khoản và mật khẩu trên máy này** mặc định tắt. Khi bật và đăng nhập thành công, Windows DPAPI bảo vệ thông tin đã lưu theo người dùng Windows hiện tại. Ứng dụng chỉ điền lại cho địa chỉ HTTPS và fingerprint đã lưu. Bỏ chọn hoặc dùng **Cài đặt nâng cao → Xóa tài khoản và mật khẩu đã lưu** để xóa bản lưu.

Trong Live Dashboard, nhấp đơn để chọn dòng. Nhấp đôi hoặc chọn **Chi tiết** để mở Replay.

### Global Live Dashboard

1. Chạy máy chủ SecureNote trên Windows bằng **Local Mode** hoặc **Host LAN**.
2. Trên máy chủ, dùng cùng tài khoản Windows đã khởi động máy chủ để chạy `SecureNote-Dashboard.exe`.
3. Tab **Toàn hệ thống** hiển thị tài khoản, địa chỉ IP do máy chủ quan sát, số phiên theo địa chỉ, thời điểm kết nối và hoạt động gần nhất. Client gửi heartbeat mỗi 15 giây. Phiên không hoạt động quá 45 giây hết hạn trên dashboard. Đăng xuất kết thúc trạng thái online của phiên ngay khi máy chủ nhận yêu cầu.
4. Tab **Lịch sử hoạt động** hiển thị thao tác đã quan sát. Mũi tên mở tóm tắt các bước. Nhấp đơn để hiện **Chi tiết**, hoặc nhấp đôi để mở Replay. Trong Replay có phát, tạm dừng, phát lại từ đầu, đổi tốc độ, tua timeline và chọn node.
5. Dùng ô tìm kiếm và bộ lọc tài khoản, hoạt động, trạng thái, khoảng thời gian. JSON và CSV chỉ xuất các dòng khớp bộ lọc cùng metadata nghiệp vụ.

Với máy chủ chạy bằng `--server-only` và đường dẫn cơ sở dữ liệu riêng, mở dashboard bằng `SecureNote-Dashboard.exe --database <đường-dẫn-database>`. Đường dẫn xác định tên IPC. Dashboard đọc ảnh trạng thái từ named pipe thay vì mở database. Named pipe Windows giới hạn theo SID của tiến trình máy chủ và từ chối máy khách từ xa.

Live Dashboard cá nhân mở từ cửa sổ ghi chú đã đăng nhập. Đóng dashboard dừng animation, còn lịch sử giới hạn trong bộ nhớ tồn tại đến khi đăng xuất. Global Dashboard giữ tối đa 120 thao tác gần nhất của lần chạy máy chủ hiện tại. Số tải lên và tải xuống của Global Dashboard được tính ở phía máy chủ sau khi xử lý khối ciphertext cuối. Replay cá nhân còn phản ánh các bước xác thực và giải mã tại client.

Chạy `build.bat` để tạo cả hai EXE ở thư mục Lab 2. CMake, thư viện, log, trình cài đặt và gói bài nộp nằm trong `D:\SecureNote-Build`.
