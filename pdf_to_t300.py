"""Convert a PDF to a Brother DCP-T300 print job."""

import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pdf", type=Path)
    parser.add_argument("output", type=Path, help="New print job file")
    parser.add_argument("--resolution", type=int, choices=(300, 600), default=300)
    parser.add_argument("--color", action="store_true", help="Experimental Letter color at 300 dpi")
    parser.add_argument(
        "--paper", default="Letter",
        choices=(
            "Letter", "Letter.Fullbleed", "A4", "A4.Fullbleed", "Legal", "Executive",
            "A5", "A6", "A6.Fullbleed", "4x6", "4x6.Fullbleed", "5x8", "5x8.Fullbleed",
            "3.5x5", "3.5x5.Fullbleed", "5x7", "5x7.Fullbleed",
            "EnvDL", "EnvC5", "Env10", "EnvMonarch",
        ),
    )
    parser.add_argument(
        "--ppd", type=Path, default=Path("/etc/cups/ppd/Brother_DCP_T300.ppd")
    )
    args = parser.parse_args()
    if args.color and (args.paper != "Letter" or args.resolution != 300):
        parser.error("Experimental color requires non-borderless Letter at 300 dpi")
    if not args.pdf.is_file():
        parser.error(f"PDF not found: {args.pdf}")
    if args.output.exists():
        parser.error(f"Output already exists: {args.output}")

    source = Path(__file__).with_name("raster_to_t300.c")
    with tempfile.TemporaryDirectory(prefix="brother-pdf-") as work:
        encoder = Path(work) / "raster_to_t300"
        raster = Path(work) / "page.ras"
        subprocess.run(
            ["/usr/bin/clang", "-arch", "arm64", "-std=c11", "-Wall", "-Wextra",
             str(source), "-lcups", "-o", str(encoder)],
            check=True,
        )
        with raster.open("wb") as stream:
            quality = "PlainNormal" if args.resolution == 600 else "PlainFast"
            mode = "Color" if args.color else "Mono"
            model = "RGB" if args.color else "Gray"
            result = subprocess.run(
                ["/usr/sbin/cupsfilter", "-i", "application/pdf",
                 "-m", "application/vnd.cups-raster", "-p", str(args.ppd.resolve()),
                 "-o", f"PageSize={args.paper}", "-o", f"BRResolution={quality}",
                 "-o", f"Resolution={args.resolution}dpi",
                 "-o", f"BRMonoColor={mode}", "-o", f"ColorModel={model}",
                 str(args.pdf.resolve())],
                stdout=stream, stderr=subprocess.PIPE, text=True,
            )
        if result.returncode:
            raise SystemExit(result.stderr.strip() or "Could not rasterize the PDF")
        encode = [str(encoder)]
        if args.color:
            encode.append("--color")
        with raster.open("rb") as stream:
            result = subprocess.run(
                encode, stdin=stream, capture_output=True
            )
        if result.returncode:
            raise SystemExit(result.stderr.decode(errors="replace").strip())
        with args.output.open("xb") as stream:
            stream.write(result.stdout)


if __name__ == "__main__":
    main()
