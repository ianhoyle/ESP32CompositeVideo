#pragma once
// Composite video output for the ESP32-C6 (and other chips with a PARLIO TX unit).
//
// The C6 has no DAC, so the signal is produced by a 4-bit resistor DAC on four GPIOs
// driven by the Parallel IO (PARLIO) peripheral through DMA. See README.md for the circuit.
//
// How it works:
// - Each output buffer holds one complete video field (sync pulses, blanking and picture)
//   as 4-bit DAC samples at 8 MHz, two samples per byte (low nibble first).
// - Output is progressive ("240p" NTSC / "288p" PAL): every field shows the same picture.
// - The C6's PARLIO unit cannot loop a buffer and caps one transfer at 65535 bytes, so a
//   field is sent as 2-3 back-to-back transfers. The short pause between transfers (a few
//   microseconds of blanking level) is only ever placed in the vertical blanking interval
//   or below the picture, where it does no harm.
// - A small high-priority task keeps the transfer queue full. The CPU never touches the
//   samples, so rendering gets nearly all of the single core.
// - Double buffering: graphics draw into the back buffer; swap() presents it and waits
//   until the previous front buffer is no longer being sent.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "driver/parlio_tx.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#define IRAM_ATTR
#endif

typedef struct
{
  float lineMicros;
  float syncMicros;       // horizontal sync pulse width
  float blankEndMicros;   // line start to start of active video
  float frontPorchMicros; // end of active video to next sync
  float equalizingMicros; // equalizing pulse width
  float syncVolts;
  float blankVolts;
  float blackVolts;
  float whiteVolts;
  short lines;            // lines per (progressive) field
  short linesFirstVisible;// first line of the nominal picture area
  short linesOverscanTop;
  short linesOverscanBottom;
  float imageAspect;
} TechProperties;

const TechProperties PALProperties = {
  .lineMicros = 64,
  .syncMicros = 4.7,
  .blankEndMicros = 10.5,
  .frontPorchMicros = 1.65,
  .equalizingMicros = 2.35,
  .syncVolts = -0.3,
  .blankVolts = 0.0,
  .blackVolts = 0.0,
  .whiteVolts = 0.7,
  .lines = 312,
  .linesFirstVisible = 23,
  .linesOverscanTop = 9,
  .linesOverscanBottom = 9,
  .imageAspect = 4. / 3.
};

const TechProperties NTSCProperties = {
  .lineMicros = 63.5,
  .syncMicros = 4.7,
  .blankEndMicros = 9.2,
  .frontPorchMicros = 1.5,
  .equalizingMicros = 2.3,
  .syncVolts = -0.286,
  .blankVolts = 0.0,
  .blackVolts = 0.054,
  .whiteVolts = 0.714,
  .lines = 262,
  .linesFirstVisible = 21,
  .linesOverscanTop = 6,
  .linesOverscanBottom = 9,
  .imageAspect = 4. / 3.
};

class CompositeOutput
{
  public:
  enum Mode
  {
    PAL,
    NTSC
  };

  static const int DATA_BITS = 4;                // DAC resolution (PARLIO bus width)
  static const int DAC_LEVELS = 1 << DATA_BITS;
  static const uint32_t SAMPLE_RATE = 8000000;   // 240 MHz PLL / 30, exact
  static const int MAX_CHUNKS = 4;
  static const int MAX_TRANSFER_BYTES = 65535;   // C6 PARLIO hardware limit per transfer
  static const int SETTLE_LINES = 8;             // keep the picture this far below a transfer gap
  static const int MAX_COLOR = 54;               // color scale used by graphics and image headers

  // DAC pins, least significant bit first. GPIO18-21 are free of strapping/USB/JTAG/flash
  // duties on the C6 and are broken out on the DevKitC-1 and the XIAO ESP32C6.
  static constexpr int defaultPins[DATA_BITS] = {18, 19, 20, 21};

  const TechProperties &properties;

  // signal timing in samples
  int samplesLine;
  int samplesSync;
  int samplesActiveStart;
  int samplesActive;
  int samplesFrontPorch;
  int samplesEqualizing;
  int bytesLine;

  // DAC levels
  uint8_t levelSync;
  uint8_t levelBlank;
  uint8_t levelBlack;
  uint8_t levelWhite;

