/** Implements optional Client-only text and artwork presentation for the native FE1 popup. */
#include "ReplayCompletionPresentation.h"

#ifdef MODLOADER_CLIENT_BUILD

#include <Windows.h>
#pragma push_macro("min")
#pragma push_macro("max")
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

#include "plugin_helpers.h"
#include "ReplayNativeBindings.h"
#include "ReplayCompletionArtworkResource.h"
#include "Chimera_classes.hpp"
#include "Chimera_structs.hpp"
#include "CoreUObject_classes.hpp"
#include "Engine_classes.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace
{
    constexpr char MainEngineCompletedPattern[] =
        "48 81 EC 88 00 00 00 48 89 9C 24 98 00 00 00 48 8B D9";
    constexpr char FlowExecutePattern[] =
        "48 8B C4 55 56 41 57 48 8D 68 A1 48 81 EC 90 00 00 00 80 B9 AC 00 00 00 00";
    constexpr char FlowDeactivatePattern[] =
        "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 60 33 F6 48 8D 99 80 00 00 00";
    constexpr char PopupExecutePattern[] =
        "40 56 57 48 81 EC 98 00 00 00 48 83 79 40 00 48 8B F2 48 8B F9";
    constexpr char ShowInfoPopupWindowPattern[] =
        "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E9 48 81 EC D8 00 00 00 48 8B 75 7F";
    constexpr char FTextFromWideStringPattern[] =
        "40 53 48 83 EC 30 48 8B D9 48 8D 4C 24 20 E8 1D 42 F3 FF 48 8B D0 48 8B CB E8 12 FD FF FF";
    constexpr char TextureCreateTransientPattern[] =
        "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 A0 48 81 EC 60 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 50 4C 8B AD C0 00 00 00 44 8B E1 41 0F B6 C0 44 8B FA 88 44 24 50 49 8B D9";
    constexpr char UObjectAddRefPattern[] =
        "40 53 48 83 EC 30 8B 59 0C 85 DB 79 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 0D 04 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8B 05 ?? ?? ?? ?? 3B D8 0F 8D ?? ?? ?? ?? 48 89 74 24 40 48 89 7C 24 48 8B FB C1 EF 10 0F B7 F3 3B D8 7D ?? 85 DB 79 ?? 4C 8D 0D ?? ?? ?? ?? 89 5C 24 20 41 B8 2C 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 8B 05 ?? ?? ?? ?? 3B F8 72 ?? 89 44 24 28 4C 8D 0D ?? ?? ?? ?? 41 B8 2D 03 00 00 89 7C 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 8B 05 ?? ?? ?? ?? 3B D8 7C ?? 89 44 24 28 4C 8D 0D ?? ?? ?? ?? 41 B8 2E 03 00 00 89 5C 24 20 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8B 05 ?? ?? ?? ?? 48 8B 1C F8 48 8B 7C 24 48 48 85 DB 75 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 30 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 48 8D 0C 76 48 8B 74 24 40 48 8D 1C CB 48 85 DB 75 ?? 4C 8D 0D ?? ?? ?? ?? 41 B8 4B 03 00 00 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC EB ?? 33 DB F0 FF 43 14 8B 43 08 0F BA E0 1D 72 ?? BA 00 00 00 20 48 8B CB 48 83 C4 30 5B E9 ?? ?? ?? ?? 48 83 C4 30 5B C3 CC CC CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 10 57 48 83 EC 20 48 8B 02 48 8B FA 48 8B D9 48 8D 51 78 45 33 C9 45 33 C0 48 8B CF FF 90 88 00 00 00 F6 43 10 01 74 ?? 48 8B 43 10 48 83 E0 FE EB ?? 33 C0 80 3D ?? ?? ?? ?? 00 48 89 44 24 30 74 ?? 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B 44 24 30 48 85 C0 74 ?? 48 8B 07";
    constexpr char UObjectReleaseRefPattern[] =
        "80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? C3 CC CC 40 53 55 56 57 41 54 41 56 41 57 48 83 EC 50 48 8B EA 4C 8B F9 48 8B D1 49 8B D8 48 8D 4C 24 30 E8 ?? ?? ?? ?? 4D 8B 67 08 49 8D 77 08 4D 63 77 10 49 8B FC 49 C1 E6 04 4D 03 F4 4D 3B E6 74 ?? 33 C0 88 84 24 90 00 00 00 48 39 5F 08 75 ?? 88 84 24 98 00 00 00 48 85 ED 74 ?? 48 8B CF 88 84 24 A0 00 00 00 E8 ?? ?? ?? ?? 48 3B E8 74 ?? 48 83 C7 10 49 3B FE 75 ?? 49 8D 77 08 41 B0 01 48 8D 94 24 A8 00 00 00 48 8B CE E8 ?? ?? ?? ?? 48 8D 4C 24 30 E8 ?? ?? ?? ?? 48 83 C4 50 41 5F 41 5E 41 5C 5F 5E 5D 5B C3 49 2B FC 49 8D 77 08 48 C1 FF 04 83 FF FF 74 ?? 48 63 56 08 48 8D 5E 08 33 C0 8B CF F7 D1 48 8B EE C1 E9 1F 3B FA 0F 4C C1 85 C0 75 ?? 48 89 54 24 28 4C 8D 0D ?? ?? ?? ?? 48 63 CF 48 8D 15 ?? ?? ?? ?? 48 89 4C 24 20 41 B8 2B 04 00 00 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 90 CC 49 8D 6F 08 8B 0B BA 01 00 00 00 4C 8B 0E 8B C1 2B C7 FF C8 3B C2 0F 4F C2 85 C0 74 ?? 2B C8 4C 63 C0 48 63 D1 48 C1 E2 04 48 63 CF 49 03 D1 48 C1 E1 04 49 03 C9 49 C1 E0 04 E8 ?? ?? ?? ?? 48 8B F5 FF 0B E9 ?? ?? ?? ?? CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC 48 89 5C 24 18 55 48 83 EC 20 8B 41 08 48 8B EA 48 8B D9 3B 41 34 0F 84 ?? ?? ?? ?? 4C 8B C2 48 89 74 24 30 49 C1 E8 04 41 8B C0 48 89 7C 24 38 C1 E8 10 33 FF 41 33 C0 4C 8B 43 40 69 D0 6B CA EB 85 8B C2 C1 E8 0D 33 C2 69 C8 35 AE B2 C2 48 63 C1 8B D1 48 C1 EA 10 48 33 D0 8B 43 48 FF C8 48 63 C8 48 8D 43 38 48 23 D1 4D 85 C0 4C 0F 44 C0 41 8B 04 90 49 8D 34 90 83 F8 FF 74 ?? 66 90 48 63 C8 48 8D 14 89 48 8B 0B 48 39 2C D1 4C 8D 04 D1";
    constexpr std::int32_t ArtworkWidth = 1672;
    constexpr std::int32_t ArtworkHeight = 941;
    constexpr std::int32_t ArtworkCanvasWidth = 1709;
    constexpr std::int32_t ArtworkHorizontalPadding = 18;
    constexpr wchar_t ForgottenEngineFlowName[] = L"After_ForgottenEngine_Activation_Flow";
    constexpr wchar_t ReplayTitle[] = L"THE FORGOTTEN ENGINE HAS BEEN REACTIVATED!";
    constexpr wchar_t ReplayBody[] =
        L"<size size=\"larger\">The Forgotten Engine has been successfully reactivated and the Vermin infestation neutralized.</>\r\n\r\n"
        L"<size size=\"larger\">The Claywood Corporation commends your continued dedication to maintaining its valuable infrastructure.</>\r\n\r\n"
        L"<size size=\"larger\">Radiation levels on Arcadia-7 remain unchanged.</>\r\n\r\n"
        L"<size size=\"larger\">Remember to return regularly to keep the facility free of Vermin. Continued operational efficiency is expected, not optional.</>";
    constexpr wchar_t FirstCompletionAppend[] =
        L"\r\n\r\n<size size=\"larger\">The Claywood Corporation recommends regular inspections of the facility to prevent Vermin recolonization and ensure continued operational efficiency.</>";

    /** Matches UE 5.6's TConstArrayView64 ABI passed by UTexture2D::CreateTransient. */
    struct NativeByteView64
    {
        const std::uint8_t* Data;
        std::int64_t Num;
    };

    static_assert(sizeof(SDK::FName) == 8);
    static_assert(sizeof(SDK::EPixelFormat) == 1);
    static_assert(sizeof(NativeByteView64) == 16);
    static_assert(offsetof(NativeByteView64, Num) == 8);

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

IPluginSelf* ReplayCompletionPresentation::_self = nullptr;
HookHandle ReplayCompletionPresentation::_mainEngineCompletedHook = nullptr;
HookHandle ReplayCompletionPresentation::_flowExecuteHook = nullptr;
HookHandle ReplayCompletionPresentation::_flowDeactivateHook = nullptr;
HookHandle ReplayCompletionPresentation::_popupExecuteHook = nullptr;
HookHandle ReplayCompletionPresentation::_showInfoPopupWindowHook = nullptr;
ReplayCompletionPresentation::MainEngineCompletedFunction ReplayCompletionPresentation::_originalMainEngineCompleted = nullptr;
ReplayCompletionPresentation::FlowExecuteFunction ReplayCompletionPresentation::_originalFlowExecute = nullptr;
ReplayCompletionPresentation::FlowDeactivateFunction ReplayCompletionPresentation::_originalFlowDeactivate = nullptr;
ReplayCompletionPresentation::PopupExecuteFunction ReplayCompletionPresentation::_originalPopupExecute = nullptr;
ReplayCompletionPresentation::ShowInfoPopupWindowFunction ReplayCompletionPresentation::_originalShowInfoPopupWindow = nullptr;
ReplayCompletionPresentation::FTextFromWideStringFunction
    ReplayCompletionPresentation::_textFromWideString = nullptr;
std::uintptr_t ReplayCompletionPresentation::_mainEngineCompletedAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_flowExecuteAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_flowDeactivateAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_popupExecuteAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_showInfoPopupWindowAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_textFromWideStringAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_textureCreateTransientAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_retainObjectAddress = 0;
std::uintptr_t ReplayCompletionPresentation::_releaseObjectAddress = 0;
SDK::UTexture2D* ReplayCompletionPresentation::_artworkTexture = nullptr;
bool ReplayCompletionPresentation::_artworkInitializationAttempted = false;
SDK::UWorld* ReplayCompletionPresentation::_armedReplayWorld = nullptr;
SDK::UWorld* ReplayCompletionPresentation::_pendingReplayFlowWorld = nullptr;
thread_local SDK::UWorld* ReplayCompletionPresentation::_completionCandidateWorld = nullptr;
thread_local ReplayCompletionPresentation::PopupExecutionContext*
    ReplayCompletionPresentation::_popupExecutionContext = nullptr;
thread_local bool ReplayCompletionPresentation::_insideShowReplacement = false;

/** Locates optional Client presentation fingerprints without adding loader-fatal scan requests. */
bool ReplayCompletionPresentation::ResolveNativeBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
    _mainEngineCompletedAddress = ResolveOptionalPresentationAddress(self, scanner,
        "ACrMegamachineMainEngine::OnCompleted", MainEngineCompletedPattern);
    _flowExecuteAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UCrFlowSubsystem::ExecuteFlow", FlowExecutePattern);
    _flowDeactivateAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UCrFlowSubsystem::Deactivate", FlowDeactivatePattern);
    _popupExecuteAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UCrPopupWindowFlowEvent::Execute", PopupExecutePattern);
    _showInfoPopupWindowAddress = ResolveOptionalPresentationAddress(self, scanner,
        "ACrPlayerControllerBase::ShowInfoPopupWindow", ShowInfoPopupWindowPattern);
    _textFromWideStringAddress = ResolveOptionalPresentationAddress(self, scanner,
        "FText::FromString(const WIDECHAR*)", FTextFromWideStringPattern);
    ResolveArtworkBindings(self, scanner);
    return _mainEngineCompletedAddress != 0 && _flowExecuteAddress != 0
        && _flowDeactivateAddress != 0 && _popupExecuteAddress != 0
        && _showInfoPopupWindowAddress != 0;
}

