#include "core/image_compose.h"
#include "temp.h"
#include "test.h"

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cstdlib>

using Microsoft::WRL::ComPtr;

static bool SaveBitmapPng(const std::wstring& path, Bitmap bmp) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, nullptr)) ||
        FAILED(frame->Initialize(nullptr)) || FAILED(frame->SetSize(bmp.w, bmp.h))) {
        return false;
    }
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(frame->SetPixelFormat(&format)) &&
           SUCCEEDED(frame->WritePixels(bmp.h, bmp.w * 4, static_cast<UINT>(bmp.bgra.size()),
                                        bmp.bgra.data())) &&
           SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

static Bitmap Solid(int w, int h, uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
    Bitmap bmp;
    bmp.w = w;
    bmp.h = h;
    bmp.bgra.resize(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < bmp.bgra.size(); i += 4) {
        bmp.bgra[i] = b;
        bmp.bgra[i + 1] = g;
        bmp.bgra[i + 2] = r;
        bmp.bgra[i + 3] = a;
    }
    return bmp;
}

static void SetPx(Bitmap& bmp, int x, int y, uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
    uint8_t* p = &bmp.bgra[(static_cast<size_t>(y) * bmp.w + x) * 4];
    p[0] = b;
    p[1] = g;
    p[2] = r;
    p[3] = a;
}

static const uint8_t* Px(const Bitmap& bmp, int x, int y) {
    return &bmp.bgra[(static_cast<size_t>(y) * bmp.w + x) * 4];
}

static bool Near(int a, int b, int eps) { return std::abs(a - b) <= eps; }

TEST(no_mask_is_opaque_color) {
    Bitmap b = ComposeStrobe(0xFF0000, nullptr, nullptr, false, 2, 2);
    const uint8_t* p = Px(b, 1, 1);
    CHECK(p[0] == 0);
    CHECK(p[1] == 0);
    CHECK(p[2] == 255);
    CHECK(p[3] == 255);
}

TEST(white_mask_draws_black_mask_clears) {
    Bitmap mask = Solid(2, 1, 255, 255, 255, 255);
    SetPx(mask, 1, 0, 0, 0, 0, 255);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, false, 2, 1);
    CHECK(Px(b, 0, 0)[3] == 255);
    CHECK(Px(b, 1, 0)[3] == 0);
}

TEST(grey_is_partial_and_premultiplied) {
    Bitmap mask = Solid(1, 1, 128, 128, 128, 255);
    Bitmap b = ComposeStrobe(0xFF0000, nullptr, &mask, false, 1, 1);
    CHECK(Near(Px(b, 0, 0)[3], 128, 1));
    CHECK(Near(Px(b, 0, 0)[2], 128, 1));
}

TEST(invert_flips_mask) {
    Bitmap mask = Solid(2, 1, 255, 255, 255, 255);
    SetPx(mask, 1, 0, 0, 0, 0, 255);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, true, 2, 1);
    CHECK(Px(b, 0, 0)[3] == 0);
    CHECK(Px(b, 1, 0)[3] == 255);
}

TEST(mask_alpha_multiplies_in) {
    Bitmap mask = Solid(1, 1, 255, 255, 255, 0);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, false, 1, 1);
    CHECK(Px(b, 0, 0)[3] == 0);
}

TEST(invert_swaps_a_cut_out_mask) {
    Bitmap mask = Solid(2, 1, 255, 255, 255, 0);
    SetPx(mask, 1, 0, 255, 255, 255, 255);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, true, 2, 1);
    CHECK(Px(b, 0, 0)[3] == 255);
    CHECK(Px(b, 1, 0)[3] == 0);
}

TEST(rec709_luminance) {
    Bitmap mask = Solid(1, 1, 0, 255, 0, 255);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, false, 1, 1);
    CHECK(Near(Px(b, 0, 0)[3], 182, 1));
}

TEST(image_fill_keeps_its_transparency) {
    Bitmap fill = Solid(1, 1, 10, 20, 200, 128);
    Bitmap b = ComposeStrobe(0xFFFFFF, &fill, nullptr, false, 1, 1);
    const uint8_t* p = Px(b, 0, 0);
    CHECK(p[3] == 128);
    CHECK(Near(p[2], 100, 1));
    CHECK(Near(p[1], 10, 1));
}

