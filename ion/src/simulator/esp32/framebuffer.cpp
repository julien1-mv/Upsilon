/* Image de l'écran en RAM (320x240 RGB565, 150 Ko, placée en PSRAM par l'édition de liens).
 * Upsilon dessine dedans ; refresh() n'envoie à l'écran que le rectangle modifié. */
#include "framebuffer.h"
#include "display.h"
#include "hal.h"
#include <ion/display.h>

static KDColor sPixels[Ion::Display::Width * Ion::Display::Height];
static bool sFrameBufferActive = true;
static KDRect sDirty = KDRectZero;

namespace Ion {
namespace Display {

static KDFrameBuffer sFrameBuffer = KDFrameBuffer(sPixels, KDSize(Ion::Display::Width, Ion::Display::Height));

void pushRect(KDRect r, const KDColor * pixels) {
  if (sFrameBufferActive) { sFrameBuffer.pushRect(r, pixels); sDirty = sDirty.unionedWith(r); }
}
void pushRectUniform(KDRect r, KDColor c) {
  if (sFrameBufferActive) { sFrameBuffer.pushRectUniform(r, c); sDirty = sDirty.unionedWith(r); }
}
void pullRect(KDRect r, KDColor * pixels) {
  if (sFrameBufferActive) { sFrameBuffer.pullRect(r, pixels); }
}

}
namespace Simulator {
namespace Framebuffer {
const KDColor * address() { return sPixels; }
void setActive(bool enabled) { sFrameBufferActive = enabled; }
}
namespace Display {
void draw() {
  if (hal_display_full_request()) { sDirty = KDRect(0, 0, Ion::Display::Width, Ion::Display::Height); }
  KDRect r = sDirty.intersectedWith(KDRect(0, 0, Ion::Display::Width, Ion::Display::Height));
  sDirty = KDRectZero;
  if (r.isEmpty()) { return; }
  hal_lcd_push(r.left(), r.top(), r.width(), r.height(),
               reinterpret_cast<const uint16_t *>(sPixels + r.top() * Ion::Display::Width + r.left()),
               Ion::Display::Width);
}
}
}
}
