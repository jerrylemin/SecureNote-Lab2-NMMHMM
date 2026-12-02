#include "Diagram.hpp"

namespace sn::dashboard {
QString name(Node node)
{
    static const char* labels[] = {"Client A", "Client B", "Authentication", "Argon2id", "JWT", "AES-256-GCM",
        "X25519 Diffie–Hellman", "HKDF", "HPKE", "Ed25519", "HTTPS/TLS", "Server", "SQLite",
        "Encrypted File Storage", "Temporary URL", "Access Control"};
    return QString::fromUtf8(labels[node]);
}

QString detail(Node node)
{
    static const char* descriptions[] = {
        "Client tại cửa sổ này khi gửi yêu cầu.", "Vai trò người nhận trên client này khi mở liên kết.",
        "Đăng ký, đăng nhập và xác thực phiên.", "Băm và kiểm tra mật khẩu.",
        "Phát hành và kiểm tra chữ ký, thời hạn token.", "Mã hóa và xác thực nội dung.",
        "Thiết lập bí mật chung trong HPKE.", "Dẫn xuất khóa trong HPKE.",
        "Đóng gói và mở gói khóa.", "Ký và xác minh envelope chia sẻ.",
        "Yêu cầu HTTPS tới máy chủ và phản hồi qua kết nối đã kiểm tra fingerprint.",
        "Xử lý yêu cầu API.", "Cơ sở dữ liệu phiên, ghi chú và quyền chia sẻ.",
        "Đọc và ghi ciphertext.", "Tạo, đổi vé tải và thu hồi quyền qua liên kết.",
        "Kiểm tra quyền, thời hạn và giới hạn của vé tải hoặc liên kết."
    };
    return QString::fromUtf8(descriptions[node]);
}
}