/** Resolves one optional native function while keeping its failure outside core presentation readiness. */
std::uintptr_t ReplayCompletionPresentation::ResolveOptionalPresentationAddress(IPluginSelf* self,
    IPluginHookScanner* scanner, const char* key, const char* pattern)
{
    if (self == nullptr || scanner == nullptr || key == nullptr || pattern == nullptr
        || scanner->FindAllPatternsInMainModule == nullptr)
    {
        return 0;
    }
    std::uintptr_t addresses[2]{};
    const int count = scanner->FindAllPatternsInMainModule(self, pattern, addresses, 2);
    if (count != 1 || addresses[0] == 0)
    {
        if (scanner->ReportWarning != nullptr)
        {
            scanner->ReportWarning(self, key, "optional presentation fingerprint was absent or ambiguous");
        }
        return 0;
    }
    return addresses[0];
}

/** Resolves optional texture allocation and strong-reference fingerprints independently. */
void ReplayCompletionPresentation::ResolveArtworkBindings(IPluginSelf* self,
    IPluginHookScanner* scanner)
{
    _textureCreateTransientAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UTexture2D::CreateTransient", TextureCreateTransientPattern);
    _retainObjectAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UObject::AddRef", UObjectAddRefPattern);
    _releaseObjectAddress = ResolveOptionalPresentationAddress(self, scanner,
        "UObject::ReleaseRef", UObjectReleaseRefPattern);
}

