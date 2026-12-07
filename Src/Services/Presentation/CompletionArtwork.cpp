/** Loads embedded artwork, decodes and pads BGRA pixels, and owns the retained texture. */
#include "CompletionArtwork.h"

#ifdef MODLOADER_CLIENT_BUILD
#include "Native/NativeApi.h"
#include "plugin_interface.h"

#include <Windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstring>
#include <limits>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "CoreUObject_classes.hpp"
#include "CoreUObject_structs.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace Replay
{
namespace
{
    /** Balances COM initialization only when this call established the thread apartment. */
    class ComApartmentScope final
    {
    public:
        /** Accepts an existing apartment or initializes the current thread for WIC use. */
        bool Initialize()
        {
            const HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            _ownsInitialization = SUCCEEDED(result);
            return _ownsInitialization || result == RPC_E_CHANGED_MODE;
        }

        /** Releases only the COM initialization acquired by this scope. */
        ~ComApartmentScope()
        {
            if (_ownsInitialization)
            {
                CoUninitialize();
            }
        }

    private:
        bool _ownsInitialization = false;
    };
}

CompletionArtwork::CompletionArtwork(CompletionArtworkDefinition definition)
    : _definition(definition)
{
}

void CompletionArtwork::ClearAttempt()
{
    _initializationAttempted = false;
}

/** Decodes once, creates one native transient texture, and retains it across popup lifetimes. */
SDK::UTexture2D* CompletionArtwork::GetTexture(IPluginSelf* self)
{
    if (_initializationAttempted)
    {
        return _texture;
    }
    _initializationAttempted = true;
    if (self == nullptr || self->logger == nullptr)
    {
        return nullptr;
    }
    if (Replay::NativeApi::Functions().CreateTransientTexture == nullptr || Replay::NativeApi::Functions().RetainObject == nullptr
        || Replay::NativeApi::Functions().ReleaseObject == nullptr)
    {
        self->logger->Warn(self, "Replay: %s completion artwork bindings unavailable; using native image", _definition.FacilityName);
        return nullptr;
    }
    std::vector<std::uint8_t> pixels;
    if (!DecodeArtworkPixels(pixels))
    {
        self->logger->Warn(self, "Replay: embedded %s completion artwork decode failed; using native image", _definition.FacilityName);
        return nullptr;
    }
    SDK::UTexture2D* texture = CreateArtworkTexture(pixels);
    if (texture == nullptr || !RetainArtworkTexture(texture))
    {
        self->logger->Warn(self, "Replay: %s completion artwork texture creation failed; using native image", _definition.FacilityName);
        return nullptr;
    }
    _texture = texture;
    self->logger->Info(self,
        "Replay: %s completion artwork texture ready; source=%dx%d canvas=%dx%d format=PF_B8G8R8A8",
        _definition.SourceWidth, _definition.SourceHeight, _definition.CanvasWidth, _definition.CanvasHeight);
    return _texture;
}

/** Reads the embedded resource, decodes PNG pixels as BGRA8, and pads only the canvas for the authored ratio. */
bool CompletionArtwork::DecodeArtworkPixels(std::vector<std::uint8_t>& pixels)
{
    std::vector<std::uint8_t> encodedPngCopy;
    if (!LoadEmbeddedArtworkBytes(_definition.ResourceId, encodedPngCopy))
    {
        return false;
    }
    ComApartmentScope apartment;
    if (!apartment.Initialize())
    {
        return false;
    }
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory))))
    {
        return false;
    }
    return DecodeArtworkStream(factory.Get(), encodedPngCopy, pixels);
}

/** Copies the Client RCDATA image into owned bytes for WIC stream lifetime. */
bool CompletionArtwork::LoadEmbeddedArtworkBytes(std::uint16_t resourceId,
    std::vector<std::uint8_t>& encodedPng)
{
    HMODULE module = nullptr;
    const auto address = reinterpret_cast<LPCWSTR>(&LoadEmbeddedArtworkBytes);
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
        | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, address, &module))
    {
        return false;
    }
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (resource == nullptr)
    {
        return false;
    }
    const DWORD resourceSize = SizeofResource(module, resource);
    HGLOBAL loadedResource = LoadResource(module, resource);
    if (resourceSize == 0 || loadedResource == nullptr)
    {
        return false;
    }
    const auto* resourceBytes = static_cast<const std::uint8_t*>(LockResource(loadedResource));
    if (resourceBytes == nullptr)
    {
        return false;
    }
    std::vector<std::uint8_t> encodedPngCopy;
    try
    {
        encodedPng.assign(resourceBytes, resourceBytes + resourceSize);
    }
    catch (...)
    {
        return false;
    }
    return true;
}

