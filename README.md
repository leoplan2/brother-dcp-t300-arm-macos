# Brother DCP-T300 on Apple Silicon

> [!WARNING]
> **Work in progress (WIP).** The core USB printing path works on macOS
> 27.3. Several print modes and maintenance features still need hardware
> testing, and compatibility with macOS 28 is unverified.

This project provides an ARM64 print filter for the Brother DCP-T300 on macOS.

## Feature matrix

**Implemented** covers working features within the scope shown. **WIP**
covers experimental implementations and features awaiting validation.
**Not implemented** covers features missing from the driver. **Hardware
limitation** covers features the DCP-T300 hardware cannot provide.

| Feature | Status | Current support |
| --- | --- | --- |
| USB monochrome printing on US Letter at 300 dpi | Implemented | Verified on paper over USB and from the macOS 27.3 print dialog. |
| ARM64 CUPS queue installation, updates, and removal | Implemented | The installer detects the Brother DCP-T300 USB connection directly, and the uninstaller removes the ARM64 queue and files. |
| PDF-to-printer conversion from Terminal | Implemented | Converts a PDF to a raw print job using the macOS rasterizer and ARM64 encoder. |
| PWG Raster and Apple Raster input | Implemented | The encoder produced the expected output for full-page, single-sided Letter samples at 300 dpi. |
| Multipage jobs and multiple copies | Implemented | Two collated copies of a two-page monochrome PDF printed in order on US Letter at 300 dpi through the ARM64 CUPS queue. |
| A4, Legal, Executive, A5, A6, envelopes, and small sheets | WIP | Available in the CUPS queue. Physical printing still needs verification. |
| Borderless monochrome printing | WIP | Available for Letter, A4, A6, and supported small sheets. Physical printing still needs verification. |
| Monochrome printing at 600 dpi | WIP | Experimental encoding. Physical output and halftoning still need verification. |
| Color on plain US Letter at 300 dpi | WIP | The sample printed over raw USB and through the ARM64 CUPS queue from Terminal. Color accuracy and printing from the macOS dialog still need verification. |
| Nozzle check and all-head cleaning | WIP | The generated commands match the Intel filter output. Testing on the printer is pending. |
| Ink-level refresh | WIP | Simulated replies matched the Intel filter. The USB reply from the printer still needs verification. |
| Printer Utility integration | WIP | The app is available. Launching it from System Settings still needs verification. |
| IPP printing through a host Mac | WIP | The local job handler produces the expected output. End-to-end IPP submission and USB printing still need verification. |
| macOS 28 compatibility | WIP | Compatibility testing is pending. |
| Color on other sizes or in borderless mode | Not implemented | Color currently requires plain US Letter with margins at 300 dpi. |
| Custom paper sizes | Not implemented | The driver uses predefined sizes. |
| Photo media and quality modes | Not implemented | The available print modes target plain paper. |
| Brother halftoning and color adjustments | Not implemented | The encoder uses its own tonal conversion and dithering. |
| Drying and print-head direction controls | Not implemented | The driver exposes neither setting. |
| General device status and PJL channel operations | Not implemented | Maintenance support covers nozzle check, cleaning, and ink levels. |
| Driver-assisted manual duplex | Not implemented | Brother documents manual duplex for this model. [Brother's duplex documentation](https://support.brother.com/g/b/sp/faqend.aspx?c=as_ot&faqid=faq00000073_025&lang=en&prod=dcpt300_all) |
| Automatic duplex printing | Hardware limitation | The DCP-T300 lacks automatic two-sided printing. [Brother's duplex documentation](https://support.brother.com/g/b/sp/faqend.aspx?c=as_ot&faqid=faq00000073_025&lang=en&prod=dcpt300_all) |
| Built-in Wi-Fi printing | Hardware limitation | The DCP-T300 connects over USB and has no wireless interface. [Brother's DCP-T300 specifications](https://support.brother.com/g/b/spec.aspx?c=us_ot&lang=en&prod=dcpt300_all) |

## Add the printer to macOS

Connect the printer over USB. The installer detects the DCP-T300 USB
connection directly, so the original Brother driver and queue are not
required. From the project directory, run the installer in Terminal with
the Xcode Command Line Tools installed.

```sh
sh install_queue.sh
```

The installer requests administrator privileges to install the filter and
create a CUPS queue named **Brother DCP-T300 ARM64**. On macOS 27.3,
`lpadmin` may warn that PPD printer drivers are deprecated. The installer
prints `Brother DCP-T300 ARM64 is ready to select in the macOS print dialog`
after CUPS accepts the queue. Open
[`captures/text-test.pdf`](captures/text-test.pdf) in Preview and select
**Brother DCP-T300 ARM64** in the print dialog.

Run `sh install_queue.sh --update` to refresh an existing ARM64 queue
connected to the same printer. If the printer is not detected, an update
reuses the USB device URI already stored on the ARM64 queue.

## Remove the printer from macOS

Run the uninstaller from the project directory. It removes the ARM64 CUPS
queue, the installed filters, the utility app, and the queue's PPD files.
The original Brother driver and queues, if present, are left unchanged.

```sh
sh uninstall.sh
```

## Full-page raster input

The encoder can read full-page PWG Raster or Apple Raster for single-sided
Letter jobs. The IPP prototype advertises 300 dpi. The encoder accepts
8-bit RGB and grayscale, and 1-bit black PWG Raster. It crops the page to
the printer's margins, then applies the same monochrome encoding as the
CUPS filter.

```sh
/tmp/raster_to_t300 --full-page-raster < letter-300dpi.ras > letter-t300.bin
```

Five test jobs covering PWG Raster in RGB, grayscale and 1-bit black and
Apple Raster in RGB and grayscale matched the previously printed rectangle
job byte for byte.

## Printer maintenance

Install or [update the ARM64 queue](#add-the-printer-to-macos) before using
the maintenance tools. In System Settings, select **Printers & Scanners**,
choose **Brother DCP-T300 ARM64**, and open **Options & Supplies**. Use
**Open Printer Utility** in the Utility tab if macOS shows that tab. You can
also open the installed app directly.

```sh
open "/Library/Printers/DCP-T300-ARM64/DCP-T300 Utility.app"
```

The utility has **Refresh Ink Levels** and **Clean Print Heads** buttons.
Open **Printer Info** from the macOS print dialog to view the system's supply
levels. You can also run the maintenance commands from the project directory
with the printer connected over USB.

```sh
sh maintenance.sh nozzle-check
sh maintenance.sh clean
sh maintenance.sh ink
```

`nozzle-check` prints the printer's built-in check pattern. `clean` starts
an all-head cleaning cycle and uses ink. `ink` queries the printer without
starting a cleaning cycle. It waits for the CUPS job and displays the
reported levels in the order Magenta, Cyan, Yellow, Black. A value of
`-1` means the level is unavailable for that channel. The refresh identifies
whether bidirectional USB was unavailable, the printer did not respond, or
its reply did not contain tank levels. Check the transparent tank windows
when software cannot show a level.

To compare the result with the original Brother queue on the same printer,
run `sh maintenance.sh ink-reference`. This sends the same read-only request
to the installed Intel command filter through the `Brother_DCP_T300` queue.
Allow up to two minutes for the reference job. If it is still processing,
run `sh maintenance.sh ink-reference-status [JOB_ID]` to wait for that job
without submitting another request. With no job ID, the script checks the
most recent job on the Brother queue and verifies its title.

The cleaning and nozzle-check commands match Brother's Intel filter byte
for byte. The ink command enables Brother's maintenance notifications
through the CUPS USB back channel, requests `INFO BRMAINTENANCE`, reads
`INFOMAINTE` reports, and disables notifications before returning. The four
reported values matched the Intel filter for simulated replies, including its
percentage buckets. The refreshed USB reply and the utility launch from
System Settings still need a physical check.

## Test the experimental IPP printer

This prototype uses the macOS `ippeveprinter` test server. It listens on
localhost and advertises Letter at 300 dpi in monochrome. It accepts one
copy per job. It uses the native encoder directly and requires
no PPD or existing print queue. The Xcode Command Line Tools are needed
to build the encoder.

From the project directory, start the server in one Terminal window with
a new spool directory.

```sh
sh start_ipp.sh --capture ./ipp-capture
```

In another Terminal window, submit the [PWG Raster sample](captures/rectangle-pwg.ras).

```sh
ipptool -t -T 15 -d filetype=image/pwg-raster -f captures/rectangle-pwg.ras \
  ipp://localhost:8631/ipp/print /usr/share/cups/ipptool/print-job-and-wait.test
```

The server saves the encoded job as a `.prn` file in `ipp-capture`.
Compare it with [the previously printed rectangle](captures/rectangle-test-arm64.bin).

For a physical test, stop the capture server and start USB mode with the
Brother connected. This mode additionally requires `libusb` and `pkg-config`.
Submit the same sample with `ipptool` again. No administrator privileges
are needed to start the service.

```sh
sh start_ipp.sh --usb ./ipp-usb
```

Direct calls to the IPP job handler produced the expected bytes from both
raster formats. The development environment blocks Bonjour and local
listeners, so IPP submission and direct USB printing through this service
still need to be tested from a regular macOS Terminal.

## Convert and print a PDF from Terminal

The converter uses the macOS PDF rasterizer and the ARM64 encoder. It requires
Python and the Xcode Command Line Tools. Use a Letter PDF and a new output
filename. Pass `--resolution 600` to select the experimental mode and
`--paper A4` or another supported size to change the paper.

```sh
python3 pdf_to_t300.py document.pdf document-t300.bin
lp -d Brother_DCP_T300 -n 1 -o raw document-t300.bin
```

[`captures/text-test-arm64.bin`](captures/text-test-arm64.bin) is the print
job for the English sample PDF. An earlier version of the sample was verified
on paper. [`captures/rectangle-test-arm64.bin`](captures/rectangle-test-arm64.bin)
is the original rectangle test job that was verified on paper.

The [A4 sample PDF](captures/a4-test.pdf) and its
[encoded print job](captures/a4-test-arm64.bin) are available for testing
the A4 path at 300 dpi.

## Test experimental color

The color mode uses four ink planes and the observed 51-pass schedule for
plain US Letter at 300 dpi. It uses an independent CMYK conversion and
ordered dithering. The color sample printed on the DCP-T300 both as a raw
USB job and as a PDF submitted to the ARM64 CUPS queue from Terminal.
Color accuracy against the Intel driver and printing in color from the macOS
print dialog still need verification.

Open [the color sample](captures/color-test.pdf) in Preview, select
**US Letter** with margins and color on the ARM64 queue, and leave the
resolution at 300 dpi. To test the same sample via the existing raw USB queue,
send [the encoded color job](captures/color-test-arm64.bin). You can also
convert a one-page or multipage Letter PDF using `pdf_to_t300.py --color`.

```sh
lp -d Brother_DCP_T300 -n 1 -o raw captures/color-test-arm64.bin
```

## Capture reference jobs

The test harness builds an ARM64 generator for synthetic CUPS Raster pages and
runs the installed Intel filter through Rosetta. It requires the Brother driver,
Rosetta, Python 3.9 or later, and the Xcode Command Line Tools. Run the following
command from the project directory with a new destination directory.

```sh
python3 capture.py ./new-captures
```

Use `--pages` to capture a custom page sequence from the Intel driver.

```sh
python3 capture.py ./normal-job \
  --options 'PageSize=Letter BRResolution=PlainNormal BRMonoColor=Mono' \
  --pages blank black-line black-block
```

Each test saves a `.ras` input page, a `.bin` print job, and a `.log` diagnostic
file. The tests use Letter paper and the PPD's Fast quality setting. They run
outside the print queue and send no data over USB. The filter reported
`DEBUG: No response! 3` in this setup and completed the captures.

## Observed print format

On macOS 27.3 with Brother PPD version 4.0.6, all twelve reference jobs matched
byte for byte across two complete runs. Both copies of the blank monochrome
page also matched each other.

| Monochrome page | Bytes |
| --- | ---: |
| Blank | 9,340 |
| Black line | 9,669 |
| Black rectangle | 16,851 |
| Shifted black rectangle | 17,066 |

The observed jobs begin with 4,608 zero bytes followed by `1b 7c 01 00 0e` and
end with `0c 1b 40`. The blank monochrome page and the three monochrome pages
with marks first differ at offset `0x244c`. The blank page continues with
`46 a0 41`, and the pages with marks continue with `69 76 54 32 01` (`ivT2`
followed by `01`). The filter's `SendFeedCommand` symbol confirms that `46`
is a paper feed command followed by two little-endian bytes.

In the tested mode, each `ivT2\x01` band describes 210 rows. `Z` represents a
blank row. `G` precedes a two-byte little-endian compressed length and the row
data. In each control byte, the five low bits count zero bytes and the three
high bits count the literal bytes that follow. Each row expands to 1,240 bytes
representing print dots.

A4, Legal, Executive, A5, A6, and the small sheet sizes use a 209-row band
that starts at the first marked row after a gap. The printer advances over
blank bands. Each emitted band starts with `g` records containing counts by
dot value. The records use a plane byte, a dot-value byte, and a 32-bit
little-endian count. Row data uses the same `G` and `Z` records.

## Build and verify the filter

`raster_to_t300.c` accepts CUPS Raster RGB pages and generates a monochrome
Brother job. It supports CUPS filter arguments and can also read from standard
input and write to standard output. It selects the paper setup from the raster
dimensions and uses `probe` as the job name. The 300 dpi mode uses a simple threshold.
The 600 dpi mode approximates grayscale coverage by combining two raster rows.

```sh
clang -arch arm64 -std=c11 -Wall -Wextra -Werror raster_to_t300.c -lcups -o /tmp/raster_to_t300
/tmp/raster_to_t300 < captures/mono-blank.ras > /tmp/t300-blank.bin
cmp captures/mono-blank.bin /tmp/t300-blank.bin
```

The native encoder reproduces both blank captures byte for byte. For the other
three monochrome captures and eight single-dot probes, the native jobs matched
the reference feed commands, bands, rows, and byte positions containing ink.
The byte values can differ because the Brother filter applies its own halftoning.
On macOS 27.3, the macOS PDF rasterizer and the ARM64 filter ran in sequence
through `cupsfilter` with this project's PPD. The original text sample
matched the job verified over USB. The English sample matched
[`captures/text-test-arm64.bin`](captures/text-test-arm64.bin) byte for byte.

## Intel driver parity

Three-page blank jobs matched the Intel output byte for byte at both 300 and
600 dpi. Marked jobs at both resolutions matched the page and band counts.
Blank page setup and feed commands also matched for borderless Letter and all
four envelope sizes. The CUPS chain generated those paper sizes at both
resolutions. The ARM64 CUPS queue printed two collated copies of a
two-page monochrome PDF on Letter at 300 dpi, with pages in order in each
copy. The 600 dpi, borderless, and envelope modes still need physical
verification.

For 15 additional paper choices including A4 and Legal, blank pages matched
Intel byte for byte at both resolutions. Marked pages matched feed commands,
band placement, the total number of dots counted per band, and the extent of
the marked bytes. The macOS CUPS chain generated all 30 size and resolution
combinations. Physical printing on these sizes still needs verification.

The ARM64 maintenance filter generates `PrintSelfTestPage` and `Clean`
jobs. Both matched the Intel filter byte for byte. Cleaning performs an
all-head purge, including when the command includes `Black` or `Color`.
These comparisons were performed without sending the commands to a printer.

For cyan, magenta, yellow, black and red patches, the color prototype
matched the Intel filter's feed commands, band positions, ink planes and
marked byte extents in unidirectional mode with color matching disabled.
The vendor halftoning still differs.

Remaining differences include color on other sizes, custom sizes, photo
media types and quality modes, drying and head-direction options, vendor
halftoning, color adjustments, general device status reporting, and PJL
channel operations.

## License

The project's source code and documentation are available under the
[MIT License](LICENSE).
