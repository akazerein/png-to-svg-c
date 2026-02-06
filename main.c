/*
 * png2svg - PNG to SVG converter using potrace
 * Mirrors the Python version's behavior exactly.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define STB_IMAGE_IMPLEMENTATION
#include "lib/stb_image.h"

#include "lib/potrace/potracelib.h"
#include "lib/potrace/bitmap.h"

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s INPUT.png [-o OUTPUT.svg] [-t THRESHOLD] [--turdsize N] [--alphamax F]\n"
        "\n"
        "  -o FILE       Output SVG file (default: input with .svg extension)\n"
        "  -t N          Brightness threshold 0-255 (default: 128)\n"
        "  --turdsize N  Suppress speckles up to this size (default: 2)\n"
        "  --alphamax F  Corner threshold (default: 1.0)\n",
        prog);
    exit(1);
}

/* Check if a path traces the full image bounding box. */
static int is_bounding_box(potrace_path_t *path, int w, int h, double tolerance) {
    potrace_curve_t *curve = &path->curve;
    int n = curve->n;
    double minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;

    for (int i = 0; i < n; i++) {
        /* End point of each segment is c[i][2] */
        double x = curve->c[i][2].x;
        double y = curve->c[i][2].y;
        if (x < minx) minx = x;
        if (y < miny) miny = y;
        if (x > maxx) maxx = x;
        if (y > maxy) maxy = y;

        if (curve->tag[i] == POTRACE_CURVETO) {
            /* Also check control points c[i][0] and c[i][1] */
            for (int j = 0; j < 2; j++) {
                x = curve->c[i][j].x;
                y = curve->c[i][j].y;
                if (x < minx) minx = x;
                if (y < miny) miny = y;
                if (x > maxx) maxx = x;
                if (y > maxy) maxy = y;
            }
        } else {
            /* POTRACE_CORNER: also check the corner point c[i][1] */
            x = curve->c[i][1].x;
            y = curve->c[i][1].y;
            if (x < minx) minx = x;
            if (y < miny) miny = y;
            if (x > maxx) maxx = x;
            if (y > maxy) maxy = y;
        }
    }

    return (minx <= tolerance && miny <= tolerance &&
            maxx >= w - tolerance && maxy >= h - tolerance);
}

static void emit_path(FILE *fp, potrace_curve_t *curve) {
    int n = curve->n;
    if (n == 0) return;

    /* Start point is the endpoint of the last segment */
    fprintf(fp, "M%.3f,%.3f", curve->c[n - 1][2].x, curve->c[n - 1][2].y);

    for (int i = 0; i < n; i++) {
        if (curve->tag[i] == POTRACE_CURVETO) {
            fprintf(fp, "C%.3f,%.3f %.3f,%.3f %.3f,%.3f",
                curve->c[i][0].x, curve->c[i][0].y,
                curve->c[i][1].x, curve->c[i][1].y,
                curve->c[i][2].x, curve->c[i][2].y);
        } else {
            /* POTRACE_CORNER: line to corner point, then line to endpoint */
            fprintf(fp, "L%.3f,%.3f", curve->c[i][1].x, curve->c[i][1].y);
            fprintf(fp, "L%.3f,%.3f", curve->c[i][2].x, curve->c[i][2].y);
        }
    }
    fprintf(fp, "Z");
}

/* Build default output path: replace extension with .svg */
static char *default_output(const char *input) {
    const char *dot = strrchr(input, '.');
    size_t base_len = dot ? (size_t)(dot - input) : strlen(input);
    char *out = malloc(base_len + 5); /* .svg + NUL */
    if (!out) { perror("malloc"); exit(1); }
    memcpy(out, input, base_len);
    memcpy(out + base_len, ".svg", 5);
    return out;
}

