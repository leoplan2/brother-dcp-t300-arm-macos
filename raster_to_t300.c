#include <cups/cups.h>
#include <cups/raster.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum {
    LETTER_WIDTH_300_DPI = 2550,
    LETTER_HEIGHT_300_DPI = 3300,
    LETTER_MARGIN_300_DPI = 38,
    MAX_PACKED_ROW = 2584,
    MAX_IMAGE_ROWS = 4125,
    BAND_ROWS = 210,
    FIRST_ROW = -51,
    FULL_BANDS = 15,
    HALF_BAND = 105,
    FEED_UNITS_PER_ROW = 80,
    MAX_FEED_UNITS = 32767,
    SPARSE_BAND_ROWS = 209,
    COLOR_ROW_BYTES = 1240,
    COLOR_IMAGE_ROWS = 3224,
    COLOR_NOZZLES = 208,
    COLOR_PLANES = 4,
};

struct raster_media {
    unsigned width;
    unsigned height;
    unsigned packed_width;
    unsigned end_feed_row;
};

struct paper_mode {
    unsigned char code;
    unsigned char margins[8];
    bool envelope;
    bool borderless;
    struct raster_media draft;
    struct raster_media normal;
};

static const struct paper_mode paper_modes[] = {
    {0x00, {0xe0, 0xff, 0xe2, 0xff, 0xe1, 0xff, 0xe1, 0xff}, false, false,
     {2475, 3225, 1240, 0}, {4950, 6450, 2476, 0}},
    {0x00, {0xc7, 0xff, 0xca, 0xff, 0xc8, 0xff, 0xc9, 0xff}, false, true,
     {2583, 3343, 1292, 0}, {5166, 6686, 2584, 0}},
    {0x0a, {0x04, 0x02, 0x05, 0x02, 0x4b, 0, 0x4b, 0}, true, false,
     {1225, 2083, 616, 0}, {2450, 4167, 1228, 0}},
    {0x06, {0x04, 0x02, 0x02, 0x02, 0x4b, 0, 0x4b, 0}, true, false,
     {1838, 2188, 920, 0}, {3675, 4375, 1840, 0}},
    {0x0c, {0x04, 0x02, 0x05, 0x02, 0x4b, 0, 0x4b, 0}, true, false,
     {1163, 2333, 584, 0}, {2325, 4667, 1164, 0}},
    {0x0d, {0x04, 0x02, 0x05, 0x02, 0x4b, 0, 0x4b, 0}, true, false,
     {1088, 1733, 544, 0}, {2175, 3467, 1088, 0}},
    // In the remaining modes the printer skips blank bands and expects dot counts.
    {0x01, {0x4a, 0, 0x4a, 0, 0x49, 0, 0x4a, 0}, false, false,
     {2404, 3433, 1204, 3642}, {4808, 6867, 2404, 3643}},
    {0x01, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {2537, 3591, 1272, 3800}, {5075, 7182, 2540, 3800}},
    {0x02, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {2475, 4125, 1240, 4334}, {4950, 8250, 2476, 4334}},
    {0x03, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {2100, 3075, 1052, 3284}, {4200, 6150, 2100, 3284}},
    {0x07, {0x4a, 0, 0x49, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {1675, 2404, 840, 2613}, {3350, 4808, 1676, 2613}},
    {0x0b, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {1163, 1675, 584, 1884}, {2325, 3350, 1164, 1884}},
    {0x0b, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {1304, 1844, 652, 2053}, {2608, 3688, 1304, 2053}},
    {0x14, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {1125, 1725, 564, 1934}, {2250, 3450, 1128, 1934}},
    {0x14, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {1258, 1887, 632, 2096}, {2517, 3775, 1260, 2097}},
    {0x13, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {1425, 2325, 716, 2534}, {2850, 4650, 1428, 2534}},
    {0x13, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {1558, 2493, 780, 2702}, {3116, 4986, 1560, 2702}},
    {0x18, {0x4a, 0, 0x4c, 0, 0x4b, 0, 0x4b, 0}, false, false,
     {975, 1425, 488, 1634}, {1950, 2850, 976, 1634}},
    {0x18, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {1112, 1589, 556, 1798}, {2225, 3178, 1116, 1798}},
    {0x19, {0x4a, 0, 0x49, 0, 0x4a, 0, 0x4a, 0}, false, false,
     {1421, 2029, 712, 2238}, {2842, 4058, 1424, 2238}},
    {0x19, {0x0b, 0, 0x0b, 0, 0x0b, 0, 0x0b, 0}, false, true,
     {1558, 2192, 780, 2401}, {3116, 4384, 1560, 2401}},
};

static const unsigned char band_marker[] = {'i', 'v', 'T', '2', 1};
static const unsigned char reset[] = {0x1b, '@'};
static unsigned char image[MAX_IMAGE_ROWS][MAX_PACKED_ROW];
static unsigned char color_image[COLOR_PLANES][COLOR_IMAGE_ROWS][COLOR_ROW_BYTES];

static bool write_bytes(FILE *output, const void *data, size_t size)
{
    return fwrite(data, 1, size, output) == size;
}

static bool write_page_header(FILE *output, bool first_page, bool normal,
                              const struct paper_mode *paper, bool color)
{
    // Setup measured for the supported plain-paper print modes.
    static const unsigned char padding[4608] = {0};
    static const unsigned char initialize[] = {0x1b, '|', 1, 0, 0x0e, 0x1b, '@'};
    const unsigned char ink_mode = color ? '1' : normal ? '@' : '0';
    const struct raster_media media = normal ? paper->normal : paper->draft;
    const unsigned char setup[] = {
        0x1b, '|', 1, 0, 0x0e,
        '4', 'Y', 'p', 'r', 'o', 'b', 'e', 0,
        'R', 2, 1, 'I', ink_mode, 'M', 8, 'D', color ? 0xff : 0,
        'N', 4, 0, 'N', 5, 0, 'P', 0x80, media.end_feed_row != 0,
        color ? 0xcf : 0xd1,
        'T', 3, 's', paper->code, 'S',
    };
    const unsigned char setup_tail[] = {
        'y', 0, 'U', 'S', 4, 0, normal ? 2 : 1, 1, 0, normal ? 'Q' : 'R',
        'Y', 0, 0, 'X',
    };
    static const unsigned char table[4610] = {0};
    const unsigned char image_mode[] = {'I', ink_mode};
    return (!first_page || (write_bytes(output, padding, sizeof(padding)) &&
                            write_bytes(output, initialize, sizeof(initialize)))) &&
           write_bytes(output, setup, sizeof(setup)) &&
           write_bytes(output, paper->margins, sizeof(paper->margins)) &&
           write_bytes(output, setup_tail, sizeof(setup_tail)) &&
           write_bytes(output, table, sizeof(table)) &&
           write_bytes(output, image_mode, sizeof(image_mode));
}

static bool write_feed_units(FILE *output, unsigned units)
{
    unsigned char command[] = {'F', units & 0xff, units >> 8};
    return write_bytes(output, command, sizeof(command));
}

static bool write_feed(FILE *output, unsigned rows)
{
    unsigned units = rows * FEED_UNITS_PER_ROW;
    while (units > MAX_FEED_UNITS) {
        if (!write_feed_units(output, MAX_FEED_UNITS)) {
            return false;
        }
        units -= MAX_FEED_UNITS;
    }
    return write_feed_units(output, units);
}

static bool write_row(FILE *output, const unsigned char *row, size_t width)
{
    // A token packs up to 31 zero bytes and up to seven literal bytes.
    unsigned char record[3 + 2 * MAX_PACKED_ROW] = {'G'};
    size_t used = 3;
    size_t pos = 0;
    while (pos < width) {
        unsigned zeros = 0;
        while (pos < width && !row[pos] && zeros < 31) {
            pos++;
            zeros++;
        }
        size_t start = pos;
        if (zeros < 31) {
            while (pos < width && row[pos] && pos - start < 7) {
                pos++;
            }
        }
        size_t literals = pos - start;
        record[used++] = (literals << 5) | zeros;
        memcpy(record + used, row + start, literals);
        used += literals;
    }
    size_t size = used - 3;
    record[1] = size & 0xff;
    record[2] = size >> 8;
    return write_bytes(output, record, used);
}

static bool write_band(FILE *output, int top, int rows, int leading, size_t width)
{
    unsigned char blank[MAX_PACKED_ROW] = {0};
    bool has_marks[BAND_ROWS] = {false};
    bool nonempty = false;
    for (int row = 0; row < rows; row++) {
        int y = top + row;
        if (y >= 0 && y < MAX_IMAGE_ROWS) {
            has_marks[row + leading] = memcmp(image[y], blank, width) != 0;
            nonempty |= has_marks[row + leading];
        }
    }
    if (!nonempty) {
        return true;
    }
    if (!write_bytes(output, band_marker, sizeof(band_marker))) {
        return false;
    }
    for (int row = 0; row < BAND_ROWS; row++) {
        if (has_marks[row]) {
            if (!write_row(output, image[top + row - leading], width)) {
                return false;
            }
        } else if (fputc('Z', output) == EOF) {
            return false;
        }
    }
    return true;
}

static bool write_counted_band(FILE *output, unsigned top, unsigned height,
                               size_t width, bool normal)
{
    const unsigned bits = normal ? 4 : 2;
    const unsigned dots_per_byte = 8 / bits;
    const unsigned groups = normal ? 5 : 4;
    const unsigned mask = (1u << bits) - 1;
    unsigned counts[5] = {0};
    counts[0] = SPARSE_BAND_ROWS * width * dots_per_byte;
    bool marks[SPARSE_BAND_ROWS] = {false};
    for (unsigned row = 0; row < SPARSE_BAND_ROWS && top + row < height; row++) {
        for (size_t byte = 0; byte < width; byte++) {
            unsigned packed = image[top + row][byte];
            marks[row] |= packed != 0;
            while (packed) {
                unsigned dot = packed & mask;
                if (dot) {
                    counts[dot]++;
                    counts[0]--;
                }
                packed >>= bits;
            }
        }
    }
    if (!write_bytes(output, band_marker, sizeof(band_marker))) {
        return false;
    }
    for (unsigned i = 0; i < groups; i++) {
        unsigned value = counts[i];
        const unsigned char record[] = {'g', 0, i, value, value >> 8, value >> 16, value >> 24};
        if (!write_bytes(output, record, sizeof(record))) {
            return false;
        }
    }
    for (unsigned row = 0; row < SPARSE_BAND_ROWS; row++) {
        if (marks[row]) {
            if (!write_row(output, image[top + row], width)) {
                return false;
            }
        } else if (fputc('Z', output) == EOF) {
            return false;
        }
    }
    return true;
}

static bool write_sparse_page(FILE *output, struct raster_media media, bool normal)
{
    const unsigned height = normal ? (media.height + 1) / 2 : media.height;
    unsigned row = 0;
    unsigned feed = 0;
    unsigned char blank[MAX_PACKED_ROW] = {0};
    while (row < height) {
        if (memcmp(image[row], blank, media.packed_width) == 0) {
            row++;
            continue;
        }
        const unsigned next_feed = row + SPARSE_BAND_ROWS;
        if (!write_feed(output, next_feed - feed) ||
            !write_counted_band(output, row, height, media.packed_width, normal)) {
            return false;
        }
        feed = next_feed;
        row += SPARSE_BAND_ROWS;
    }
    return feed >= height || write_feed(output, media.end_feed_row - feed);
}

static bool write_page(FILE *output, bool first_page, bool normal,
                       const struct paper_mode *paper)
{
    const struct raster_media media = normal ? paper->normal : paper->draft;
    if (!write_page_header(output, first_page, normal, paper, false)) {
        return false;
    }
    if (media.end_feed_row) {
        if (!write_sparse_page(output, media, normal)) {
            return false;
        }
    } else if (paper->envelope) {
        const int height = normal ? (media.height + 1) / 2 : media.height;
        for (int top = 0; top < height; top += BAND_ROWS) {
            int remaining = height - top;
            int rows = remaining < BAND_ROWS ? remaining : BAND_ROWS;
            if (!write_feed(output, rows) ||
                !write_band(output, top, rows, BAND_ROWS - rows, media.packed_width)) {
                return false;
            }
        }
    } else {
        if (!write_feed(output, BAND_ROWS + FIRST_ROW)) {
            return false;
        }
        int top = FIRST_ROW;
        for (int band = 0; band < FULL_BANDS; band++, top += BAND_ROWS) {
            if (!write_band(output, top, BAND_ROWS, 0, media.packed_width) ||
                !write_feed(output, BAND_ROWS)) {
                return false;
            }
        }
        if (!write_band(output, top, HALF_BAND, 0, media.packed_width) ||
            !write_feed(output, HALF_BAND)) {
            return false;
        }
        top += HALF_BAND;
        if (paper->borderless) {
            if (!write_band(output, top, HALF_BAND, 0, media.packed_width) ||
                !write_feed(output, HALF_BAND)) {
                return false;
            }
            top += HALF_BAND;
        }
        if (!write_band(output, top, BAND_ROWS, 0, media.packed_width)) {
            return false;
        }
    }
    return fputc('\f', output) != EOF;
}

static bool write_color_pass(FILE *output, int *feed, int advance,
                             int first_nozzle, int last_nozzle)
{
    if (!write_feed(output, advance)) {
        return false;
    }
    *feed += advance;
    const unsigned char blank[COLOR_ROW_BYTES] = {0};
    bool marks[COLOR_NOZZLES][COLOR_PLANES] = {{false}};
    bool nonempty = false;
    for (int nozzle = first_nozzle; nozzle <= last_nozzle; nozzle += 3) {
        int y = *feed + nozzle - COLOR_NOZZLES;
        if (y < 0 || y >= COLOR_IMAGE_ROWS) {
            continue;
        }
        for (int plane = 0; plane < COLOR_PLANES; ++plane) {
            marks[nozzle][plane] = memcmp(color_image[plane][y], blank, sizeof(blank)) != 0;
            nonempty |= marks[nozzle][plane];
        }
    }
    if (!nonempty) {
        return true;
    }
    if (!write_bytes(output, band_marker, sizeof(band_marker))) {
        return false;
    }
    for (int nozzle = 0; nozzle < COLOR_NOZZLES; ++nozzle) {
        int y = *feed + nozzle - COLOR_NOZZLES;
        for (int plane = 0; plane < COLOR_PLANES; ++plane) {
            if (marks[nozzle][plane]) {
                if (!write_row(output, color_image[plane][y], COLOR_ROW_BYTES)) {
                    return false;
                }
            } else if (fputc('Z', output) == EOF) {
                return false;
            }
        }
    }
    return true;
}

static bool write_color_page(FILE *output, bool first_page)
{
    // Edge passes cover the same interleaved rows as the Intel filter at 300 dpi.
    const int start[][2] = {{160, 48}, {25, 24}, {25, 0}, {70, 90}, {70, 45}};
    const int end[][2] = {{70, 171}, {70, 135}, {70, 99}, {34, 99},
                          {34, 72}, {34, 39}, {34, 6}};
    int feed = 0;
    if (!write_page_header(output, first_page, false, &paper_modes[0], true)) {
        return false;
    }
    for (size_t i = 0; i < sizeof(start) / sizeof(start[0]); ++i) {
        if (!write_color_pass(output, &feed, start[i][0], start[i][1], 207)) {
            return false;
        }
    }
    for (int pass = 6; pass <= 44; ++pass) {
        if (!write_color_pass(output, &feed, 70, 0, 207)) {
            return false;
        }
    }
    for (size_t i = 0; i < sizeof(end) / sizeof(end[0]); ++i) {
        if (!write_color_pass(output, &feed, end[i][0], 0, end[i][1])) {
            return false;
        }
    }
    return fputc('\f', output) != EOF;
}

static void store_color_row(const unsigned char *rgb, int y, unsigned width)
{
    static const unsigned char threshold[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5},
    };
    for (unsigned x = 0; x < width; ++x) {
        unsigned c = 255 - rgb[3 * x];
        unsigned m = 255 - rgb[3 * x + 1];
        unsigned y_ink = 255 - rgb[3 * x + 2];
        unsigned k = c < m ? c : m;
        k = k < y_ink ? k : y_ink;
        const unsigned inks[COLOR_PLANES] = {c - k, m - k, y_ink - k, k};
        for (int plane = 0; plane < COLOR_PLANES; ++plane) {
            unsigned nibble = 0;
            for (unsigned dot = 0; dot < 4; ++dot) {
                nibble = (nibble << 1) |
                         (inks[plane] > 16 * threshold[y % 4][(x + dot) % 4] + 7u);
            }
            color_image[plane][y][x / 2] |= nibble << (x % 2 == 0 ? 4 : 0);
        }
    }
}

