#include "Diagram.hpp"
#include <algorithm>

namespace sn::dashboard {
Operation describe(trace::Step step)
{
    using enum trace::Step;
    switch (step) {
    case Request: return {"Gửi yêu cầu HTTPS", {A,Tls,Server}};
    case Response: return {"Nhận phản hồi HTTPS", {Server,Tls,A}};
    case Register: return {"Đăng ký tài khoản", {Server,Auth}};
    case Login: return {"Đăng nhập", {Server,Auth}};
    case Authenticate: return {"Xác thực phiên", {Server,Auth,Access}};
    case PasswordHash: return {"Băm mật khẩu bằng Argon2id", {Auth,Argon}};
    case PasswordCheck: return {"Kiểm tra mật khẩu bằng Argon2id", {Auth,Argon}};
    case IssueToken: return {"Phát hành JWT", {Auth,Jwt}};
    case VerifyToken: return {"Kiểm tra JWT", {Auth,Jwt}};
    case GenerateKey: return {"Sinh khóa AES 256 bit", {A,Aes}};
    case Encrypt: return {"Mã hóa từng khối tệp", {A,Aes}};
    case Decrypt: return {"Xác thực và giải mã từng khối tệp", {Aes,A}};
    case Seal: return {"Mã hóa AES-GCM với nonce và tạo tag", {A,Aes}};
    case Open: return {"Kiểm tra tag và giải mã AES-GCM với nonce", {Aes,A}};
    case Wrap: return {"HPKE đóng gói khóa qua X25519 và HKDF", {A,Dh,Hkdf,Hpke}};
    case Unwrap: return {"HPKE mở gói khóa qua X25519 và HKDF", {Dh,Hkdf,Hpke}};
    case Sign: return {"Ký envelope bằng Ed25519", {Hpke,Ed}};
    case VerifySignature: return {"Xác minh chữ ký Ed25519", {Ed,Hpke}};
    case Database: return {"Chuẩn bị câu lệnh hoặc thực thi lệnh SQLite", {Server,Sql}};
    case Store: return {"Ghi khối ciphertext", {Server,Storage}};
    case Load: return {"Đọc khối ciphertext", {Storage,Server}};
    case CreateLink: return {"Lưu quyền và thời hạn của liên kết", {Server,Access,Url}};
    case RedeemLink: return {"Kiểm tra liên kết và cấp vé tải", {Url,Access,Server}};
    case RevokeLink: return {"Thu hồi liên kết", {Server,Access,Url}};
    case CheckDownload: return {"Kiểm tra quyền và thời hạn vé tải", {Url,Access,Server}};
    case ParseLink: return {"Kiểm tra định dạng liên kết trên client nhận", {B,Url}};
    case RecipientRequest: return {"Client nhận gửi yêu cầu mở liên kết", {B,Tls,Server}};
    case RecipientResponse: return {"Client nhận đọc phản hồi mở liên kết", {Server,Tls,B}};
    case Upload: return {"Tiến độ tải ciphertext lên", {A,Tls,Server}};
    case Download: return {"Tiến độ tải ciphertext về", {Server,Tls,A}};
    case Nonce: return {"Tính nonce riêng cho khối tệp", {Aes}};
    case ExpiredLink: return {"Liên kết hết hạn theo thời gian máy chủ trả về", {Url,Access}};
    case PinCheck: return {"Đối chiếu fingerprint SHA-256 của kết nối TLS", {Tls}};
    case TransferResult: return {"Kết quả truyền tệp", {A}};
    default: return {};
    }
}

void Diagram::connectNodes(Node from, Node to)
{
    if (from > to)
        std::swap(from, to);
    const auto edge = std::pair{from,to};
    if (std::find(edges_.cbegin(), edges_.cend(), edge) == edges_.cend())
        edges_.append(edge);
}
}