  // picture placement
  int xres;
  int yres;
  int pixelStartSample; // first sample of picture column 0 (always even)
  int topLine;          // field line of picture row 0
  float pixelAspect;    // horizontal scale needed to draw a square: pixel height / pixel width

  // transfers per field
  int chunkCount;
  int chunkStartLine[MAX_CHUNKS];
  int chunkLines[MAX_CHUNKS];
  int maxChunkBytes;

  // color (0..MAX_COLOR) to DAC nibble, per 2x2 ordered-dither position ((y & 1) * 2 + (x & 1))
  uint8_t colorToLevel[4][256];
  // DAC nibble back to color, for reading pixels
  uint8_t levelToColor[DAC_LEVELS];

  uint8_t *fields[2];
  uint8_t **rows[2];    // per buffer: pointer to the byte holding picture column 0 of each row
  volatile int frontIndex;

  volatile uint32_t fieldsStarted;
  volatile uint32_t chunksDone;

  int pins[DATA_BITS];

  // xres/yres are the requested picture size in pixels (one pixel = one 125 ns sample by
  // one line); they are clamped to what fits. dacVolts is the voltage the DAC produces
  // with all bits high into the TV's 75 ohm load (1.0 V with the resistor values in the README).
  CompositeOutput(Mode mode, int xres_, int yres_, const int *pins_ = defaultPins, float dacVolts = 1.0, bool dither = true)
    : properties((mode == NTSC) ? NTSCProperties : PALProperties)
  {
    for (int i = 0; i < DATA_BITS; i++)
      pins[i] = pins_[i];
    fields[0] = fields[1] = 0;
    rows[0] = rows[1] = 0;
    frontIndex = 0;
    fieldsStarted = 0;
    chunksDone = 0;
#ifdef ESP_PLATFORM
    tx = 0;
    task = 0;
#endif

    double samplesPerMicro = SAMPLE_RATE * 0.000001;
    samplesLine = (int)(samplesPerMicro * properties.lineMicros + 1) & ~1;
    samplesSync = samplesPerMicro * properties.syncMicros + 0.5;
    samplesActiveStart = samplesPerMicro * properties.blankEndMicros + 0.5;
    samplesFrontPorch = samplesPerMicro * properties.frontPorchMicros + 0.5;
    samplesActive = samplesLine - samplesActiveStart - samplesFrontPorch;
    samplesEqualizing = samplesPerMicro * properties.equalizingMicros + 0.5;
    bytesLine = samplesLine / 2;

    // levels: sync tip is 0 V (all bits low), dacVolts is all bits high
    double levelsPerVolt = (DAC_LEVELS - 1) / dacVolts;
    levelSync = 0;
    levelBlank = clampLevel((properties.blankVolts - properties.syncVolts) * levelsPerVolt + 0.5);
    levelBlack = clampLevel((properties.blackVolts - properties.syncVolts) * levelsPerVolt + 0.5);
    levelWhite = clampLevel((properties.whiteVolts - properties.syncVolts) * levelsPerVolt + 0.5);
    if (levelBlack < levelBlank) levelBlack = levelBlank;
    buildColorTables(dither);

    // split the field into transfers: the vertical sync block, then as many lines as fit per transfer
    // Every transfer starts and ends on a 4-byte boundary to satisfy DMA alignment.
    int maxLinesPerChunk = MAX_TRANSFER_BYTES / bytesLine;
    while ((maxLinesPerChunk * bytesLine) & 3) maxLinesPerChunk--;
    int vsyncChunkLines = VSYNC_BLOCK_LINES;
    while ((vsyncChunkLines * bytesLine) & 3) vsyncChunkLines++;
    chunkCount = 0;
    chunkStartLine[chunkCount] = 0;
    chunkLines[chunkCount++] = vsyncChunkLines;
    for (int line = vsyncChunkLines; line < properties.lines && chunkCount < MAX_CHUNKS; )
    {
      int n = properties.lines - line;
      if (n > maxLinesPerChunk) n = maxLinesPerChunk;
      chunkStartLine[chunkCount] = line;
      chunkLines[chunkCount++] = n;
      line += n;
    }
    maxChunkBytes = 0;
    for (int i = 0; i < chunkCount; i++)
      if (chunkLines[i] * bytesLine > maxChunkBytes)
        maxChunkBytes = chunkLines[i] * bytesLine;

    // horizontal placement: centered in the active area, starting on a whole byte
    xres = xres_ < samplesActive ? xres_ : samplesActive;
    xres &= ~1;
    pixelStartSample = (samplesActiveStart + (samplesActive - xres) / 2) & ~1;

    // vertical placement: centered in the picture area, but entirely inside one transfer
    // and at least SETTLE_LINES below the transfer gap so the TV has resynced
    int firstLine = properties.linesFirstVisible + properties.linesOverscanTop;
    int lastLine = properties.lines - properties.linesOverscanBottom; // exclusive
    yres = yres_ < lastLine - firstLine ? yres_ : lastLine - firstLine;
    topLine = firstLine + (lastLine - firstLine - yres) / 2;
    for (int i = 1; i < chunkCount; i++)
    {
      int start = chunkStartLine[i] + SETTLE_LINES;
      int end = chunkStartLine[i] + chunkLines[i];
      if (topLine >= end) continue;
      if (topLine < start) topLine = start;
      if (topLine + yres > end) topLine = end - yres;
      if (topLine < start)
      {
        topLine = start;
        yres = end - start;
      }
      break;
    }

    int nominalLines = properties.lines - properties.linesFirstVisible;
    pixelAspect = (float(samplesActive) / nominalLines) / properties.imageAspect;
  }

