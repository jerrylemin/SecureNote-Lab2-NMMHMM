# Hướng dẫn đọc mã

Đọc theo thứ tự dưới đây để theo dõi luồng từ UI đến nơi xác thực và lưu ciphertext.

| Tệp triển khai | Điểm vào và dữ liệu |
|---|---|
| main.cpp | Chọn GUI hoặc tiến trình HTTPS với --server-only. |
| launcher/StopEvent.cpp | Windows event riêng cho yêu cầu tắt server từ launcher. |
| shared/RuntimePaths.hpp | Chọn thư mục dữ liệu người dùng hoặc profile kiểm thử cô lập. |
| launcher/ServerProcess.cpp | ServerProcess quản lý QProcess và thư mục dữ liệu cục bộ. |
| launcher/TlsIdentity.cpp | ensureTlsIdentity tạo X.509 và trả fingerprint SHA-256. |
| discovery/Discovery.cpp | Discovery phát và nhận gợi ý địa chỉ UDP theo card Ethernet/Wi-Fi. Host giới hạn peer LAN theo subnet IPv4 của card có hồ sơ Private. |
| launcher/LanFirewall.cpp | Kiểm tra quy tắc Windows Firewall và yêu cầu nâng quyền khi cần thêm quy tắc cho EXE, cổng và subnet của mạng Private. |
| client/ui/ConnectionWindow.cpp | Bố cục kết nối và các tùy chọn giao diện. |
| client/ui/ConnectionStartup.cpp | Khởi động local/LAN, chờ health qua HTTPS và hiển thị địa chỉ. ApiClient kiểm tra fingerprint TLS đã lưu trước khi đổi sang địa chỉ host mới tìm được. |
| client/ui/ConnectionAccount.cpp | Tạo tài khoản, đăng nhập, vault, khôi phục và lưu phiên DPAPI. |
| client/ui/NotesWindow.cpp | Danh sách, giải mã metadata, tìm kiếm và chọn ghi chú. |
| client/ui/NotesWindowEdit.cpp | Đổi metadata, chuyển thư mục, khôi phục và xóa. |
| client/ui/NotesWindowTransfer.cpp | Hàng đợi upload, lưu tệp, kéo thả và chuẩn bị preview. |
| client/ui/NotesWindowDetails.cpp | Tổng quan từ dữ liệu thật, hoạt động, chi tiết và bảo mật. |
| client/ui/Appearance.cpp | Áp dụng giao diện tối cố định và tắt hiệu ứng Qt. |
| client/ui/NotesMenus.cpp | Tùy chọn ghi chú, bộ lọc và Cài đặt nâng cao sau đăng nhập. |
| client/ui/ShareStatus.cpp | Danh sách công khai/riêng tư, trạng thái, copy lại và thu hồi. |
| client/ui/ShareDialogs.cpp | Nhập chính sách chia sẻ, xác minh fingerprint, tạo hoặc mở URL. |
| client/ui/AccountDialogs.cpp | Đổi mật khẩu và thu hồi phiên qua API. |
| client/ui/NotePreview.cpp | Xem metadata đã giải mã, văn bản và ảnh. |
| client/ui/PdfPreview.cpp | Windows Runtime dựng ảnh trang PDF đầu tiên. |
| client/ui/WindowsImage.cpp | WIC giải mã PNG/JPEG với giới hạn pixel. |
| client/ui/CryptoInspector.cpp | Chạy thử thuật toán với khóa mới dùng riêng cho minh họa. |
| client/network/ApiClient.cpp | HTTPS bất đồng bộ, kiểm tra pin, chặn redirect và refresh token. |
| client/local_storage/VaultBackup.cpp | Sao lưu/khôi phục identity qua Argon2id và AES-GCM. |
| client/local_storage/IdentityVault.cpp | DPAPI và QSaveFile để đọc, ghi bí mật 64 byte. |
| client/notes/NoteCodec.cpp | Dẫn xuất khóa metadata, niêm phong và mở tên tệp. |
| client/notes/ShareCodec.cpp | URL fragment, AES-GCM public share và HPKE/Ed25519 private share. |
| client/notes/NoteTransfer.cpp | Lưu ciphertext tạm, truyền theo chunk, commit tệp tải sau xác thực. |
| crypto/AesGcm.cpp | Wrapper EVP cho AES-256-GCM và RAND_bytes. |
| crypto/FileCipher.cpp | Đọc/ghi SNF1, kiểm tra từng tag và marker cuối. |
| crypto/KeyEnvelope.cpp | OpenSSL HPKE Base mode, X25519, HKDF-SHA256, AES-256-GCM. |
| crypto/EnvelopeSignature.cpp | Ký và xác thực Ed25519 với ngữ cảnh có mã độ dài. |
| server/application/Server.cpp | Khởi tạo storage, listener HTTPS và endpoint health. |
| server/auth/AuthRoutes.cpp | JSON, giới hạn tần suất, worker pool và các route xác thực. |
| server/auth/Accounts.cpp | Đăng ký, so mật khẩu, tạo phiên, xoay refresh token và thu hồi. |
| server/security/Password.cpp | HMAC với pepper độc lập, rồi Argon2id và salt ngẫu nhiên. |
| server/security/AccessToken.cpp | JWT HS256, issuer/audience, thời hạn và danh tính phiên. |
| server/database/Database.cpp | SQLite WAL, khóa ngoại, và migration theo user_version. |
| server/database/QueryValues.cpp | Binding tham số chuẩn bị sẵn và kiểm tra kết quả SQLite. |
| server/notes/NoteRoutes.cpp | Xác thực request và chuyển tiếp thao tác ghi chú. |
| server/notes/NoteStorage.cpp | Kiểm tra owner, offset, khóa upload và publish ciphertext. |
| server/notes/NoteRecovery.cpp | Đối chiếu .partial và .purge với SQLite sau restart. |
| server/shares/ShareRoutes.cpp | Tạo, đổi ticket, đọc chunk và thu hồi. |
| server/shares/Shares.cpp | Kiểm tra chính sách và transaction giữ lượt tải. |