TEST(portrait_target_keeps_dimensions) {
    Bitmap b = ComposeStrobe(0, nullptr, nullptr, false, 1080, 1920);
    CHECK(b.w == 1080);
    CHECK(b.h == 1920);
    CHECK(b.bgra.size() == 1080u * 1920u * 4u);
}

TEST(mismatched_mask_size_is_ignored) {
    Bitmap mask = Solid(3, 3, 0, 0, 0, 255);
    Bitmap b = ComposeStrobe(0x000000, nullptr, &mask, false, 2, 2);
    CHECK(Px(b, 0, 0)[3] == 255);
}

TEST(load_stretches_to_requested_size) {
    std::wstring p = MakeTempDir() + L"a.png";
    Bitmap src = Solid(4, 4, 0, 0, 255, 255);
    CHECK(SaveBitmapPng(p, src));
    Bitmap out;
    CHECK(LoadImageStretched(p, 8, 2, out));
    CHECK(out.w == 8);
    CHECK(out.h == 2);
    CHECK(Near(Px(out, 7, 1)[2], 255, 1));
    CHECK(Near(Px(out, 7, 1)[3], 255, 1));
}

TEST(scaling_does_not_darken_edges_next_to_transparency) {
    // Transparent black beside opaque white: the blended edge must stay white, only less opaque.
    // WIC scales with alpha weighting already; this guards against a change of scaler or format.
    std::wstring p = MakeTempDir() + L"edge.png";
    Bitmap src = Solid(4, 1, 0, 0, 0, 0);
    SetPx(src, 2, 0, 255, 255, 255, 255);
    SetPx(src, 3, 0, 255, 255, 255, 255);
    CHECK(SaveBitmapPng(p, src));
    Bitmap out;
    CHECK(LoadImageStretched(p, 16, 1, out));
    int partial = 0;
    for (int x = 0; x < 16; ++x) {
        const uint8_t* px = Px(out, x, 0);
        if (px[3] < 16) continue;
        if (px[3] < 250) ++partial;
        CHECK(px[0] >= 240 && px[1] >= 240 && px[2] >= 240);
    }
    CHECK(partial > 0);

    // Shrinking mixes whole pixels; a mixed pixel must still be white.
    Bitmap wide = Solid(9, 1, 0, 0, 0, 0);
    for (int x = 5; x < 9; ++x) SetPx(wide, x, 0, 255, 255, 255, 255);
    CHECK(SaveBitmapPng(p, wide));
    CHECK(LoadImageStretched(p, 3, 1, out));
    const uint8_t* mid = Px(out, 1, 0);
    CHECK(mid[3] > 0 && mid[3] < 255);
    CHECK(mid[2] >= 240);
}

TEST(load_keeps_png_alpha) {
    std::wstring p = MakeTempDir() + L"a.png";
    Bitmap src = Solid(2, 2, 255, 255, 255, 0);
    CHECK(SaveBitmapPng(p, src));
    Bitmap out;
    CHECK(LoadImageStretched(p, 2, 2, out));
    CHECK(Px(out, 0, 0)[3] == 0);
}

TEST(corrupt_file_returns_false) {
    std::wstring p = MakeTempDir() + L"bad.png";
    WriteTextFile(p, "not an image");
    Bitmap out;
    CHECK(!LoadImageStretched(p, 4, 4, out));
    CHECK(!LoadImageStretched(MakeTempDir() + L"missing.png", 4, 4, out));
}

TEST(import_suffixes_on_clash) {
    std::wstring from = MakeTempDir();
    std::wstring to = MakeTempDir() + L"masks\\";
    WriteTextFile(from + L"a.png", "one");
    std::wstring name;
    CHECK(ImportAsset(from + L"a.png", to, name));
    CHECK(name == L"a.png");
    CHECK(ImportAsset(from + L"a.png", to, name));
    CHECK(name == L"a_1.png");
    CHECK(GetFileAttributesW((to + L"a_1.png").c_str()) != INVALID_FILE_ATTRIBUTES);
}

TEST(import_of_missing_file_fails) {
    std::wstring name;
    CHECK(!ImportAsset(MakeTempDir() + L"nope.png", MakeTempDir(), name));
}

static int Grey(const Bitmap& b, int x, int y) { return Px(b, x, y)[0]; }