  // Allocates the buffers, builds the sync structure and starts the output.
  // Returns false if memory or the PARLIO unit could not be allocated.
  bool init()
  {
    int fieldBytes = properties.lines * bytesLine;
    for (int b = 0; b < 2; b++)
    {
#ifdef ESP_PLATFORM
      fields[b] = (uint8_t *)heap_caps_aligned_alloc(4, fieldBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
#else
      fields[b] = (uint8_t *)malloc(fieldBytes);
#endif
      rows[b] = (uint8_t **)malloc(sizeof(uint8_t *) * yres);
      if (!fields[b] || !rows[b]) return false;
      buildField(fields[b]);
      for (int y = 0; y < yres; y++)
        rows[b][y] = fields[b] + (topLine + y) * bytesLine + pixelStartSample / 2;
    }
#ifdef ESP_PLATFORM
    return startOutput();
#else
    return true;
#endif
  }

  uint8_t **backRows()
  {
    return rows[1 - frontIndex];
  }

  // Presents the back buffer. Waits until the old front buffer has finished its last
  // transfer, then returns it as the new back buffer.
  uint8_t **swap()
  {
    frontIndex = 1 - frontIndex;
#ifdef ESP_PLATFORM
    // any field numbered up to s may still have been queued with the old buffer
    uint32_t s = fieldsStarted;
    while (chunksDone / chunkCount < s)
      vTaskDelay(1);
#endif
    return rows[1 - frontIndex];
  }

  // Writes the complete sync/blanking structure of one field.
  void buildField(uint8_t *field)
  {
    for (int line = 0; line < properties.lines; line++)
    {
      uint8_t *l = field + line * bytesLine;
      fill(l, 0, samplesLine, levelBlank);
      if (line < 3 || (line >= 6 && line < VSYNC_BLOCK_LINES))
      {
        // equalizing pulses, two per line
        fill(l, 0, samplesEqualizing, levelSync);
        fill(l, samplesLine / 2, samplesEqualizing, levelSync);
      }
      else if (line < 6)
      {
        // broad (vertical sync) pulses, serrated with a gap of one hsync width
        fill(l, 0, samplesLine / 2 - samplesSync, levelSync);
        fill(l, samplesLine / 2, samplesLine / 2 - samplesSync, levelSync);
      }
      else
      {
        fill(l, 0, samplesSync, levelSync);
        if (line >= properties.linesFirstVisible)
          fill(l, samplesActiveStart, samplesActive, levelBlack);
      }
    }
  }

  // stores DAC level for sample i of a line (low nibble goes out first)
  static inline void setSample(uint8_t *line, int i, uint8_t level)
  {
    uint8_t &b = line[i >> 1];
    if (i & 1)
      b = (b & 0x0f) | (level << 4);
    else
      b = (b & 0xf0) | level;
  }

  static void fill(uint8_t *line, int start, int count, uint8_t level)
  {
    for (int i = start; i < start + count; i++)
      setSample(line, i, level);
  }

  private:
  static const int VSYNC_BLOCK_LINES = 9; // 3 equalizing, 3 broad, 3 equalizing

  static uint8_t clampLevel(double l)
  {
    if (l < 0) return 0;
    if (l > DAC_LEVELS - 1) return DAC_LEVELS - 1;
    return (uint8_t)l;
  }

  void buildColorTables(bool dither)
  {
    // 2x2 Bayer thresholds in quarters
    static const int bayer[4] = {0, 2, 3, 1};
    int range = levelWhite - levelBlack;
    for (int c = 0; c < 256; c++)
    {
      // colors above MAX_COLOR are white, values >= 128 are negative chars and so black
      int color = c >= 128 ? 0 : (c > MAX_COLOR ? MAX_COLOR : c);
      int quarters = (color * range * 4 + MAX_COLOR / 2) / MAX_COLOR;
      for (int p = 0; p < 4; p++)
      {
        int level;
        if (dither)
          level = (quarters >> 2) + ((quarters & 3) > bayer[p] ? 1 : 0);
        else
          level = (quarters + 2) >> 2;
        if (level > range) level = range;
        colorToLevel[p][c] = levelBlack + level;
      }
    }
    for (int l = 0; l < DAC_LEVELS; l++)
    {
      int v = l - levelBlack;
      if (v < 0) v = 0;
      if (v > range) v = range;
      levelToColor[l] = range ? (v * MAX_COLOR + range / 2) / range : 0;
    }
  }

#ifdef ESP_PLATFORM
  parlio_tx_unit_handle_t tx;
  TaskHandle_t task;

  static bool IRAM_ATTR onTransferDone(parlio_tx_unit_handle_t unit, const parlio_tx_done_event_data_t *edata, void *user)
  {
    CompositeOutput *o = (CompositeOutput *)user;
    o->chunksDone = o->chunksDone + 1; // only this ISR writes it
    return false;
  }

  static void outputTask(void *arg)
  {
    CompositeOutput *o = (CompositeOutput *)arg;
    parlio_transmit_config_t config;
    memset(&config, 0, sizeof(config));
    config.idle_value = o->levelBlank; // level held during the gap between transfers
    while (true)
    {
      // count the field before reading frontIndex; swap() relies on this order
      o->fieldsStarted = o->fieldsStarted + 1;
      uint8_t *field = o->fields[o->frontIndex];
      for (int i = 0; i < o->chunkCount; i++)
        parlio_tx_unit_transmit(o->tx,
          field + o->chunkStartLine[i] * o->bytesLine,
          o->chunkLines[i] * o->bytesLine * 8,
          &config);
    }
  }

  bool startOutput()
  {
    parlio_tx_unit_config_t config;
    memset(&config, 0, sizeof(config));
    config.clk_src = PARLIO_CLK_SRC_DEFAULT;
    config.clk_in_gpio_num = GPIO_NUM_NC;
    config.output_clk_freq_hz = SAMPLE_RATE;
    config.data_width = DATA_BITS;
    for (int i = 0; i < PARLIO_TX_UNIT_MAX_DATA_WIDTH; i++)
      config.data_gpio_nums[i] = i < DATA_BITS ? (gpio_num_t)pins[i] : GPIO_NUM_NC;
    config.clk_out_gpio_num = GPIO_NUM_NC;
    config.valid_gpio_num = GPIO_NUM_NC;
    // in flight plus queued: one field's transfers plus one, so the next is always ready
    config.trans_queue_depth = chunkCount + 1;
    config.max_transfer_size = maxChunkBytes;
    config.bit_pack_order = PARLIO_BIT_PACK_ORDER_LSB;
    if (parlio_new_tx_unit(&config, &tx) != ESP_OK)
      return false;

    parlio_tx_event_callbacks_t callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_trans_done = onTransferDone;
    if (parlio_tx_unit_register_event_callbacks(tx, &callbacks, this) != ESP_OK)
      return false;
    if (parlio_tx_unit_enable(tx) != ESP_OK)
      return false;

    // above the Arduino loop task so the queue never runs dry
    return xTaskCreate(outputTask, "compositeOutput", 3072, this, configMAX_PRIORITIES - 2, &task) == pdPASS;
  }
#endif
};
