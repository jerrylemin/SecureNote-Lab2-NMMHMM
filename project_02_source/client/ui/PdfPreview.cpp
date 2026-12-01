#include "PdfPreview.hpp"
#include "WindowsImage.hpp"

#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <stdexcept>
#include <vector>

namespace sn {
QImage renderPdfPage(const QString& file, unsigned index)
{
    using namespace winrt::Windows::Data::Pdf;
    using namespace winrt::Windows::Storage;
    using namespace winrt::Windows::Storage::Streams;
    struct Apartment {
        Apartment() { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
        ~Apartment() { winrt::uninit_apartment(); }
    };
    try {
        const Apartment apartment;
        const auto input = StorageFile::GetFileFromPathAsync(winrt::hstring(file.toStdWString())).get();
        const auto document = PdfDocument::LoadFromFileAsync(input).get();
        if (index >= document.PageCount())
            throw std::invalid_argument("Trang PDF nằm ngoài tài liệu.");
        const auto page = document.GetPage(index);
        const auto dimensions = page.Size();
        if (!(dimensions.Width > 0 && dimensions.Height > 0))
            throw std::invalid_argument("Kích thước trang PDF không hợp lệ.");
        const PdfPageRenderOptions options;
        if (dimensions.Width >= dimensions.Height)
            options.DestinationWidth(1200);
        else
            options.DestinationHeight(1200);
        const InMemoryRandomAccessStream stream;
        page.RenderToStreamAsync(stream, options).get();
        if (stream.Size() == 0 || stream.Size() > 16 * 1024 * 1024)
            throw std::runtime_error("Ảnh xem trước PDF vượt giới hạn.");
        const auto size = static_cast<uint32_t>(stream.Size());
        DataReader reader(stream.GetInputStreamAt(0));
        if (reader.LoadAsync(size).get() != size)
            throw std::runtime_error("Không đọc đủ dữ liệu ảnh PDF.");
        std::vector<uint8_t> bytes(size);
        reader.ReadBytes(bytes);
        return decodeWindowsImage(QByteArrayView(bytes.data(), bytes.size()));
    } catch (const winrt::hresult_error&) {
        throw std::runtime_error("Windows không thể dựng ảnh xem trước trang PDF.");
    }
}
}