/** Creates the WIC stream and decoder from an owned embedded-PNG byte buffer. */
bool CompletionArtwork::DecodeArtworkStream(void* factoryPointer,
    const std::vector<std::uint8_t>& encodedPng, std::vector<std::uint8_t>& pixels)
{
    auto* factory = static_cast<IWICImagingFactory*>(factoryPointer);
    if (factory == nullptr || encodedPng.empty()
        || encodedPng.size() > (std::numeric_limits<DWORD>::max)())
    {
        return false;
    }
    Microsoft::WRL::ComPtr<IWICStream> stream;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateStream(&stream))
        || FAILED(stream->InitializeFromMemory(const_cast<std::uint8_t*>(encodedPng.data()),
            static_cast<DWORD>(encodedPng.size())))
        || FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr,
            WICDecodeMetadataCacheOnDemand, &decoder)))
    {
        return false;
    }
    return DecodeArtworkFrame(factory, decoder.Get(), pixels);
}

/** Converts the first PNG frame to the original BGRA raster and centers it in the popup's ratio canvas. */
bool CompletionArtwork::DecodeArtworkFrame(void* factoryPointer,
    void* decoderPointer, std::vector<std::uint8_t>& pixels)
{
    auto* factory = static_cast<IWICImagingFactory*>(factoryPointer);
    auto* decoder = static_cast<IWICBitmapDecoder*>(decoderPointer);
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if (factory == nullptr || decoder == nullptr
        || FAILED(decoder->GetFrame(0, &frame))
        || FAILED(factory->CreateFormatConverter(&converter))
        || FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
    {
        return false;
    }
    UINT width = 0;
    UINT height = 0;
    if (FAILED(converter->GetSize(&width, &height))
        || width != _definition.SourceWidth || height != _definition.SourceHeight)
    {
        return false;
    }
    const std::size_t sourceBytes = static_cast<std::size_t>(width) * height * 4;
    std::vector<std::uint8_t> sourcePixels;
    try
    {
        sourcePixels.resize(sourceBytes);
    }
    catch (...)
    {
        return false;
    }
    if (sourceBytes > (std::numeric_limits<UINT>::max)()
        || FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(sourceBytes),
            sourcePixels.data())))
    {
        return false;
    }
    return PadArtworkPixels(sourcePixels, pixels);
}

/** Centers original pixels in a transparent canvas matching the popup image ratio. */
bool CompletionArtwork::PadArtworkPixels(
    const std::vector<std::uint8_t>& sourcePixels, std::vector<std::uint8_t>& pixels)
{
    const std::size_t expectedSourceBytes =
        static_cast<std::size_t>(_definition.SourceWidth) * _definition.SourceHeight * 4;
    if (sourcePixels.size() != expectedSourceBytes)
    {
        return false;
    }
    const std::size_t canvasBytes = static_cast<std::size_t>(_definition.CanvasWidth) * _definition.CanvasHeight * 4;
    try
    {
        pixels.assign(canvasBytes, 0);
    }
    catch (...)
    {
        return false;
    }
    for (std::int32_t row = 0; row < _definition.SourceHeight; ++row)
    {
        const auto sourceOffset = static_cast<std::size_t>(row) * _definition.SourceWidth * 4;
        const auto destinationOffset =
            (static_cast<std::size_t>(row) * _definition.CanvasWidth + _definition.HorizontalPadding) * 4;
        std::memcpy(pixels.data() + destinationOffset, sourcePixels.data() + sourceOffset,
            static_cast<std::size_t>(_definition.SourceWidth) * 4);
    }
    return true;
}

/** Publishes a single BGRA8 mip through UE's native transient-texture constructor. */
SDK::UTexture2D* CompletionArtwork::CreateArtworkTexture(
    const std::vector<std::uint8_t>& pixels)
{
    if (pixels.empty() || pixels.size() > static_cast<std::size_t>((std::numeric_limits<std::int64_t>::max)()))
    {
        return nullptr;
    }
    const auto createTransient = Replay::NativeApi::Functions().CreateTransientTexture;
    const Replay::NativeApi::NativeByteView64 imageData{pixels.data(), static_cast<std::int64_t>(pixels.size())};
    __try
    {
        return createTransient(_definition.CanvasWidth, _definition.CanvasHeight, SDK::EPixelFormat::PF_B8G8R8A8,
            SDK::FName{}, imageData);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

/** Adds UE's strong UObject reference so the cached transient texture survives garbage collection. */
bool CompletionArtwork::RetainArtworkTexture(SDK::UTexture2D* texture)
{
    if (texture == nullptr || Replay::NativeApi::Functions().RetainObject == nullptr)
    {
        return false;
    }
    const auto retainObject = Replay::NativeApi::Functions().RetainObject;
    __try
    {
        retainObject(static_cast<SDK::UObject*>(texture));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

/** Drops Replay's strong reference without destroying a texture still held by the popup brush. */
void CompletionArtwork::ReleaseTexture(IPluginSelf* self)
{
    if (_texture == nullptr)
    {
        return;
    }
    const auto releaseObject = Replay::NativeApi::Functions().ReleaseObject;
    if (releaseObject != nullptr)
    {
        __try
        {
            releaseObject(static_cast<SDK::UObject*>(_texture));
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (self != nullptr && self->logger != nullptr)
            {
                self->logger->Warn(self,
                    "Replay: native artwork reference release was interrupted; engine retains texture ownership");
            }
        }
    }
    _texture = nullptr;
}
}
#endif