static unsigned grayscale(const unsigned char *pixels, int x,
                          cups_cspace_t color_space)
{
    switch (color_space) {
        case CUPS_CSPACE_K:
            return (pixels[x / 8] & (0x80 >> (x % 8))) ? 0 : 255000;
        case CUPS_CSPACE_W:
        case CUPS_CSPACE_SW:
            return 1000 * pixels[x];
        default:
            return 299 * pixels[3 * x] + 587 * pixels[3 * x + 1] +
                   114 * pixels[3 * x + 2];
    }
}

static const struct paper_mode *find_paper(const cups_page_header2_t *page, bool full_page)
{
    if (full_page) {
        return &paper_modes[0];
    }
    for (size_t i = 0; i < sizeof(paper_modes) / sizeof(paper_modes[0]); i++) {
        const struct paper_mode *paper = &paper_modes[i];
        const struct raster_media media = page->HWResolution[0] == 600 ?
                                          paper->normal : paper->draft;
        if (page->cupsWidth == media.width && page->cupsHeight == media.height) {
            return paper;
        }
    }
    return NULL;
}

static bool read_image(cups_raster_t *raster, cups_page_header2_t page,
                       bool full_page, const struct paper_mode *paper, bool color)
{
    const bool normal = page.HWResolution[0] == 600;
    const int scale = normal ? 2 : 1;
    const struct raster_media media = normal ? paper->normal : paper->draft;
    const unsigned width = full_page ? scale * LETTER_WIDTH_300_DPI : media.width;
    const unsigned height = full_page ? scale * LETTER_HEIGHT_300_DPI : media.height;
    const int margin = full_page ? scale * LETTER_MARGIN_300_DPI : 0;
    const int print_width = media.end_feed_row ? media.width : media.width - scale;
    const int print_height = media.end_feed_row ? media.height : media.height - 1;
    unsigned bits_per_color = 8;
    unsigned bits_per_pixel = 24;
    bool supported_space = page.cupsColorSpace == CUPS_CSPACE_RGB;
    if (full_page) {
        switch (page.cupsColorSpace) {
            case CUPS_CSPACE_SRGB:
                supported_space = true;
                break;
            case CUPS_CSPACE_SW:
            case CUPS_CSPACE_W:
                supported_space = true;
                bits_per_pixel = 8;
                break;
            case CUPS_CSPACE_K:
                supported_space = true;
                bits_per_color = bits_per_pixel = 1;
                break;
            default:
                break;
        }
    }
    if (page.HWResolution[0] != (unsigned)(300 * scale) ||
        page.HWResolution[1] != (unsigned)(300 * scale) ||
        page.cupsWidth != width || page.cupsHeight != height ||
        !supported_space || page.cupsColorOrder != CUPS_ORDER_CHUNKED ||
        page.cupsBitsPerColor != bits_per_color ||
        page.cupsBitsPerPixel != bits_per_pixel ||
        page.cupsBytesPerLine != (width * bits_per_pixel + 7) / 8 ||
        page.NumCopies > 1 ||
        page.Duplex || page.cupsMediaType != 0) {
        fprintf(stderr, "%s\n", full_page
                ? "Expected a full-page Letter raster at 300 or 600 dpi in RGB or grayscale"
                : "Expected simplex 300 or 600 dpi monochrome jobs on supported media");
        return false;
    }

    if (color) {
        if (normal || paper != &paper_modes[0] || bits_per_pixel != 24) {
            fprintf(stderr, "ERROR: Experimental color requires plain Letter at 300 dpi with RGB input\n");
            return false;
        }
        memset(color_image, 0, sizeof(color_image));
    } else {
        memset(image, 0, sizeof(image));
    }
    unsigned char pixels[6 * MAX_PACKED_ROW];
    for (unsigned row = 0; row < height; row++) {
        if (cupsRasterReadPixels(raster, pixels, page.cupsBytesPerLine) !=
            page.cupsBytesPerLine) {
            fprintf(stderr, "Truncated raster page at row %u\n", row);
            return false;
        }
        int y = (int)row - margin;
        if (y < 0 || y >= print_height) {
            continue;
        }
        if (color) {
            store_color_row(pixels + 3 * margin, y, print_width);
            continue;
        }
        for (int x = 0; x < print_width; x++) {
            unsigned light = grayscale(pixels, x + margin, page.cupsColorSpace);
            // Normal mode combines two raster rows into a single nozzle row.
            // Approximate the coverage without the vendor halftone tables.
            unsigned dots = normal ? ((255000 - light) * (y % 2 == 0 ? 3 : 1) + 127500) /
                                      255000 : (light < 128000 ? 15 : 0);
            image[y / scale][x / 2] += dots << (x % 2 == 0 ? 4 : 0);
        }
    }

    return true;
}