/** Installs all provenance and popup hooks atomically from Replay's perspective. */
bool ReplayCompletionPresentation::Initialize(IPluginSelf* self)
{
    if (self == nullptr || self->hooks == nullptr || self->hooks->Hooks == nullptr
        || self->hooks->Hooks->Install == nullptr || self->hooks->Hooks->Remove == nullptr
        || _mainEngineCompletedAddress == 0 || _flowExecuteAddress == 0
        || _flowDeactivateAddress == 0 || _popupExecuteAddress == 0
        || _showInfoPopupWindowAddress == 0)
    {
        return false;
    }

    _self = self;
    _textFromWideString = _textFromWideStringAddress == 0 ? nullptr
        : reinterpret_cast<FTextFromWideStringFunction>(_textFromWideStringAddress);
    _mainEngineCompletedHook = _self->hooks->Hooks->Install(_mainEngineCompletedAddress,
        reinterpret_cast<void*>(&MainEngineCompletedDetour),
        reinterpret_cast<void**>(&_originalMainEngineCompleted));
    _flowExecuteHook = _self->hooks->Hooks->Install(_flowExecuteAddress,
        reinterpret_cast<void*>(&FlowExecuteDetour), reinterpret_cast<void**>(&_originalFlowExecute));
    _flowDeactivateHook = _self->hooks->Hooks->Install(_flowDeactivateAddress,
        reinterpret_cast<void*>(&FlowDeactivateDetour),
        reinterpret_cast<void**>(&_originalFlowDeactivate));
    _popupExecuteHook = _self->hooks->Hooks->Install(_popupExecuteAddress,
        reinterpret_cast<void*>(&PopupExecuteDetour), reinterpret_cast<void**>(&_originalPopupExecute));
    _showInfoPopupWindowHook = _self->hooks->Hooks->Install(_showInfoPopupWindowAddress,
        reinterpret_cast<void*>(&ShowInfoPopupWindowDetour),
        reinterpret_cast<void**>(&_originalShowInfoPopupWindow));
    if (_mainEngineCompletedHook == nullptr || _flowExecuteHook == nullptr
        || _flowDeactivateHook == nullptr || _popupExecuteHook == nullptr
        || _showInfoPopupWindowHook == nullptr || _originalMainEngineCompleted == nullptr
        || _originalFlowExecute == nullptr || _originalFlowDeactivate == nullptr
        || _originalPopupExecute == nullptr || _originalShowInfoPopupWindow == nullptr)
    {
        Shutdown();
        return false;
    }

    LOG_INFO("Replay: optional FE1 completion presentation hooks installed; artwork initialization remains lazy");
    return true;
}

