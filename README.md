# ESP32CompositeVideo (ESP32-C6 port)

Generates a grayscale composite video signal (PAL or NTSC) with an ESP32-C6.

This is a port of bitluni's ESP32 composite video project. The original ESP32 drove the signal out of its built-in DAC on GPIO25. The ESP32-C6 has no DAC and only one core, so this version works differently:

- A **4-bit resistor DAC** on four GPIOs produces the signal.
- The **Parallel IO (PARLIO)** peripheral streams the samples by DMA at 8 MHz. The CPU never touches the output, so rendering gets the whole core.
- Each output buffer holds a complete video field, sync pulses included. Graphics draw straight into the back buffer, which is then swapped to the front.
- The output is progressive (240p NTSC / 288p PAL, the way old game consoles do it), so there is no interlace flicker.

It should also work on other chips with a PARLIO TX unit (ESP32-H2, -C5, -P4), but only the C6 has been considered.

## Hardware

You need an ESP32-C6 board, four resistors and an RCA (yellow AV) socket or cable.

```
GPIO21 (bit 3) ---[ 330 R ]---+
GPIO20 (bit 2) ---[ 680 R ]---+
GPIO19 (bit 1) ---[ 1.3 k ]---+----> RCA center pin (video)
GPIO18 (bit 0) ---[ 2.7 k ]---+
GND -----------------------------> RCA outer ring
```

With the TV's 75 ohm input as the load, these values give about 0 V (sync tip) to 1.0 V (white) in 16 even steps. Use 1% resistors if you have them; 5% works.

The pins are set by `DAC_PINS` in the sketches. GPIO18–21 were picked because the C6 gives them no other job (strapping, USB, JTAG or flash). They are broken out on the ESP32-C6-DevKitC-1 and on the Seeed XIAO ESP32C6. Avoid GPIO4, 5, 8, 9 and 15 (strapping pins), GPIO12 and 13 (USB) and GPIO24–30 (flash).

If the picture looks too dark or too bright, change the `dacVolts` constructor argument of `CompositeOutput` to the voltage your DAC actually produces with all four bits high into 75 ohm.

## Software

- Arduino IDE or arduino-cli with the Espressif **arduino-esp32 core**. Select an ESP32-C6 board. The code has been compiled against core 4.0.0. 3.x should also work, since it includes the same PARLIO driver, but it hasn't been tried.
- `CompositeVideoSimple` shows the 2D drawing functions: lines, rectangles, text and images.
- `CompositeVideo` renders a flat-shaded 3D mesh. Pick the model with the `#define` at the top.
- Both sketches default to NTSC. For PAL, change `CompositeOutput::NTSC` to `CompositeOutput::PAL`.
- `Image2Header` converts image files to C++ headers.
- `StlConverter2` converts binary STL files to C++ mesh headers.
- `Image2Mesh` turns a logo image (PNG, JPG, ...) straight into an extruded 3D mesh header, with a live preview and a triangle count sized for the C6. Save it as `custom.h` in the `CompositeVideo` folder and uncomment `#define CUSTOM`.

Colors use a 0–54 scale, the same as the original project, so existing image headers keep working. The 4-bit DAC only has about 11 gray levels between black and white, so in-between colors are produced with 2×2 ordered dithering. Pass `dither = false` to the `CompositeOutput` constructor to turn that off.

## Limits compared with the original ESP32 version

- **Gray levels:** about 11 real levels plus dithering, where the original had about 54.
- **Maximum picture size:** 422×226 pixels on NTSC and 414×247 on PAL. One pixel is one 125 ns sample by one line.
- **Pixel shape:** pixels are not square. `composite.pixelAspect` gives the horizontal scale to apply; the 3D sketch already uses it.
- **Memory:** both field buffers come out of internal RAM, about 133 KB for NTSC and 160 KB for PAL. The 3D sketch also needs about 60 KB for triangle sorting.
- **3D speed:** the C6 has no floating-point unit, and the mesh code uses `float` throughout, so the 3D demo will run noticeably slower than on the original ESP32. Moving `Matrix`/`Mesh` to fixed point would be the fix if that matters.
- **Gaps between transfers:** the C6's PARLIO cannot loop a buffer and sends at most 65,535 bytes per transfer, so each field goes out as 2–3 transfers with a gap of a few microseconds between them. The code only puts those gaps in the vertical blanking interval or below the picture, and holds the blanking level during them. TVs tolerate this, but it's the least standard part of the signal. If one shows a bent or unstable first few lines, that's the place to look.

## Status

The signal generation and drawing code has been checked off-target by decoding the generated buffers: sync timing, levels and the picture. Both sketches compile without warnings against arduino-esp32 4.0.0 for the ESP32-C6-DevKitC-1. It has **not** been tested on real hardware with a TV yet.

## Original project

Watch the project video on YouTube:
https://youtu.be/5t1_XNc3vNw

and check the project page:
http://bitluni.net/esp32-composite-video

# License

CC0. Do whatever you like with the code but I will be thankful
if you attribute me. Keep the spirit alive :-)

- bitluni