static bool encode_job(int input, bool full_page, FILE *output, bool color)
{
    cups_raster_t *raster = cupsRasterOpen(input, CUPS_RASTER_READ);
    cups_page_header2_t page;
    bool ok = false;
    if (!raster || !cupsRasterReadHeader2(raster, &page)) {
        fprintf(stderr, "Could not read a raster page header\n");
    } else {
        bool first_page = true;
        do {
            const struct paper_mode *paper = find_paper(&page, full_page);
            if (!paper) {
                fprintf(stderr, "Unsupported raster size: %ux%u\n",
                        page.cupsWidth, page.cupsHeight);
                ok = false;
                break;
            }
            ok = read_image(raster, page, full_page, paper, color) &&
                 (color ? write_color_page(output, first_page) :
                  write_page(output, first_page, page.HWResolution[0] == 600, paper));
            first_page = false;
        } while (ok && cupsRasterReadHeader2(raster, &page));
        ok = ok && write_bytes(output, reset, sizeof(reset));
    }
    if (raster) {
        cupsRasterClose(raster);
    }
    return ok;
}

static bool copy_job(FILE *job)
{
    if (fflush(job) != 0 || fseek(job, 0, SEEK_SET) != 0) {
        return false;
    }
    unsigned char buffer[16384];
    size_t length;
    while ((length = fread(buffer, 1, sizeof(buffer), job)) != 0) {
        if (!write_bytes(stdout, buffer, length)) {
            return false;
        }
    }
    return !ferror(job) && fflush(stdout) == 0;
}

