#pragma once
// The message: word wrap and drawing with the fonts in MessageFonts.h.
// Kept out of the .ino so the Arduino IDE's automatic prototypes don't trip over these types.
// Uses the sketch's graphics and settings, so include it after they are defined.

struct TextLine
{
  const char *s;
  int n;  // characters
  int w;  // pixels
};

inline int glyphIndex(char c)
{
  return (c >= 32 && c <= 126) ? c - 32 : '?' - 32;
}

// splits s into lines no wider than maxW. New lines in s always break; with wrap,
// long lines break at spaces (or anywhere if a word is too long), without, they are cut.
int layoutText(const char *s, const MessageFont &f, int scale, int maxW, bool wrap, TextLine *lines, int maxLines)
{
  int count = 0;
  while (*s && count < maxLines)
  {
    const char *start = s, *p = s, *space = nullptr;
    int w = 0, wSpace = 0;
    bool broke = false;
    while (*p && *p != '\n')
    {
      int cw = f.widths[glyphIndex(*p)] * scale;
      if (w + cw > maxW && p > start)
      {
        if (!wrap)
        {
          lines[count++] = {start, (int)(p - start), w};
          while (*p && *p != '\n') p++; // drop the rest of the line
          s = *p ? p + 1 : p;
        }
        else if (space)
        {
          lines[count++] = {start, (int)(space - start), wSpace};
          s = space + 1;
        }
        else
        {
          lines[count++] = {start, (int)(p - start), w};
          s = p;
        }
        while (*s == ' ') s++;
        broke = true;
        break;
      }
      if (*p == ' ') { space = p; wSpace = w; }
      w += cw;
      p++;
    }
    if (!broke)
    {
      lines[count++] = {start, (int)(p - start), w};
      s = *p ? p + 1 : p;
    }
  }
  return count;
}

void drawTextLine(int x, int y, const TextLine &line, const MessageFont &f, int scale, int color)
{
  for (int i = 0; i < line.n; i++)
  {
    int g = glyphIndex(line.s[i]);
    const uint32_t *rows = f.rows + g * f.height;
    for (int r = 0; r < f.height; r++)
    {
      // one rectangle per run of lit pixels
      uint32_t bits = rows[r];
      int px = 0;
      while (bits)
      {
        int skip = __builtin_ctz(bits);
        bits >>= skip;
        px += skip;
        int run = __builtin_ctz(~bits);
        graphics.fillRect(x + px * scale, y + r * scale, run * scale, scale, color);
        bits >>= run;
        px += run;
      }
    }
    x += f.widths[g] * scale;
  }
}

struct MessageLayout
{
  static const int MAX_LINES = 12;
  TextLine lines[MAX_LINES];
  int count;
  int width, height;   // pixels of the whole block
  int lineStep;
};

void layoutMessage(MessageLayout &m, char *text, int maxW, int maxH)
{
  const MessageFont &f = *messageFonts[settings.msgFont];
  int scale = settings.msgSize;
  m.lineStep = (f.height + max(1, f.height / 6)) * scale;
  int maxLines = min(MessageLayout::MAX_LINES, max(1, (maxH + m.lineStep - f.height * scale) / m.lineStep));
  m.count = layoutText(text, f, scale, maxW, settings.msgWrap, m.lines, maxLines);
  m.width = 0;
  for (int i = 0; i < m.count; i++)
  {
    // trailing spaces don't count when centering
    while (m.lines[i].n && m.lines[i].s[m.lines[i].n - 1] == ' ')
      m.lines[i].w -= f.widths[0] * scale, m.lines[i].n--;
    m.width = max(m.width, m.lines[i].w);
  }
  m.height = m.count ? (m.count - 1) * m.lineStep + f.height * scale : 0;
}

void drawMessage(const MessageLayout &m, int cx, int y, int color)
{
  const MessageFont &f = *messageFonts[settings.msgFont];
  for (int i = 0; i < m.count; i++)
    drawTextLine(cx - m.lines[i].w / 2, y + i * m.lineStep, m.lines[i], f, settings.msgSize, color);
}

