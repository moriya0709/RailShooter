#include "DirectXTex.h"
#include <Windows.h>
#include <algorithm>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;
int wmain(int argc, wchar_t** argv) {
    if (argc != 3 && argc != 4) {
        std::wcerr << L"Usage: convert_city_textures <input directory> <output directory> [max dimension]\n";
        return 1;
    }
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) return 1;
    fs::create_directories(argv[2]);
    const size_t limit = argc == 4 ? std::wcstoul(argv[3], nullptr, 10) : 512;
    if (limit == 0) return 1;
    unsigned count = 0, failed = 0;
    for (const auto& entry : fs::directory_iterator(argv[1])) {
        if (!entry.is_regular_file() || entry.path().extension() != L".jpg") continue;
        fs::path output = fs::path(argv[2]) / entry.path().filename();
        output.replace_extension(L".dds");
        DirectX::ScratchImage image, resized, mips, compressed;
        hr = DirectX::LoadFromWICFile(entry.path().c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
        if (SUCCEEDED(hr)) {
            const auto& meta = image.GetMetadata();
            const size_t maxDim = (std::max)(meta.width, meta.height);
            if (maxDim > limit) {
                const size_t width = (std::max)(size_t(1), meta.width * limit / maxDim);
                const size_t height = (std::max)(size_t(1), meta.height * limit / maxDim);
                hr = DirectX::Resize(image.GetImages(), image.GetImageCount(), meta, width, height, DirectX::TEX_FILTER_SRGB, resized);
                if (SUCCEEDED(hr)) image = std::move(resized);
            }
        }
        // Atlas gutters are 8 pixels wide: stop before lower mips mix adjacent tiles.
        if (SUCCEEDED(hr)) hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::TEX_FILTER_SRGB, limit > 512 ? 4 : 0, mips);
        if (SUCCEEDED(hr)) hr = DirectX::Compress(mips.GetImages(), mips.GetImageCount(), mips.GetMetadata(), DXGI_FORMAT_BC1_UNORM_SRGB, DirectX::TEX_COMPRESS_DEFAULT, 0.5f, compressed);
        if (SUCCEEDED(hr)) hr = DirectX::SaveToDDSFile(compressed.GetImages(), compressed.GetImageCount(), compressed.GetMetadata(), DirectX::DDS_FLAGS_NONE, output.c_str());
        if (FAILED(hr)) { std::wcerr << L"Failed: " << entry.path() << L" HRESULT=" << std::hex << hr << std::dec << L"\n"; ++failed; }
        else ++count;
    }
    CoUninitialize();
    std::cout << "Converted " << count << ", failed " << failed << "\n";
    return failed ? 1 : 0;
}