Các header cùng tên mô tả hợp đồng và kiểu dữ liệu. Các tệp trong project_02_test kiểm tra mật mã, phân quyền, phiên và thời hạn. Khi debug network, chỉ ghi trạng thái HTTP, ID không bí mật và loại thao tác. Tránh in credential, URL fragment, JWT hoặc khóa.


## Live Dashboard

| Thành phần | Trách nhiệm |
|---|---|
| telemetry/Trace.hpp và Trace.cpp | Enum sự kiện, đo thời gian đơn điệu và hàng đợi RAM tối đa 8.192 mục. Mỗi yêu cầu được theo dõi giữ tối đa 48 sự kiện. |
| server/application/RequestTrace.hpp | Gắn trace mã hóa dạng số vào phản hồi theo yêu cầu opt-in. Phản hồi thất bại chỉ gửi kết quả tổng quát cho thao tác. |
| client/network/ApiClient.cpp | Đánh dấu yêu cầu khi có dashboard và đọc sự kiện sau kiểm tra pin TLS. |
| client/ui/dashboard/Dashboard.cpp | Cửa sổ duy nhất, bố trí cạnh cửa sổ gọi và điều khiển hiển thị. |
| Nodes.cpp và Layout.cpp | Nhãn, chi tiết và tọa độ node. |
| Connections.cpp và Animations.cpp | Ánh xạ sự kiện sang đường đi và cập nhật animation. |
| EventMonitor.cpp và EventLog.cpp | Nhận thông báo qua Qt queued invocation, giới hạn nhật ký 400 mục và hàng đợi animation 128 mục. |
| Rendering.cpp | Vẽ bằng QGraphicsScene và QPainter, xử lý zoom và kéo. |

Trace được giữ theo từng worker đang xử lý yêu cầu. Server trả trace trong chính phản hồi HTTPS đến client gửi yêu cầu đó. Sự kiện server hiện sau khi phản hồi đến, còn sự kiện client đến trong khi thao tác. Payload chỉ chứa enum bước và trạng thái, timestamp và thời lượng. Tiến độ byte được chuyển thành phần trăm phía client. Crypto Inspector tắt trace khi chạy dữ liệu minh họa.

Mã luồng số cục bộ kết hợp với ID ngẫu nhiên của tiến trình client thành mã tương quan gửi qua API. ApiClient gắn sự kiện server vào luồng của chính yêu cầu đã nhận phản hồi. NoteTransfer truyền cùng mã vào worker xử lý tệp và các yêu cầu chunk. Replay.cpp dùng bản chụp các sự kiện đã ghi để dựng sơ đồ và danh sách bước. EventMonitor tiếp tục nhận Live và giới hạn lịch sử tổng cộng 65.536 sự kiện, tối đa 32.768 mỗi luồng. Khoảng nghỉ animation được giới hạn để dễ theo dõi, còn chi tiết bước giữ timestamp và thời lượng gốc.

## Global Live Dashboard và lịch sử thao tác

- `telemetry/Trace.*` phát các bước thực dưới dạng enum, trạng thái và thời lượng. Mỗi flow có mã tương quan được gửi qua API. Các bước client gửi cho máy chủ chỉ gồm mã bước thuộc danh sách cho phép và thời lượng, không mang dữ liệu yêu cầu.
- `server/application/OperatorActivity.*` xác định tài khoản từ kết quả đăng nhập hoặc kiểm tra phiên trên server. Server nhóm theo tài khoản, loại hoạt động và mã tương quan, cấp operation ID, giữ trạng thái phiên theo heartbeat, đánh dấu tải hoàn tất từ kích thước ciphertext do lớp lưu trữ xác nhận.
- `server/application/OperatorPipe.*` phục vụ snapshot giới hạn kích thước qua named pipe Windows. DACL cấp quyền cho SID chạy máy chủ, `PIPE_REJECT_REMOTE_CLIENTS` chặn kết nối từ xa và `FILE_FLAG_FIRST_PIPE_INSTANCE` ngăn cùng tên có nhiều server lắng nghe. Vòng IPC chạy trên worker riêng.
- `global_dashboard/` chứa điểm vào và cửa sổ điều hành Qt Widgets. `client/ui/dashboard/OperationHistory.*` và `Replay.*` dùng chung cho hai cửa sổ. Dashboard cá nhân chỉ đăng ký trace trong phiên ghi chú hiện tại và xóa bộ đệm lúc kết thúc phiên.
- Luồng operator không lấy body, URL truy cập ghi chú, token, khóa, envelope hay tên tệp. JSON/CSV lấy metadata dòng đang được lọc và không xuất dữ liệu các bước riêng lẻ.
