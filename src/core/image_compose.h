#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Bitmap {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;
};

// Decodes any WIC-supported image and scales it to w by h, with straight alpha.
bool LoadImageStretched(const std::wstring& path, int w, int h, Bitmap& out);

// Builds the premultiplied strobe bitmap. White mask pixels draw the fill, black
// ones leave the game visible, and transparent ones count as black. Invert swaps
// the result. A fill image or mask that isn't exactly w by h is ignored.
Bitmap ComposeStrobe(uint32_t colorRgb, const Bitmap* fillImage, const Bitmap* mask, bool invert,
                     int w, int h);

// A generated mask: a clear circle in the middle with strobe outside it. Sizes are
// percentages of the monitor height, so the circle stays round on any aspect ratio.
struct MaskShape {
    int radiusPct = 6;
    int featherPct = 3;   // Soft edge, growing outward from the radius.
    int strengthPct = 100;
    bool noShape = false;  // Uniform grey at the strength, no clear area.
    bool invert = false;   // Strobe in the circle and clear outside it.
};

// Opaque grey mask in the same convention as an imported one: white draws the
// strobe, black leaves the game visible. Invert is applied here, so strength still
// scales the strobe and the result goes to ComposeStrobe with invert false.
Bitmap GenerateMask(const MaskShape& shape, int w, int h);

// Copies src into destDir, creating it if needed. A name clash gets a numeric
// suffix. outName receives the file name used.
bool ImportAsset(const std::wstring& src, const std::wstring& destDir, std::wstring& outName);