/** Decodes once, creates one native transient texture, and retains it across popup lifetimes. */
SDK::UTexture2D* ReplayCompletionPresentation::GetArtworkTexture()
{
    if (_artworkInitializationAttempted)
    {
        return _artworkTexture;
    }
    _artworkInitializationAttempted = true;
    if (_self == nullptr || _self->logger == nullptr)
    {
        return nullptr;
    }
    if (_textureCreateTransientAddress == 0 || _retainObjectAddress == 0
        || _releaseObjectAddress == 0)
    {
        _self->logger->Warn(_self, "Replay: FE1 completion artwork bindings unavailable; using native image");
        return nullptr;
    }
    std::vector<std::uint8_t> pixels;
    if (!DecodeArtworkPixels(pixels))
    {
        _self->logger->Warn(_self, "Replay: embedded FE1 completion artwork decode failed; using native image");
        return nullptr;
    }
    SDK::UTexture2D* texture = CreateArtworkTexture(pixels);
    if (texture == nullptr || !RetainArtworkTexture(texture))
    {
        _self->logger->Warn(_self, "Replay: FE1 completion artwork texture creation failed; using native image");
        return nullptr;
    }
    _artworkTexture = texture;
    _self->logger->Info(_self,
        "Replay: FE1 completion artwork texture ready; source=1672x941 canvas=1709x941 format=PF_B8G8R8A8");
    return _artworkTexture;
}

