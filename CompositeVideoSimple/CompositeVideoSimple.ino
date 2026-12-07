//code by bitluni (send me a high five if you like the code)
//ported to the ESP32-C6: output through PARLIO and a 4-bit resistor DAC, see README.md

#include "CompositeGraphics.h"
#include "Image.h"
#include "CompositeOutput.h"

#include "luni.h"
#include "font6x8.h"

//one pixel is one 125 ns sample by one line
//max: NTSC 422x226, PAL 414x247 (larger values are clamped; PAL rows above ~32 may be in overscan)
const int XRES = 320;
const int YRES = 200;

//DAC pins, least significant bit first (see README.md for the resistor values)
const int DAC_PINS[4] = {18, 19, 20, 21};

//Composite output using the desired mode (PAL/NTSC). It centers the picture automatically
CompositeOutput composite(CompositeOutput::NTSC, XRES, YRES, DAC_PINS);
//Graphics drawing into the output buffers
CompositeGraphics graphics(XRES, YRES);

//image and font from the included headers created by the converter. Each image uses its own namespace.
Image<CompositeGraphics> luni0(luni::xres, luni::yres, luni::pixels);

//font is based on ASCII starting from char 32 (space), width end height of the monospace characters. 
//All characters are stored in an image vertically. Value 0 is background.
Font<CompositeGraphics> font(6, 8, font6x8::pixels);

void setup()
{
  Serial.begin(115200);
  //allocating the signal buffers and starting the output
  if(!composite.init())
    Serial.println("composite output failed to start (out of memory or PARLIO unavailable)");
  //attaching the graphics to the output buffers
  graphics.init(composite);
  //select font
  graphics.setFont(font);
}

void draw()
{
  //clearing background and starting to draw
  graphics.begin(0);
  //drawing an image
  luni0.draw(graphics, 200, 10);

  //drawing a frame
  graphics.fillRect(27, 18, 160, 30, 10);
  graphics.rect(27, 18, 160, 30, 20);

  //setting text color, transparent background
  graphics.setTextColor(50);
  //text starting position
  graphics.setCursor(30, 20);
  //printing some lines of text
  graphics.print("hello!");
  graphics.print(" free memory: ");
  graphics.print((int)heap_caps_get_free_size(MALLOC_CAP_DEFAULT));
  graphics.print("\nrendered frame: ");
  static int frame = 0;
  graphics.print(frame, 10, 4); //base 10, at least 4 characters 
  graphics.print("\n        in hex: ");
  graphics.print(frame, 16, 4);
  frame++;

  //drawing some lines
  for(int i = 0; i <= 100; i++)
  {
    graphics.line(50, i + 60, 50 + i, 160, i / 2);
    graphics.line(150, 160 - i, 50 + i, 60, i / 2);
  }
  
  //draw single pixel
  graphics.dot(20, 190, 10);
  
  //finished drawing, swap back and front buffer to display it
  graphics.end();
}

void loop()
{
  draw();
}
