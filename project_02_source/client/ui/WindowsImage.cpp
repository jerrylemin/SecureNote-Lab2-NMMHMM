#include "WindowsImage.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <stdexcept>

namespace sn {
namespace {
using Microsoft::WRL::ComPtr;

void checked(HRESULT result)
{
    if (FAILED(result))
        throw std::runtime_error("Windows không thể giải mã ảnh xem trước.");
}

struct Apartment {
    Apartment() { checked(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); }
    ~Apartment() { CoUninitialize(); }
};

ComPtr<IWICImagingFactory> factory()
{
    ComPtr<IWICImagingFactory> imaging;
    checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(imaging.GetAddressOf())));
    return imaging;
}

QImage decode(IWICImagingFactory& imaging, IWICBitmapDecoder& decoder)
{
    GUID format{};
    checked(decoder.GetContainerFormat(&format));
    if (format != GUID_ContainerFormatPng && format != GUID_ContainerFormatJpeg)
        throw std::invalid_argument("Định dạng ảnh xem trước phải là PNG hoặc JPEG.");
    ComPtr<IWICBitmapFrameDecode> frame;
    checked(decoder.GetFrame(0, frame.GetAddressOf()));
    UINT width = 0;
    UINT height = 0;
    checked(frame->GetSize(&width, &height));
    if (!width || !height || width > 12000 || height > 12000
        || quint64(width) * height > 32000000)
        throw std::invalid_argument("Ảnh vượt giới hạn xem trước.");

    ComPtr<IWICFormatConverter> converter;
    checked(imaging.CreateFormatConverter(converter.GetAddressOf()));
    checked(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                  nullptr, 0, WICBitmapPaletteTypeCustom));
    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        throw std::runtime_error("Không đủ bộ nhớ để xem trước ảnh.");
    checked(converter->CopyPixels(nullptr, static_cast<UINT>(image.bytesPerLine()),
                                  static_cast<UINT>(image.sizeInBytes()), image.bits()));
    return image;
}
}

QImage decodeWindowsImage(const QString& filename)
{
    const Apartment apartment;
    const auto imaging = factory();
    ComPtr<IWICBitmapDecoder> decoder;
    const auto path = filename.toStdWString();
    checked(imaging->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                             WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf()));
    return decode(*imaging.Get(), *decoder.Get());
}

QImage decodeWindowsImage(QByteArrayView bytes)
{
    if (bytes.empty() || bytes.size() > 16 * 1024 * 1024)
        throw std::invalid_argument("Dữ liệu ảnh xem trước không hợp lệ.");
    const Apartment apartment;
    const auto imaging = factory();
    ComPtr<IWICStream> stream;
    checked(imaging->CreateStream(stream.GetAddressOf()));
    checked(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())),
                                         static_cast<DWORD>(bytes.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    checked(imaging->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand,
                                            decoder.GetAddressOf()));
    return decode(*imaging.Get(), *decoder.Get());
}
}
