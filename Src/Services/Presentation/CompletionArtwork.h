/** Declares a facility-supplied artwork description and its lazily retained native texture. */
#pragma once

#ifdef MODLOADER_CLIENT_BUILD
#include <cstdint>
#include <vector>

struct IPluginSelf;

namespace SDK
{
    class UTexture2D;
}

namespace Replay
{
/** Describes the embedded source and its exact, unscaled placement in the native canvas. */
struct CompletionArtworkDefinition
{
    const char* FacilityName;
    std::uint16_t ResourceId;
    std::int32_t SourceWidth;
    std::int32_t SourceHeight;
    std::int32_t CanvasWidth;
    std::int32_t CanvasHeight;
    std::int32_t HorizontalPadding;
};

/** Owns one Client artwork attempt and the cached native strong reference for a policy. */
class CompletionArtwork final
{
public:
    /** Stores the immutable resource and canvas definition for this cache. */
    explicit CompletionArtwork(CompletionArtworkDefinition definition);

    /** Attempts native texture publication once per presentation lifetime and returns the cached texture. */
    SDK::UTexture2D* GetTexture(IPluginSelf* self);

    /** Drops the strong reference while the native release binding remains available. */
    void ReleaseTexture(IPluginSelf* self);

    /** Resets the lazy attempt guard at the existing end of presentation shutdown. */
    void ClearAttempt();

private:
    /** Reads the embedded resource, decodes PNG pixels as BGRA8, and pads only the canvas for the authored ratio. */
    bool DecodeArtworkPixels(std::vector<std::uint8_t>& pixels);

    /** Copies the Client RCDATA image into owned bytes for WIC stream lifetime. */
    static bool LoadEmbeddedArtworkBytes(std::uint16_t resourceId,
        std::vector<std::uint8_t>& encodedPng);

    /** Creates the WIC stream and decoder from an owned embedded-PNG byte buffer. */
    bool DecodeArtworkStream(void* factoryPointer,
        const std::vector<std::uint8_t>& encodedPng, std::vector<std::uint8_t>& pixels);

    /** Converts the first PNG frame to the original BGRA raster and centers it in the popup's ratio canvas. */
    bool DecodeArtworkFrame(void* factoryPointer,
        void* decoderPointer, std::vector<std::uint8_t>& pixels);

    /** Centers original pixels in a transparent canvas matching the popup image ratio. */
    bool PadArtworkPixels(
        const std::vector<std::uint8_t>& sourcePixels, std::vector<std::uint8_t>& pixels);

    /** Publishes a single BGRA8 mip through UE's native transient-texture constructor. */
    SDK::UTexture2D* CreateArtworkTexture(
        const std::vector<std::uint8_t>& pixels);

    /** Adds UE's strong UObject reference so the cached transient texture survives garbage collection. */
    static bool RetainArtworkTexture(SDK::UTexture2D* texture);

    const CompletionArtworkDefinition _definition;
    SDK::UTexture2D* _texture = nullptr;
    bool _initializationAttempted = false;
};
}
#endif
