//code by bitluni (send me a high five if you like the code)
//ported to the ESP32-C6: output through PARLIO and a 4-bit resistor DAC, see README.md

//#define SKULL
//#define LOGO
#define VENUS
//#define DRAGON
//#define CUSTOM  //your own mesh: make custom.h with Image2Mesh or StlConverter2 (name "custom") and put it in this folder

#include "Matrix.h"
#include "CompositeGraphics.h"
#include "Mesh.h"
#include "Image.h"
#include "CompositeOutput.h"

#include "skull.h"
#include "venus.h"
#include "logo3d.h"
#include "dragon.h"
#include "lablogo.h"
#if defined(CUSTOM)
#include "custom.h"
#endif

#include "font6x8.h"

//one pixel is one 125 ns sample by one line
//max: NTSC 422x226, PAL 414x247 (larger values are clamped; PAL rows above ~32 may be in overscan)
const int XRES = 320;
const int YRES = 200;

//DAC pins, least significant bit first (see README.md for the resistor values)
const int DAC_PINS[4] = {18, 19, 20, 21};

//Composite output using the desired mode (PAL/NTSC). It centers the picture automatically
CompositeOutput composite(CompositeOutput::NTSC, XRES, YRES, DAC_PINS);

//Graphics drawing into the output buffers, with a fixed buffer for sorting triangles.
//About half of a mesh's triangles face the camera, so 1600 covers the largest mesh (2539).
CompositeGraphics graphics(XRES, YRES, 1600);

#if defined(VENUS)
Mesh<CompositeGraphics> model(venus::vertexCount, venus::vertices, 0, 0, venus::triangleCount, venus::triangles, venus::triangleNormals);
#elif defined(DRAGON)
Mesh<CompositeGraphics> model(dragon::vertexCount, dragon::vertices, 0, 0, dragon::triangleCount, dragon::triangles, dragon::triangleNormals);
#elif defined(LOGO)
Mesh<CompositeGraphics> model(logo3d::vertexCount, logo3d::vertices, 0, 0, logo3d::triangleCount, logo3d::triangles, logo3d::triangleNormals);
#elif defined(SKULL)
Mesh<CompositeGraphics> model(skull::vertexCount, skull::vertices, 0, 0, skull::triangleCount, skull::triangles, skull::triangleNormals);
#elif defined(CUSTOM)
Mesh<CompositeGraphics> model(custom::vertexCount, custom::vertices, 0, 0, custom::triangleCount, custom::triangles, custom::triangleNormals);
#endif
Image<CompositeGraphics> image(lablogo::xres, lablogo::yres, lablogo::pixels);

Font<CompositeGraphics> font(6, 8, font6x8::pixels);

void setup()
{
  Serial.begin(115200);
  //allocating the signal buffers and starting the output
  if(!composite.init())
    Serial.println("composite output failed to start (out of memory or PARLIO unavailable)");
  //attaching the graphics to the output buffers
  if(!graphics.init(composite))
    Serial.println("not enough memory for the triangle buffer");
  //select font
  graphics.setFont(font);
  Serial.printf("picture %dx%d, free heap %d bytes\n", graphics.xres, graphics.yres, (int)heap_caps_get_free_size(MALLOC_CAP_DEFAULT));
}

void drawSkull()
{
  image.draw(graphics, 30, 70);
  static Matrix perspective = Matrix::translation(graphics.xres / 2, graphics.yres / 2, 0) * Matrix::scaling(100 * composite.pixelAspect, 100, 100) * Matrix::perspective(90, 1, 10);
  static float u = 0;
  static float v = 0;
  u += 0.05;
  v += 0.01;
  Matrix rotation = Matrix::rotation(u, 0, 1, 0) * Matrix::rotation(v, 1, 0, 0);
  Matrix m0 = perspective * Matrix::translation(-4, 1.7 * 0, 7) * rotation * Matrix::scaling(6);
  model.transform(m0, rotation);
  model.drawTriangles(graphics, 40);
  graphics.flush();
}

void drawVenus()
{
  static Matrix perspective = Matrix::translation(graphics.xres / 2, graphics.yres / 2, 0) * Matrix::scaling(100 * composite.pixelAspect, 100, 100) * Matrix::perspective(90, 1, 10);
  static float u = 0;
  u += 0.02;
  Matrix rotation = Matrix::rotation(-1.7, 1, 0, 0) * Matrix::rotation(u, 0, 0, 1);
  Matrix m0 = perspective * Matrix::translation(0, 1.7 * 0, 6) * rotation * Matrix::scaling(7);
  model.transform(m0, rotation);
  model.drawTriangles(graphics, 40);
  graphics.flush();
}

void drawLogo()
{
  static Matrix perspective = Matrix::translation(graphics.xres / 2, graphics.yres / 2, 0) * Matrix::scaling(100 * composite.pixelAspect, 100, 100) * Matrix::perspective(90, 1, 10);
  static float u = 0;
  u += 0.02;
  Matrix rotation = Matrix::rotation(-0.2, 1, 0, 0) * Matrix::rotation(u, 0, 1, 0);
  Matrix m0 = perspective * Matrix::translation(0, 1.7 * 0, 7) * rotation * Matrix::scaling(7);
  model.transform(m0, rotation);
  model.drawTriangles(graphics, 40);
  graphics.flush();
}

void drawDragon()
{
  static Matrix perspective = Matrix::translation(graphics.xres / 2, graphics.yres / 2, 0) * Matrix::scaling(100 * composite.pixelAspect, 100, 100) * Matrix::perspective(90, 1, 10);
  static float u = 0;
  u += 0.02;
  Matrix rotation = Matrix::rotation(-1.8 + sin(u * 0.3) * 0.2, 1, 0, 0) * Matrix::rotation(u, 0, 0, 1);
  Matrix m0 = perspective * Matrix::translation(0, 1.7 * 0, 6) * rotation * Matrix::scaling(8);
  model.transform(m0, rotation);
  model.drawTriangles(graphics, 40);
  graphics.flush();
}

void draw()
{
  static unsigned long lastMillis = 0;
  unsigned long t = millis();
  int fps = t > lastMillis ? 1000 / (t - lastMillis) : 0;
  lastMillis = t;

  graphics.begin(54);
  #if defined(LOGO) || defined(CUSTOM)
    drawLogo();
  #elif defined(VENUS)
    drawVenus();
  #elif defined(DRAGON)
    drawDragon();
  #elif defined(SKULL)
    drawSkull();
  #endif
  graphics.setTextColor(5);
  graphics.setCursor(30, 5);
  graphics.print("free memory: ");
  graphics.print((int)heap_caps_get_free_size(MALLOC_CAP_DEFAULT));
  graphics.print(" fps: ");
  graphics.print(fps, 10, 2);
  graphics.print(" triangles/s: ");
  graphics.print(fps * model.triangleCount);
  graphics.end();
}

void loop()
{
  draw();
}
