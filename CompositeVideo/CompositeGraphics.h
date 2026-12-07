#pragma once
#include <stdint.h>
#include <stdlib.h>
#include "CompositeOutput.h"
#include "Font.h"
#include "TriangleTree.h"

// Drawing directly into the output's signal buffers. Pixels are 4-bit DAC samples packed two
// per byte; colors use the 0..54 scale (CompositeOutput::MAX_COLOR) and are mapped to the
// available DAC levels with optional 2x2 ordered dithering.
class CompositeGraphics
{
  public:
  static const int MAX_COLOR = CompositeOutput::MAX_COLOR;

  int xres;
  int yres;
  uint8_t **backbuffer;
  CompositeOutput *output;
  int cursorX, cursorY, cursorBaseX;
  int frontColor, backColor;
  Font<CompositeGraphics> *font;

  TriangleTree<CompositeGraphics> *triangleBuffer;
  TriangleTree<CompositeGraphics> *triangleRoot;
  int triangleBufferSize;
  int triangleCount;

  CompositeGraphics(int w, int h, int initialTriangleBufferSize = 0)
    : xres(w),
    yres(h)
  {
    backbuffer = 0;
    output = 0;
    font = 0;
    cursorX = cursorY = cursorBaseX = 0;
    triangleBuffer = 0;
    triangleRoot = 0;
    triangleBufferSize = initialTriangleBufferSize;
    triangleCount = 0;
    frontColor = 50;
    backColor = -1;
  }

  // Call after output.init(). The resolution is clamped to what the output can show.
  bool init(CompositeOutput &out)
  {
    output = &out;
    if (xres > out.xres) xres = out.xres;
    if (yres > out.yres) yres = out.yres;
    backbuffer = out.backRows();
    if (triangleBufferSize > 0)
    {
      triangleBuffer = (TriangleTree<CompositeGraphics> *)malloc(sizeof(TriangleTree<CompositeGraphics>) * triangleBufferSize);
      if (!triangleBuffer)
      {
        triangleBufferSize = 0;
        return false;
      }
    }
    return true;
  }

  void setTextColor(int front, int back = -1)
  {
    //-1 = transparent back;
    frontColor = front;
    backColor = back;
  }

  void setFont(Font<CompositeGraphics> &font)
  {
    this->font = &font;
  }

  void setCursor(int x, int y)
  {
    cursorX = cursorBaseX = x;
    cursorY = y;
  }

  void print(const char *str)
  {
    if (!font) return;
    while (*str)
    {
      unsigned char ch = *str;
      if (ch >= 32 && ch < 128)
        font->drawChar(*this, cursorX, cursorY, ch, frontColor, backColor);
      cursorX += font->xres;
      if (cursorX + font->xres > xres || ch == '\n')
      {
        cursorX = cursorBaseX;
        cursorY += font->yres;
      }
      str++;
    }
  }

  void print(int number, int base = 10, int minCharacters = 1)
  {
    // unsigned so that INT_MIN doesn't overflow when negated
    bool sign = number < 0;
    unsigned int n = sign ? 0u - (unsigned int)number : (unsigned int)number;
    const char baseChars[] = "0123456789ABCDEF";
    char temp[34];
    temp[33] = 0;
    int i = 32;
    do
    {
      temp[i--] = baseChars[n % base];
      n /= base;
    } while (n > 0);
    if (sign)
      temp[i--] = '-';
    for (; i > 32 - minCharacters && i >= 0; i--)
      temp[i] = ' ';
    print(&temp[i + 1]);
  }

  inline void begin(int clear = -1, bool clearZ = true)
  {
    if (clear > -1)
      for (int y = 0; y < yres; y++)
        xLine(0, xres, y, clear);
    triangleCount = 0;
    triangleRoot = 0;
  }

  inline uint8_t level(int x, int y, char color)
  {
    return output->colorToLevel[((y & 1) << 1) | (x & 1)][(uint8_t)color];
  }

  inline void dotFast(int x, int y, char color)
  {
    CompositeOutput::setSample(backbuffer[y], x, level(x, y, color));
  }

  inline void dot(int x, int y, char color)
  {
    if ((unsigned int)x < (unsigned int)xres && (unsigned int)y < (unsigned int)yres)
      dotFast(x, y, color);
  }

  inline void dotAdd(int x, int y, char color)
  {
    if ((unsigned int)x < (unsigned int)xres && (unsigned int)y < (unsigned int)yres)
    {
      int c = get(x, y) + color;
      dotFast(x, y, c > MAX_COLOR ? MAX_COLOR : c);
    }
  }

  // reads back a pixel; the result is quantized to the DAC levels
  inline char get(int x, int y)
  {
    if ((unsigned int)x < (unsigned int)xres && (unsigned int)y < (unsigned int)yres)
    {
      uint8_t b = backbuffer[y][x >> 1];
      return output->levelToColor[(x & 1) ? b >> 4 : b & 0x0f];
    }
    return 0;
  }