int main(int argc, char **argv)
{
    bool full_page = argc == 2 && strcmp(argv[1], "--full-page-raster") == 0;
    bool color = argc == 2 && strcmp(argv[1], "--color") == 0;
    if (!full_page && !color && argc != 1 && argc != 6 && argc != 7) {
        fprintf(stderr, "Usage: %s [--full-page-raster | --color | job user title copies options [file]]\n",
                argv[0]);
        return EXIT_FAILURE;
    }
    if (argc >= 6) {
        cups_option_t *options = NULL;
        int count = cupsParseOptions(argv[5], 0, &options);
        const char *model = cupsGetOption("ColorModel", count, options);
        const char *mode = cupsGetOption("print-color-mode", count, options);
        color = mode && strcmp(mode, "color") == 0;
        if (!mode || strcmp(mode, "auto") == 0) {
            color = model && strcmp(model, "RGB") == 0;
        }
        cupsFreeOptions(count, options);
    }
    int input = STDIN_FILENO;
    if (argc == 7) {
        input = open(argv[6], O_RDONLY);
        if (input < 0) {
            perror("ERROR: Could not open raster input");
            return EXIT_FAILURE;
        }
    }
    // Validate every page before sending the first byte to the printer backend.
    FILE *job = tmpfile();
    if (!job) {
        perror("Could not stage print job");
    }
    bool ok = job && encode_job(input, full_page, job, color) && copy_job(job);
    if (argc == 7) {
        close(input);
    }
    if (job) {
        ok = fclose(job) == 0 && ok;
    }
    if (!ok) {
        fprintf(stderr, "ERROR: Could not encode the complete Brother print job\n");
    }
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