TEST(shape_mask_clear_centre_and_drawn_outside) {
    MaskShape shape;
    shape.radiusPct = 10;
    shape.featherPct = 5;
    Bitmap m = GenerateMask(shape, 200, 100);
    CHECK(m.w == 200 && m.h == 100);
    CHECK(Grey(m, 100, 50) == 0);
    CHECK(Grey(m, 0, 0) == 255);
    CHECK(Grey(m, 199, 99) == 255);
    CHECK(Px(m, 0, 0)[3] == 255);
    CHECK(Px(m, 100, 50)[3] == 255);
}

TEST(shape_mask_soft_edge_is_monotonic) {
    MaskShape shape;
    shape.radiusPct = 10;
    shape.featherPct = 20;
    Bitmap m = GenerateMask(shape, 400, 400);
    int prev = -1;
    bool sawPartial = false;
    for (int x = 200; x < 400; ++x) {
        int v = Grey(m, x, 200);
        CHECK(v >= prev);
        if (v > 0 && v < 255) sawPartial = true;
        prev = v;
    }
    CHECK(sawPartial);
    CHECK(prev == 255);
}

TEST(shape_mask_is_round_on_a_non_square_bitmap) {
    MaskShape shape;
    shape.radiusPct = 20;
    shape.featherPct = 0;
    Bitmap m = GenerateMask(shape, 1280, 1024);
    // Radius is 20% of the height, 204.8 px, in every direction.
    CHECK(Grey(m, 640 + 200, 512) == 0);
    CHECK(Grey(m, 640 - 200, 512) == 0);
    CHECK(Grey(m, 640, 512 + 200) == 0);
    CHECK(Grey(m, 640, 512 - 200) == 0);
    CHECK(Grey(m, 640 + 210, 512) == 255);
    CHECK(Grey(m, 640, 512 + 210) == 255);
    CHECK(Grey(m, 640 - 210, 512) == 255);
    CHECK(Grey(m, 640, 512 - 210) == 255);
}

TEST(shape_mask_strength_scales_the_strobe) {
    MaskShape shape;
    shape.radiusPct = 10;
    shape.featherPct = 0;
    shape.strengthPct = 50;
    Bitmap m = GenerateMask(shape, 100, 100);
    CHECK(Grey(m, 50, 50) == 0);
    CHECK(Near(Grey(m, 0, 0), 128, 1));
    shape.strengthPct = 0;
    m = GenerateMask(shape, 100, 100);
    CHECK(Grey(m, 0, 0) == 0);
}

TEST(even_dim_is_uniform) {
    MaskShape shape;
    shape.noShape = true;
    shape.strengthPct = 40;
    Bitmap m = GenerateMask(shape, 64, 48);
    for (int y = 0; y < 48; y += 7) {
        for (int x = 0; x < 64; x += 5) CHECK(Near(Grey(m, x, y), 102, 1));
    }
    // Through the compose step it dims a white strobe by the same amount.
    Bitmap out = ComposeStrobe(0xFFFFFF, nullptr, &m, false, 64, 48);
    CHECK(Near(Px(out, 10, 10)[3], 102, 1));
}

TEST(shape_mask_invert_strobes_the_middle) {
    MaskShape shape;
    shape.radiusPct = 10;
    shape.featherPct = 0;
    shape.invert = true;
    Bitmap m = GenerateMask(shape, 100, 100);
    Bitmap out = ComposeStrobe(0xFFFFFF, nullptr, &m, false, 100, 100);
    CHECK(Px(out, 50, 50)[3] == 255);
    CHECK(Px(out, 0, 0)[3] == 0);

    // Strength still scales the strobe, not the clear area.
    shape.strengthPct = 50;
    m = GenerateMask(shape, 100, 100);
    out = ComposeStrobe(0xFFFFFF, nullptr, &m, false, 100, 100);
    CHECK(Near(Px(out, 50, 50)[3], 128, 1));
    CHECK(Px(out, 0, 0)[3] == 0);
}

TEST(shape_mask_through_compose_leaves_the_centre_visible) {
    MaskShape shape;
    shape.radiusPct = 10;
    shape.featherPct = 0;
    Bitmap m = GenerateMask(shape, 100, 100);
    Bitmap out = ComposeStrobe(0x00FF00, nullptr, &m, false, 100, 100);
    CHECK(Px(out, 50, 50)[3] == 0);
    CHECK(Px(out, 0, 0)[3] == 255);
    CHECK(Px(out, 0, 0)[1] == 255);
}