  // fills [x0, x1) on row y, two pixels per byte where possible
  inline void xLine(int x0, int x1, int y, char color)
  {
    if (x0 > x1)
    {
      int xb = x0;
      x0 = x1;
      x1 = xb;
    }
    if (x0 < 0) x0 = 0;
    if (x1 > xres) x1 = xres;
    if (x0 >= x1) return;
    int x = x0;
    if (x & 1)
      dotFast(x++, y, color);
    uint8_t fill = level(0, y, color) | (level(1, y, color) << 4);
    uint8_t *p = backbuffer[y] + (x >> 1);
    for (; x + 1 < x1; x += 2)
      *p++ = fill;
    if (x < x1)
      dotFast(x, y, color);
  }

  void enqueueTriangle(short *v0, short *v1, short *v2, char color)
  {
    if (triangleCount >= triangleBufferSize) return;
    TriangleTree<CompositeGraphics> &t = triangleBuffer[triangleCount++];
    t.set(v0, v1, v2, color);
    if (triangleRoot)
      triangleRoot->add(&triangleRoot, t);
    else
      triangleRoot = &t;
  }

  void triangle(short *v0, short *v1, short *v2, char color)
  {
    short *v[3] = {v0, v1, v2};
    if (v[1][1] < v[0][1])
    {
      short *vb = v[0]; v[0] = v[1]; v[1] = vb;
    }
    if (v[2][1] < v[1][1])
    {
      short *vb = v[1]; v[1] = v[2]; v[2] = vb;
    }
    if (v[1][1] < v[0][1])
    {
      short *vb = v[0]; v[0] = v[1]; v[1] = vb;
    }
    int y = v[0][1];
    int xac = v[0][0] << 16;
    int xab = v[0][0] << 16;
    int xbc = v[1][0] << 16;
    int xaci = 0;
    int xabi = 0;
    int xbci = 0;
    if (v[1][1] != v[0][1])
      xabi = ((v[1][0] - v[0][0]) << 16) / (v[1][1] - v[0][1]);
    if (v[2][1] != v[0][1])
      xaci = ((v[2][0] - v[0][0]) << 16) / (v[2][1] - v[0][1]);
    if (v[2][1] != v[1][1])
      xbci = ((v[2][0] - v[1][0]) << 16) / (v[2][1] - v[1][1]);

    for (; y < v[1][1] && y < yres; y++)
    {
      if (y >= 0)
        xLine(xab >> 16, xac >> 16, y, color);
      xab += xabi;
      xac += xaci;
    }
    for (; y < v[2][1] && y < yres; y++)
    {
      if (y >= 0)
        xLine(xbc >> 16, xac >> 16, y, color);
      xbc += xbci;
      xac += xaci;
    }
  }

  void line(int x1, int y1, int x2, int y2, char color)
  {
    int x, y, xe, ye;
    int dx = x2 - x1;
    int dy = y2 - y1;
    int dx1 = labs(dx);
    int dy1 = labs(dy);
    int px = 2 * dy1 - dx1;
    int py = 2 * dx1 - dy1;
    if (dy1 <= dx1)
    {
      if (dx >= 0)
      {
        x = x1;
        y = y1;
        xe = x2;
      }
      else
      {
        x = x2;
        y = y2;
        xe = x1;
      }
      dot(x, y, color);
      while (x < xe)
      {
        x = x + 1;
        if (px < 0)
        {
          px = px + 2 * dy1;
        }
        else
        {
          if ((dx < 0 && dy < 0) || (dx > 0 && dy > 0))
            y = y + 1;
          else
            y = y - 1;
          px = px + 2 * (dy1 - dx1);
        }
        dot(x, y, color);
      }
    }
    else
    {
      if (dy >= 0)
      {
        x = x1;
        y = y1;
        ye = y2;
      }
      else
      {
        x = x2;
        y = y2;
        ye = y1;
      }
      dot(x, y, color);
      while (y < ye)
      {
        y = y + 1;
        if (py <= 0)
        {
          py = py + 2 * dx1;
        }
        else
        {
          if ((dx < 0 && dy < 0) || (dx > 0 && dy > 0))
            x = x + 1;
          else
            x = x - 1;
          py = py + 2 * (dx1 - dy1);
        }
        dot(x, y, color);
      }
    }
  }

  inline void flush()
  {
    if (triangleRoot)
      triangleRoot->draw(*this);
  }

  // shows the finished frame and switches drawing to the other buffer
  inline void end()
  {
    backbuffer = output->swap();
  }

  void fillRect(int x, int y, int w, int h, int color)
  {
    if (x < 0)
    {
      w += x;
      x = 0;
    }
    if (y < 0)
    {
      h += y;
      y = 0;
    }
    if (y + h > yres)
      h = yres - y;
    for (int j = y; j < y + h; j++)
      xLine(x, x + w, j, color);
  }

  void rect(int x, int y, int w, int h, int color)
  {
    fillRect(x, y, w, 1, color);
    fillRect(x, y, 1, h, color);
    fillRect(x, y + h - 1, w, 1, color);
    fillRect(x + w - 1, y, 1, h, color);
  }
};
