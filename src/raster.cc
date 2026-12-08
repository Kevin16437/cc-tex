// raster.cc: PDF -> tight transparent PNGs for the Tectonic route (hidden command `cctex __raster`).
//
// It runs as a short-lived child of the render thread.  On macOS, CoreGraphics is dlopen()ed here
// instead of being linked, so the viewer and the Stop hook never pay its load time (about 3.5 ms and
// 4 MB).  On Linux, poppler's pdftoppm renders the pages and this only crops and colours them.
#include "cctex.h"

#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <zlib.h>

namespace {
#ifdef __APPLE__
void* cg;
template <class F>
F* sym(F*, const char* name) { return (F*)dlsym(cg, name); }
#define CG(fn) (*sym(&fn, #fn))
#endif

void be32(str& o, uint32_t v) {
    char b[4] = {(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v};
    o.append(b, 4);
}
void chunk(str& png, const char* type, sv data) {
    be32(png, (uint32_t)data.size());
    size_t at = png.size();
    png += type;
    png += data;
    be32(png, (uint32_t)crc32(0, (const Bytef*)png.data() + at, (uInt)(png.size() - at)));
}

// Coverage map (one byte per pixel) -> RGBA PNG in the foreground colour.
bool write_png(const str& path, const unsigned char* a, size_t stride, int w, int h, unsigned rgb) {
    str raw;
    raw.reserve((size_t)h * ((size_t)w * 4 + 1));
    for (int y = 0; y < h; y++) {
        raw += '\0';  // filter: none
        for (int x = 0; x < w; x++) {
            char px[4] = {(char)(rgb >> 16), (char)(rgb >> 8), (char)rgb, (char)a[(size_t)y * stride + (size_t)x]};
            raw.append(px, 4);
        }
    }
    uLongf zn = compressBound((uLong)raw.size());
    str z(zn, '\0');
    if (compress2((Bytef*)&z[0], &zn, (const Bytef*)raw.data(), (uLong)raw.size(), 6) != Z_OK) return false;
    z.resize(zn);
    str png("\x89PNG\r\n\x1a\n", 8), hdr;
    be32(hdr, (uint32_t)w);
    be32(hdr, (uint32_t)h);
    hdr.append("\x08\x06\x00\x00\x00", 5);  // 8 bits, RGBA
    chunk(png, "IHDR", hdr);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", "");
    return write_file(path, png);
}
// Crop a coverage map to its ink (like dvipng -T tight), write page n as PNG, report "<height> <depth>".
bool emit(const str& dir, size_t n, const unsigned char* buf, size_t stride, int W, int H, int base, unsigned rgb, str* result) {
    int x0 = W, x1 = -1, y0 = H, y1 = -1;
    for (int y = 0; y < H; y++) {
        const unsigned char* row = &buf[(size_t)y * stride];
        for (int x = 0; x < W; x++)
            if (row[x]) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                y1 = y;
            }
    }
    if (x1 < 0) { x0 = y0 = 0; x1 = 0; y1 = base < H ? base : H - 1; }  // nothing drawn (e.g. $\,$)
    char name[32];
    snprintf(name, sizeof name, "/p%03zu.png", n);
    if (!write_png(dir + name, &buf[(size_t)y0 * stride + (size_t)x0], stride, x1 - x0 + 1, y1 - y0 + 1, rgb)) return false;
    char line[48];
    result->append(line, (size_t)snprintf(line, sizeof line, "%d %d\n", base - y0, y1 + 1 - base));
    return true;
}
}  // namespace