int main(int argc, char **argv) {
    const char *input = NULL;
    const char *output = NULL;
    int threshold = 128;
    int turdsize = 2;
    double alphamax = 1.0;
    int free_output = 0;

    /* Parse arguments */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            threshold = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--turdsize") == 0 && i + 1 < argc) {
            turdsize = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--alphamax") == 0 && i + 1 < argc) {
            alphamax = atof(argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
        } else if (argv[i][0] != '-') {
            input = argv[i];
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            usage(argv[0]);
        }
    }

    if (!input) {
        fprintf(stderr, "Error: no input file specified\n");
        usage(argv[0]);
    }

    if (!output) {
        output = default_output(input);
        free_output = 1;
    }

    /* Load image */
    int img_w, img_h, channels;
    unsigned char *pixels = stbi_load(input, &img_w, &img_h, &channels, 4); /* force RGBA */
    if (!pixels) {
        fprintf(stderr, "Error: cannot load '%s': %s\n", input, stbi_failure_reason());
        return 1;
    }

    /* Create potrace bitmap */
    potrace_bitmap_t *bm = bm_new(img_w, img_h);
    if (!bm) {
        fprintf(stderr, "Error: cannot allocate bitmap\n");
        stbi_image_free(pixels);
        return 1;
    }

    /* Convert to grayscale with alpha compositing onto white, then threshold.
     * Potrace coordinate system has y=0 at bottom, but the bitmap scanline
     * order in bm_new is top-to-bottom in memory with y=0 being the bottom
     * row. We need to flip: pixel row 0 (top) goes to bitmap row h-1. */
    for (int y = 0; y < img_h; y++) {
        for (int x = 0; x < img_w; x++) {
            unsigned char *px = pixels + (y * img_w + x) * 4;
            unsigned char r = px[0], g = px[1], b = px[2], a = px[3];

            /* Alpha composite onto white */
            double af = a / 255.0;
            double cr = r * af + 255 * (1 - af);
            double cg = g * af + 255 * (1 - af);
            double cb = b * af + 255 * (1 - af);

            /* Luminance (same as PIL's "L" mode) */
            int gray = (int)(0.299 * cr + 0.587 * cg + 0.114 * cb + 0.5);

            /* Dark pixels (< threshold) = foreground = 1 */
            BM_UPUT(bm, x, y, gray < threshold ? 1 : 0);
        }
    }

    stbi_image_free(pixels);

    /* Set up potrace parameters */
    potrace_param_t *param = potrace_param_default();
    if (!param) {
        fprintf(stderr, "Error: cannot allocate potrace parameters\n");
        bm_free(bm);
        return 1;
    }
    param->turdsize = turdsize;
    param->alphamax = alphamax;

    /* Trace */
    potrace_state_t *state = potrace_trace(param, bm);
    potrace_param_free(param);
    bm_free(bm);

    if (!state || state->status != POTRACE_STATUS_OK) {
        fprintf(stderr, "Error: potrace tracing failed\n");
        if (state) potrace_state_free(state);
        return 1;
    }

    /* Write SVG */
    int to_stdout = (strcmp(output, "-") == 0);
    FILE *fp = to_stdout ? stdout : fopen(output, "w");
    if (!fp) {
        perror(output);
        potrace_state_free(state);
        return 1;
    }

    fprintf(fp, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" viewBox=\"0 0 %d %d\">\n",
        img_w, img_h, img_w, img_h);
    fprintf(fp, "<path d=\"\n");

    int path_idx = 0;
    for (potrace_path_t *p = state->plist; p; p = p->next, path_idx++) {
        /* Skip first curve if it traces the image border */
        if (path_idx == 0 && is_bounding_box(p, img_w, img_h, 1.0)) {
            continue;
        }
        emit_path(fp, &p->curve);
        fprintf(fp, "\n");
    }

    fprintf(fp, "\" fill=\"black\" fill-rule=\"evenodd\"/>\n");
    fprintf(fp, "</svg>\n");

    if (!to_stdout) {
        fclose(fp);
        fprintf(stderr, "Wrote %s\n", output);
    }

    potrace_state_free(state);
    if (free_output) free((void *)output);
    return 0;
}
