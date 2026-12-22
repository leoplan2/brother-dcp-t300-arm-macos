"""Capture the installed Brother DCP-T300 filter output without using a queue."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

DEFAULT_PPD = Path("/etc/cups/ppd/Brother_DCP_T300.ppd")
DEFAULT_FILTER = Path(
    "/Library/Printers/Brother/Filter/rastertobrotherT300.bundle/"
    "Contents/MacOS/rastertobrotherT300"
)
PATTERNS = (
    "blank", "black-line", "black-block", "black-shifted",
    "red-block", "green-block", "blue-block",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="New directory for the captures")
    parser.add_argument("--ppd", type=Path, default=DEFAULT_PPD)
    parser.add_argument("--filter", type=Path, default=DEFAULT_FILTER)
    parser.add_argument("--pages", nargs="+", choices=PATTERNS)
    parser.add_argument("--options", help="CUPS job options for a custom page sequence")
    args = parser.parse_args()
    if args.options and not args.pages:
        parser.error("--options requires --pages")

    ppd = args.ppd.resolve()
    vendor_filter = args.filter.resolve()
    for path in (ppd, vendor_filter):
        if not path.is_file():
            parser.error(f"File not found: {path}")
    args.output.mkdir()

    source = Path(__file__).with_name("make_raster.c")
    env = os.environ.copy()
    env.update(PPD=str(ppd), CONTENT_TYPE="application/vnd.cups-raster")
    with tempfile.TemporaryDirectory(prefix="brother-raster-") as build:
        generator = Path(build) / "make_raster"
        subprocess.run(
            ["/usr/bin/clang", "-arch", "arm64", "-Wall", "-Wextra",
             "-Wno-deprecated-declarations", str(source), "-lcups",
             "-o", str(generator)],
            check=True,
        )
        if args.pages:
            options = args.options or "PageSize=Letter BRResolution=PlainFast BRMonoColor=Mono"
            cases = [("job", options, args.pages)]
        else:
            cases = [
                (f"{mode.lower()}-{pattern}",
                 f"PageSize=Letter BRResolution=PlainFast BRMonoColor={mode}",
                 [pattern.removesuffix("-repeat")])
                for mode, patterns in (("Mono", (*PATTERNS[:4], "blank-repeat")),
                                       ("Color", PATTERNS))
                for pattern in patterns
            ]
        for name, options, pages in cases:
            raster = args.output / f"{name}.ras"
            output = args.output / f"{name}.bin"
            log = args.output / f"{name}.log"
            with raster.open("wb") as stream:
                subprocess.run(
                    [str(generator), str(ppd), options, *pages],
                    stdout=stream, check=True, timeout=30,
                )
            with output.open("wb") as stream, log.open("wb") as errors:
                result = subprocess.run(
                    ["/usr/bin/arch", "-x86_64", str(vendor_filter),
                     "1", "probe", "probe", "1", options, str(raster.resolve())],
                    env=env, stdin=subprocess.DEVNULL, stdout=stream,
                    stderr=errors, timeout=60,
                )
            data = output.read_bytes()
            if result.returncode or not data:
                raise SystemExit(
                    f"{name}: filter returned {result.returncode}, "
                    f"output is {len(data)} bytes. See {log}."
                )
            print(f"{name:20} {len(data):7}  {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