#ifdef __APPLE__
// cctex __raster <dir> <dpi> <rrggbb>: <dir>/f.pdf + f.log -> <dir>/pNNN.png, "<height> <depth>\n" per page.
int raster_main(int argc, char** argv) {
    if (argc < 5) return 2;
    str dir = argv[2], pdf, log;
    double scale = atof(argv[3]) / 72.27;  // pixels per TeX point
    unsigned rgb = (unsigned)strtoul(argv[4], nullptr, 16);
    if (scale <= 0 || !read_file(dir + "/f.pdf", &pdf) || !read_file(dir + "/f.log", &log)) return 1;
    cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_LAZY);
    if (!cg) return 1;
    CGDataProviderRef prov = CG(CGDataProviderCreateWithData)(nullptr, pdf.data(), pdf.size(), nullptr);
    CGPDFDocumentRef doc = prov ? CG(CGPDFDocumentCreateWithProvider)(prov) : nullptr;
    if (!doc) return 1;
    size_t pages = CG(CGPDFDocumentGetNumberOfPages)(doc), at = 0;
    std::vector<unsigned char> buf;
    str result;
    for (size_t n = 1; n <= pages; n++) {
        // The preamble logs every box as "CCTEX:<height>pt,<depth>pt,<width>pt"; the page is the box plus
        // 2pt of padding on each side, so ink that overshoots the box is kept.
        at = log.find("CCTEX:", at);
        if (at == str::npos) return 1;
        double ht = 0, dp = 0, wd = 0;
        if (sscanf(log.c_str() + at, "CCTEX:%lfpt,%lfpt,%lfpt", &ht, &dp, &wd) != 3) return 1;
        at += 6;
        // Shift the page down by a fraction of a pixel so the baseline falls exactly on a pixel row.
        int base = (int)ceil((ht + 2) * scale), W = (int)ceil((wd + 4) * scale) + 1;
        int H = base + (int)ceil((dp + 2) * scale) + 1;
        if (W < 1 || H < 1 || W > 20000 || H > 20000) return 1;
        size_t stride = ((size_t)W + 15) & ~(size_t)15;
        buf.assign(stride * (size_t)H, 0);
        CGContextRef ctx = CG(CGBitmapContextCreate)(buf.data(), (size_t)W, (size_t)H, 8, stride, nullptr, kCGImageAlphaOnly);
        CGPDFPageRef page = CG(CGPDFDocumentGetPage)(doc, n);
        if (!ctx || !page) return 1;
        // PDF user space is in big points (72/in) with the origin at the bottom left; the baseline sits
        // (dp + 2) TeX points above the page bottom and must land `base` pixel rows below the top.
        double s = scale * 72.27 / 72;
        CG(CGContextTranslateCTM)(ctx, 0, (H - base) - (dp + 2) * scale);
        CG(CGContextScaleCTM)(ctx, s, s);
        CG(CGContextDrawPDFPage)(ctx, page);
        CG(CGContextRelease)(ctx);
        if (!emit(dir, n, buf.data(), stride, W, H, base, rgb, &result)) return 1;
    }
    fwrite(result.data(), 1, result.size(), stdout);
    return 0;
}
#else
// Linux: pdftoppm writes one greyscale PGM per page (ink is dark on white); coverage = 255 - grey.
static bool read_pgm(const str& path, std::vector<unsigned char>* px, int* w, int* h) {
    str d;
    if (!read_file(path, &d) || d.compare(0, 2, "P5")) return false;
    size_t p = 2;
    int v[3], k = 0;
    while (k < 3 && p < d.size()) {
        if (d[p] == '#') { while (p < d.size() && d[p] != '\n') p++; continue; }
        if (d[p] >= '0' && d[p] <= '9') { v[k] = 0; while (p < d.size() && d[p] >= '0' && d[p] <= '9') v[k] = v[k] * 10 + (d[p++] - '0'); k++; }
        else p++;
    }
    if (k < 3 || v[2] != 255 || v[0] < 1 || v[1] < 1) return false;
    p++;  // the single whitespace after maxval
    size_t n = (size_t)v[0] * (size_t)v[1];
    if (d.size() < p + n) return false;
    px->resize(n);
    for (size_t i = 0; i < n; i++) (*px)[i] = (unsigned char)(255 - (unsigned char)d[p + i]);
    *w = v[0];
    *h = v[1];
    return true;
}

int raster_main(int argc, char** argv) {
    if (argc < 5) return 2;
    str dir = argv[2], log;
    double scale = atof(argv[3]) / 72.27;  // pixels per TeX point
    unsigned rgb = (unsigned)strtoul(argv[4], nullptr, 16);
    if (scale <= 0 || !read_file(dir + "/f.log", &log)) return 1;
    char dpi[32];
    snprintf(dpi, sizeof dpi, "%.4f", scale * 72.27);  // pixels per inch
    str out;
    if (run({"pdftoppm", "-gray", "-r", dpi, "f.pdf", "pg"}, dir, &out, {}, 120) != 0) return 1;
    str result;
    std::vector<unsigned char> buf;
    size_t at = 0;
    for (size_t n = 1;; n++) {
        at = log.find("CCTEX:", at);
        if (at == str::npos) break;
        double ht = 0, dp = 0, wd = 0;
        if (sscanf(log.c_str() + at, "CCTEX:%lfpt,%lfpt,%lfpt", &ht, &dp, &wd) != 3) return 1;
        at += 6;
        int W = 0, H = 0;
        bool ok = false;
        for (int digits = 1; digits <= 6 && !ok; digits++) {  // pdftoppm pads page numbers to the page count's width
            char name[48];
            snprintf(name, sizeof name, "/pg-%0*zu.pgm", digits, n);
            ok = read_pgm(dir + name, &buf, &W, &H);
        }
        if (!ok) return 1;
        int base = (int)lround((ht + 2) * scale);  // the page is the box plus 2pt of padding on each side
        if (!emit(dir, n, buf.data(), (size_t)W, W, H, base, rgb, &result)) return 1;
    }
    fwrite(result.data(), 1, result.size(), stdout);
    return 0;
}
#endif
