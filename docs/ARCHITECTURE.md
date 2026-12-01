# Kiến trúc SecureNote

```mermaid
flowchart LR
    A[Qt client gửi] --> E[AES-GCM và HPKE tại máy gửi]
    E -->|HTTPS với pin| S[Drogon]
    S --> D[(SQLite WAL)]
    S --> F[Filesystem ciphertext]
    S -->|HTTPS ciphertext và envelope| B[Qt client nhận]
    B --> P[Giải mã khi tag và danh tính hợp lệ]
```

Mỗi ghi chú có một DEK 32 byte CSPRNG. Header SNF1 có magic, độ dài plaintext và prefix nonce. Mỗi chunk tối đa 1 MiB, nonce gồm prefix và chỉ số 64 bit. Header và UUID của ghi chú là AAD. Một tag trên thông điệp rỗng kết thúc stream. Client chỉ commit tệp đích nếu tất cả tag và độ dài hợp lệ.

Metadata dùng khóa phân miền qua HMAC-SHA256. Mỗi lần viết metadata tạo nonce ngẫu nhiên riêng. Máy chủ lưu owner envelope HPKE, ciphertext của metadata và các thuộc tính quản lý. Owner hoặc người nhận riêng tư mở envelope bằng X25519 trên máy mình. Chữ ký Ed25519 ràng buộc share, note và khóa công khai người nhận. Người nhận phải xác minh fingerprint khóa ký qua kênh độc lập.

Public share dùng bí mật 32 byte trong fragment để mở DEK. Chỉ capability, ID, và mật khẩu chia sẻ nếu có được gửi khi đổi ticket. SQLite lưu hash của capability và ticket. Máy chủ giảm lượt và lưu ticket trong cùng transaction. Với mỗi chunk, máy chủ kiểm tra ticket, phiên nếu có, hết hạn và thu hồi.

Pepper và khóa JWT của server nằm trong tệp DPAPI riêng. Mật khẩu đi qua HTTPS để máy chủ xác thực Argon2id. Access token hết hạn sau 5 phút, refresh token được xoay và lưu hash. Logout xóa phiên để chặn access token đang còn hạn.

Khóa nhận X25519 dài hạn có thể mở envelope cũ nếu bị lộ cùng với envelope. Thiết kế này chưa cung cấp forward secrecy cho nội dung đã chia sẻ. HTTPS với pin kiểm tra danh tính server, còn fingerprint khóa công khai dùng để xác minh danh tính chia sẻ đầu cuối.

Tham khảo [OpenSSL HPKE](https://docs.openssl.org/3.5/man3/OSSL_HPKE_CTX_new/), [RFC 9180](https://www.rfc-editor.org/rfc/rfc9180) và [Qt Licensing](https://doc.qt.io/qt-6/licensing.html).
