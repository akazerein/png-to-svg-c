# png2svg

A self-contained PNG-to-SVG converter written in C. Converts raster images to scalable vector graphics using the [potrace](http://potrace.sourceforge.net/) tracing algorithm.

Works best with **monochrome or high-contrast images** — logos, icons, line art, text, and similar graphics. Not intended for photographs.

## Build

Requires only a C compiler. No system dependencies.

```
make
```

## Quick Start

1. Drop your PNG files into the `input/` folder
2. Run `./convert`
3. Grab your SVGs from the `output/` folder

If there's a single PNG, the SVG goes directly into `output/`. If there are multiple PNGs, they're grouped into a timestamped folder like `output/Feb 7, 2026 - 01:29:21/`.

## Advanced Usage

You can also convert individual files directly:

```
./png2svg input.png -o output.svg
```

### Options

| Flag | Description | Default |
|------|-------------|---------|
| `-o FILE` | Output SVG file (`-` for stdout) | `input.svg` |
| `-t N` | Brightness threshold (0-255) | `128` |
| `--turdsize N` | Suppress speckles up to this many pixels | `2` |
| `--alphamax F` | Corner smoothness (0 = sharp, 1.34 = smooth) | `1.0` |

## Vendored Dependencies

All dependencies are included as source — nothing is installed system-wide.

- [stb_image](https://github.com/nothings/stb) — single-header image loader (public domain)
- [potrace](http://potrace.sourceforge.net/) — bitmap tracing library (GPL)
