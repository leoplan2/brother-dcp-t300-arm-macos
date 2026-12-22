#include <cups/ppd.h>
#include <cups/raster.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct pattern {
    const char *name;
    unsigned x, y, width, height;
    unsigned char rgb[3];
};

static const struct pattern patterns[] = {
    {"blank", 300, 300, 0, 0, {255, 255, 255}},
    {"black-line", 300, 300, 128, 1, {0, 0, 0}},
    {"black-block", 300, 300, 128, 64, {0, 0, 0}},
    {"black-shifted", 364, 332, 128, 64, {0, 0, 0}},
    {"red-block", 300, 300, 128, 64, {255, 0, 0}},
    {"green-block", 300, 300, 128, 64, {0, 255, 0}},
    {"blue-block", 300, 300, 128, 64, {0, 0, 255}},
};

static const struct pattern *find_pattern(const char *name)
{
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        if (strcmp(name, patterns[i].name) == 0) {
            return &patterns[i];
        }
    }
    return NULL;
}

static int write_page(cups_raster_t *raster, cups_page_header2_t *page,
                      const struct pattern *pattern, unsigned char *row)
{
    memset(row, 255, page->cupsBytesPerLine);
    int ok = cupsRasterWriteHeader2(raster, page);
    for (unsigned y = 0; ok && y < page->cupsHeight; y++) {
        if (y == pattern->y) {
            for (unsigned x = pattern->x; x < pattern->x + pattern->width; x++) {
                memcpy(row + 3 * x, pattern->rgb, sizeof(pattern->rgb));
            }
        }
        if (y == pattern->y + pattern->height) {
            memset(row, 255, page->cupsBytesPerLine);
        }
        ok = cupsRasterWritePixels(raster, row, page->cupsBytesPerLine) ==
             page->cupsBytesPerLine;
    }
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "Usage: %s PPD OPTIONS PATTERN [PATTERN ...]\n", argv[0]);
        return EXIT_FAILURE;
    }

    ppd_file_t *ppd = ppdOpenFile(argv[1]);
    if (!ppd) {
        fprintf(stderr, "Cannot read PPD: %s\n", argv[1]);
        return EXIT_FAILURE;
    }
    cups_option_t *options = NULL;
    int count = cupsParseOptions(argv[2], 0, &options);
    ppdMarkDefaults(ppd);
    cupsMarkOptions(ppd, count, options);
    cups_page_header2_t page = {0};
    int result = cupsRasterInterpretPPD(&page, ppd, count, options, NULL);
    cupsFreeOptions(count, options);
    ppdClose(ppd);
    if (result || page.cupsColorSpace != CUPS_CSPACE_RGB ||
        page.cupsColorOrder != CUPS_ORDER_CHUNKED ||
        page.cupsBitsPerPixel != 24 || page.cupsBitsPerColor != 8 ||
        page.cupsBytesPerLine < page.cupsWidth * 3) {
        fprintf(stderr, "Expected a full-size 8-bit RGB raster from the PPD\n");
        return EXIT_FAILURE;
    }
    page.NumCopies = 1;
    for (int i = 3; i < argc; i++) {
        const struct pattern *pattern = find_pattern(argv[i]);
        if (!pattern || page.cupsWidth < pattern->x + pattern->width ||
            page.cupsHeight < pattern->y + pattern->height) {
            fprintf(stderr, "Unknown pattern or pattern does not fit: %s\n", argv[i]);
            return EXIT_FAILURE;
        }
    }

    unsigned char *row = malloc(page.cupsBytesPerLine);
    if (!row) {
        perror("malloc");
        return EXIT_FAILURE;
    }
    cups_raster_t *raster = cupsRasterOpen(STDOUT_FILENO, CUPS_RASTER_WRITE_COMPRESSED);
    int ok = raster != NULL;
    for (int i = 3; ok && i < argc; i++) {
        ok = write_page(raster, &page, find_pattern(argv[i]), row);
    }
    if (raster) {
        cupsRasterClose(raster);
    }
    free(row);
    if (!ok) {
        fprintf(stderr, "Could not write CUPS raster\n");
    }
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