/** Reads the embedded resource, decodes PNG pixels as BGRA8, and pads only the canvas for the authored ratio. */
bool ReplayCompletionPresentation::DecodeArtworkPixels(std::vector<std::uint8_t>& pixels)
{
    std::vector<std::uint8_t> encodedPngCopy;
    if (!LoadEmbeddedArtworkBytes(encodedPngCopy))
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
bool ReplayCompletionPresentation::LoadEmbeddedArtworkBytes(
    std::vector<std::uint8_t>& encodedPng)
{
    HMODULE module = nullptr;
    const auto address = reinterpret_cast<LPCWSTR>(&LoadEmbeddedArtworkBytes);
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
        | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, address, &module))
    {
        return false;
    }
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_REPLAY_COMPLETION_ARTWORK), RT_RCDATA);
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
bool ReplayCompletionPresentation::DecodeArtworkStream(void* factoryPointer,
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
bool ReplayCompletionPresentation::DecodeArtworkFrame(void* factoryPointer,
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
        || width != ArtworkWidth || height != ArtworkHeight)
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
bool ReplayCompletionPresentation::PadArtworkPixels(
    const std::vector<std::uint8_t>& sourcePixels, std::vector<std::uint8_t>& pixels)
{
    const std::size_t expectedSourceBytes =
        static_cast<std::size_t>(ArtworkWidth) * ArtworkHeight * 4;
    if (sourcePixels.size() != expectedSourceBytes)
    {
        return false;
    }
    const std::size_t canvasBytes = static_cast<std::size_t>(ArtworkCanvasWidth) * ArtworkHeight * 4;
    try
    {
        pixels.assign(canvasBytes, 0);
    }
    catch (...)
    {
        return false;
    }
    for (std::int32_t row = 0; row < ArtworkHeight; ++row)
    {
        const auto sourceOffset = static_cast<std::size_t>(row) * ArtworkWidth * 4;
        const auto destinationOffset =
            (static_cast<std::size_t>(row) * ArtworkCanvasWidth + ArtworkHorizontalPadding) * 4;
        std::memcpy(pixels.data() + destinationOffset, sourcePixels.data() + sourceOffset,
            static_cast<std::size_t>(ArtworkWidth) * 4);
    }
    return true;
}

/** Publishes a single BGRA8 mip through UE's native transient-texture constructor. */
SDK::UTexture2D* ReplayCompletionPresentation::CreateArtworkTexture(
    const std::vector<std::uint8_t>& pixels)
{
    using CreateTransientFunction = SDK::UTexture2D*(__fastcall*)(std::int32_t, std::int32_t,
        SDK::EPixelFormat, SDK::FName, NativeByteView64);
    if (pixels.empty() || pixels.size() > static_cast<std::size_t>((std::numeric_limits<std::int64_t>::max)()))
    {
        return nullptr;
    }
    const auto createTransient = reinterpret_cast<CreateTransientFunction>(_textureCreateTransientAddress);
    const NativeByteView64 imageData{pixels.data(), static_cast<std::int64_t>(pixels.size())};
    __try
    {
        return createTransient(ArtworkCanvasWidth, ArtworkHeight, SDK::EPixelFormat::PF_B8G8R8A8,
            SDK::FName{}, imageData);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

/** Adds UE's strong UObject reference so the cached transient texture survives garbage collection. */
bool ReplayCompletionPresentation::RetainArtworkTexture(SDK::UTexture2D* texture)
{
    if (texture == nullptr || _retainObjectAddress == 0)
    {
        return false;
    }
    using RetainObjectFunction = void(__fastcall*)(SDK::UObject*);
    const auto retainObject = reinterpret_cast<RetainObjectFunction>(_retainObjectAddress);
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
void ReplayCompletionPresentation::ReleaseArtworkTexture()
{
    if (_artworkTexture == nullptr)
    {
        return;
    }
    using ReleaseObjectFunction = void(__fastcall*)(SDK::UObject*);
    const auto releaseObject = reinterpret_cast<ReleaseObjectFunction>(_releaseObjectAddress);
    if (releaseObject != nullptr)
    {
        __try
        {
            releaseObject(static_cast<SDK::UObject*>(_artworkTexture));
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            if (_self != nullptr && _self->logger != nullptr)
            {
                _self->logger->Warn(_self,
                    "Replay: native artwork reference release was interrupted; engine retains texture ownership");
            }
        }
    }
    _artworkTexture = nullptr;
}

/** Removes one optional native detour while the ModLoader hook interface is live. */
void ReplayCompletionPresentation::RemoveHook(HookHandle& hook)
{
    if (hook != nullptr && _self != nullptr && _self->hooks != nullptr
        && _self->hooks->Hooks != nullptr && _self->hooks->Hooks->Remove != nullptr)
    {
        _self->hooks->Hooks->Remove(hook);
    }

    hook = nullptr;
}

/** Clears provenance and removes all presentation detours before DLL retirement. */
void ReplayCompletionPresentation::Shutdown()
{
    RemoveHook(_showInfoPopupWindowHook);
    RemoveHook(_popupExecuteHook);
    RemoveHook(_flowDeactivateHook);
    RemoveHook(_flowExecuteHook);
    RemoveHook(_mainEngineCompletedHook);
    ReleaseArtworkTexture();
    _originalMainEngineCompleted = nullptr;
    _originalFlowExecute = nullptr;
    _originalFlowDeactivate = nullptr;
    _originalPopupExecute = nullptr;
    _originalShowInfoPopupWindow = nullptr;
    _textFromWideString = nullptr;
    _armedReplayWorld = nullptr;
    _pendingReplayFlowWorld = nullptr;
    _completionCandidateWorld = nullptr;
    _popupExecutionContext = nullptr;
    _insideShowReplacement = false;
    _artworkInitializationAttempted = false;
    _self = nullptr;
}

/** Arms only the exact world whose station and three original timelines reset successfully. */
void ReplayCompletionPresentation::ArmReplayCompletion(SDK::UWorld* world)
{
    if (world == nullptr || _mainEngineCompletedHook == nullptr)
    {
        return;
    }

    _armedReplayWorld = world;
    _pendingReplayFlowWorld = nullptr;
}

/** Clears transient provenance only when its owning world is ending. */
void ReplayCompletionPresentation::ClearWorld(SDK::UWorld* world)
{
    if (world == nullptr || world == _armedReplayWorld)
    {
        _armedReplayWorld = nullptr;
    }

    if (world == nullptr || world == _pendingReplayFlowWorld)
    {
        _pendingReplayFlowWorld = nullptr;
    }
}

/** Invalidates replay provenance on native save-load resume. */
void ReplayCompletionPresentation::ClearForSaveLoad()
{
    ClearWorld(nullptr);
}

/** Confirms exact popup class, object name and authored FE1 flow outer. */
bool ReplayCompletionPresentation::IsExactForgottenEnginePopup(
    const SDK::UCrFlowEventBase* event)
{
    if (event == nullptr || event->Class == nullptr || event->Outer == nullptr)
    {
        return false;
    }

    if (event->Class != SDK::UCrPopupWindowFlowEvent::StaticClass())
    {
        return false;
    }

    if (event->Class->GetName() != "CrPopupWindowFlowEvent"
        || event->GetName() != "CrPopupWindowFlowEvent_0"
        || event->Outer->GetName() != "After_ForgottenEngine_Activation_Flow")
    {
        return false;
    }

    const auto* popupEvent = static_cast<const SDK::UCrPopupWindowFlowEvent*>(event);
    return popupEvent->Context.ToString() == "OnClientPopup"
        && popupEvent->ContextValue.ToString() == "FECompleted";
}

/** Tests the native current flow array for this exact authored popup event. */
bool ReplayCompletionPresentation::CurrentFlowContainsForgottenEnginePopup(
    const SDK::UCrFlowSubsystem* flow)
{
    if (flow == nullptr)
    {
        return false;
    }

    const auto& events = flow->CurrentFlow.FlowEvents;
    for (int32_t index = 0; index < events.Num(); ++index)
    {
        if (IsExactForgottenEnginePopup(events[index]))
        {
            return true;
        }
    }

    return false;
}

/** Builds one approved body and, for replay only, the replacement title. */
bool ReplayCompletionPresentation::BuildReplacementText(bool replayCompletion,
    const SDK::FText* nativeBody, SDK::FText* replacementTitle, SDK::FText* replacementBody)
{
    if (nativeBody == nullptr || replacementTitle == nullptr || replacementBody == nullptr)
    {
        return false;
    }

    if (replayCompletion)
    {
        if (!CreateNativeText(ReplayTitle, replacementTitle))
        {
            return false;
        }

        if (!CreateNativeText(ReplayBody, replacementBody))
        {
            ReleaseNativeText(replacementTitle);
            return false;
        }

        return true;
    }

    return AppendFirstCompletionParagraph(nativeBody, replacementBody);
}

/** Calls the matched native FText::FromString overload without reflected class lookup. */
bool ReplayCompletionPresentation::CreateNativeText(const wchar_t* text, SDK::FText* result)
{
    if (text == nullptr || result == nullptr || _textFromWideString == nullptr)
    {
        return false;
    }

    try
    {
        return _textFromWideString(result, text) == result && result->TextData != nullptr;
    }
    catch (...)
    {
        return false;
    }
}

/** Appends policy text to the original body's current localized display string. */
bool ReplayCompletionPresentation::AppendFirstCompletionParagraph(
    const SDK::FText* nativeBody, SDK::FText* replacementBody)
{
    const UC::FString* localizedDisplay = GetLocalizedDisplayString(nativeBody);
    if (localizedDisplay == nullptr || !*localizedDisplay)
    {
        return false;
    }

    try
    {
        std::wstring body = localizedDisplay->ToWString();
        body.append(FirstCompletionAppend);
        return CreateNativeText(body.c_str(), replacementBody);
    }
    catch (...)
    {
        return false;
    }
}

/** Reads ITextData::GetDisplayString while the source FText owns its history. */
const UC::FString* ReplayCompletionPresentation::GetLocalizedDisplayString(
    const SDK::FText* text)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return nullptr;
    }

    using GetDisplayStringFunction = const UC::FString*(__fastcall*)(void*);
    auto** vtable = *reinterpret_cast<void***>(text->TextData);
    return reinterpret_cast<GetDisplayStringFunction>(vtable[5])(text->TextData);
}

/** Releases an engine-created text history through the matched ITextData Release slot. */
void ReplayCompletionPresentation::ReleaseNativeText(SDK::FText* text)
{
    if (text == nullptr || text->TextData == nullptr)
    {
        return;
    }

    using ReleaseTextReferenceFunction = void(__fastcall*)(void*);
    auto** vtable = *reinterpret_cast<void***>(text->TextData);
    reinterpret_cast<ReleaseTextReferenceFunction>(vtable[2])(text->TextData);
    text->TextData = nullptr;
}

/** Consumes a reset arm only for the exact station's native successful completion. */
void __fastcall ReplayCompletionPresentation::MainEngineCompletedDetour(
    SDK::ACrMegamachineMainEngine* station)
{
    SDK::UWorld* world = ReplayNativeBindings::CurrentWorld();
    const SDK::ULevel* stationLevel = station != nullptr ? station->GetLevel() : nullptr;
    if (world == nullptr || world != _armedReplayWorld || station == nullptr
        || stationLevel == nullptr || stationLevel->OwningWorld != world
        || !ReplayNativeBindings::IsExactFinaleStation(station))
    {
        _originalMainEngineCompleted(station);
        return;
    }

    _armedReplayWorld = nullptr;
    SDK::UWorld* previousCandidate = _completionCandidateWorld;
    _completionCandidateWorld = world;
    _originalMainEngineCompleted(station);
    _completionCandidateWorld = previousCandidate;
}

/** Records provenance only when native flow admission changes inactive to active. */
void __fastcall ReplayCompletionPresentation::FlowExecuteDetour(
    SDK::UCrFlowSubsystem* flow, const UC::FString& flowName)
{
    if (flow == nullptr)
    {
        _originalFlowExecute(flow, flowName);
        return;
    }

    SDK::UWorld* candidate = _completionCandidateWorld;
    bool targetFlow = false;
    try
    {
        targetFlow = flowName.ToWString() == ForgottenEngineFlowName;
    }
    catch (...)
    {
        targetFlow = false;
    }

    const bool wasActive = *reinterpret_cast<const bool*>(
        reinterpret_cast<const std::uint8_t*>(flow) + 0xAC);
    const bool candidateIsCurrent = candidate != nullptr
        && candidate == ReplayNativeBindings::CurrentWorld();
    _originalFlowExecute(flow, flowName);

    const bool isActive = *reinterpret_cast<const bool*>(
        reinterpret_cast<const std::uint8_t*>(flow) + 0xAC);
    if (candidateIsCurrent && targetFlow && !wasActive && isActive
        && CurrentFlowContainsForgottenEnginePopup(flow))
    {
        _pendingReplayFlowWorld = candidate;
    }
}

/** Forwards native deactivation and discards any popup token left by an abandoned flow. */
void __fastcall ReplayCompletionPresentation::FlowDeactivateDetour(SDK::UCrFlowSubsystem* flow)
{
    _originalFlowDeactivate(flow);
    SDK::UWorld* currentWorld = ReplayNativeBindings::CurrentWorld();
    if (currentWorld == _pendingReplayFlowWorld)
    {
        _pendingReplayFlowWorld = nullptr;
    }
}

/** Establishes event-scoped popup context while preserving the original flow event. */
void __fastcall ReplayCompletionPresentation::PopupExecuteDetour(
    SDK::UCrPopupWindowFlowEvent* event, SDK::UWorld* world)
{
    if (!IsExactForgottenEnginePopup(event) || world == nullptr
        || world != ReplayNativeBindings::CurrentWorld())
    {
        _originalPopupExecute(event, world);
        return;
    }

    PopupExecutionContext context{world, _pendingReplayFlowWorld == world};
    PopupExecutionContext* previousContext = _popupExecutionContext;
    _popupExecutionContext = &context;
    if (context.IsReplayCompletion)
    {
        _pendingReplayFlowWorld = nullptr;
    }

    _originalPopupExecute(event, world);
    _popupExecutionContext = previousContext;
}

/** Replaces artwork for every exact FE1 popup and text only when replay provenance is known. */
void __fastcall ReplayCompletionPresentation::ShowInfoPopupWindowDetour(
    SDK::ACrPlayerControllerBase* controller, SDK::UTexture2D* image,
    SDK::FText* title, SDK::FText* body, void* closeCallback)
{
    PopupExecutionContext* context = _popupExecutionContext;
    if (context == nullptr || context->World != ReplayNativeBindings::CurrentWorld()
        || _insideShowReplacement)
    {
        _originalShowInfoPopupWindow(controller, image, title, body, closeCallback);
        return;
    }

    SDK::UTexture2D* artwork = GetArtworkTexture();
    SDK::UTexture2D* forwardedImage = artwork != nullptr ? artwork : image;
    SDK::FText replacementTitle{};
    SDK::FText replacementBody{};
    const bool built = title != nullptr && body != nullptr
        && BuildReplacementText(context->IsReplayCompletion, body, &replacementTitle, &replacementBody);
    if (!built)
    {
        ReleaseNativeText(&replacementTitle);
        ReleaseNativeText(&replacementBody);
        _originalShowInfoPopupWindow(controller, forwardedImage, title, body, closeCallback);
        return;
    }

    _insideShowReplacement = true;
    const SDK::FText* forwardedTitle = context->IsReplayCompletion ? &replacementTitle : title;
    _originalShowInfoPopupWindow(controller, forwardedImage,
        const_cast<SDK::FText*>(forwardedTitle), &replacementBody, closeCallback);
    _insideShowReplacement = false;
    ReleaseNativeText(&replacementTitle);
    ReleaseNativeText(&replacementBody);
}

#endif
