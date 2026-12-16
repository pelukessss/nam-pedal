#include "st7789.h"
#include "t3k_pedal.h"
#include "daisy_seed.h"

using namespace daisy;

namespace t3k_pedal {
namespace {

// Panel orientation, MADCTL: MV (0x20) swaps rows and columns for landscape,
// MX (0x40) / MY (0x80) mirror. 0x60 is landscape with the module's pin
// header on the left; TO CHECK on the mounted screen (0xA0 turns it 180°).
// Add 0x08 (BGR) if red and blue come out swapped on the test screen.
constexpr uint8_t kMadctl = 0x60;
// IPS panels need display inversion on to show true colours. TO CHECK: if
// the test screen's colours look like a negative, set this to false.
constexpr bool kInvert = true;

constexpr uint32_t kSpiTimeoutMs = 100;
constexpr size_t   kChunk        = 4096; // bytes per HAL transfer

SpiHandle spi;
GPIO      pin_cs, pin_dc, pin_rst, pin_bl;

// Scratch for pixel runs: one glyph at the largest size in use
// (Font_16x26 x2 = 32 x 52 px) or a stretch of a filled rectangle.
alignas(4) uint8_t pixbuf[8192];

} // namespace

void St7789::Command(uint8_t cmd)
{
    pin_dc.Write(false);
    pin_cs.Write(false);
    spi.BlockingTransmit(&cmd, 1, kSpiTimeoutMs);
    pin_cs.Write(true);
}

void St7789::Data(const uint8_t* data, size_t size)
{
    pin_dc.Write(true);
    pin_cs.Write(false);
    while(size > 0)
    {
        const size_t n = size > kChunk ? kChunk : size;
        spi.BlockingTransmit(const_cast<uint8_t*>(data), n, kSpiTimeoutMs);
        data += n;
        size -= n;
    }
    pin_cs.Write(true);
}

void St7789::Window(int x0, int y0, int x1, int y1)
{
    const uint8_t caset[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
    const uint8_t raset[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
    Command(0x2A); // CASET
    Data(caset, 4);
    Command(0x2B); // RASET
    Data(raset, 4);
    Command(0x2C); // RAMWR
}

void St7789::Init()
{
    pin_cs.Init(pins::kLcdCs, GPIO::Mode::OUTPUT);
    pin_dc.Init(pins::kLcdDc, GPIO::Mode::OUTPUT);
    pin_rst.Init(pins::kLcdReset, GPIO::Mode::OUTPUT);
    pin_bl.Init(pins::kLcdBacklight, GPIO::Mode::OUTPUT);
    pin_cs.Write(true);
    pin_bl.Write(false);

    SpiHandle::Config cfg;
    cfg.periph         = SpiHandle::Config::Peripheral::SPI_1;
    cfg.mode           = SpiHandle::Config::Mode::MASTER;
    cfg.direction      = SpiHandle::Config::Direction::TWO_LINES_TX_ONLY;
    cfg.datasize       = 8;
    cfg.clock_polarity = SpiHandle::Config::ClockPolarity::LOW;
    cfg.clock_phase    = SpiHandle::Config::ClockPhase::ONE_EDGE;
    cfg.nss            = SpiHandle::Config::NSS::SOFT;
    // SPI1 kernel clock is PLL2P (~50 MHz in libDaisy): /2 = ~25 MHz, well
    // inside the ST7789's 62.5 MHz write limit even over a short ribbon.
    cfg.baud_prescaler      = SpiHandle::Config::BaudPrescaler::PS_2;
    cfg.pin_config.sclk     = pins::kLcdSck;
    cfg.pin_config.mosi     = pins::kLcdMosi;
    cfg.pin_config.miso     = Pin();
    cfg.pin_config.nss      = Pin();
    spi.Init(cfg);

    pin_rst.Write(true);
    System::Delay(5);
    pin_rst.Write(false);
    System::Delay(10);
    pin_rst.Write(true);
    System::Delay(120);

    Command(0x01); // SWRESET
    System::Delay(150);
    Command(0x11); // SLPOUT
    System::Delay(120);
    Command(0x3A); // COLMOD: 16 bit/pixel
    Data8(0x55);
    Command(0x36); // MADCTL
    Data8(kMadctl);
    Command(kInvert ? 0x21 : 0x20); // INVON / INVOFF
    Command(0x13);                  // NORON
    Fill(0);
    Command(0x29); // DISPON
    System::Delay(20);
}

void St7789::SetBacklight(bool on)
{
    pin_bl.Write(on);
}

void St7789::FillRect(int x, int y, int w, int h, uint16_t color)
{
    if(x < 0)
        w += x, x = 0;
    if(y < 0)
        h += y, y = 0;
    if(x + w > kWidth)
        w = kWidth - x;
    if(y + h > kHeight)
        h = kHeight - y;
    if(w <= 0 || h <= 0)
        return;

    size_t total = (size_t)w * h * 2;
    const size_t fill = total < sizeof(pixbuf) ? total : sizeof(pixbuf);
    for(size_t i = 0; i < fill; i += 2)
    {
        pixbuf[i]     = color >> 8;
        pixbuf[i + 1] = color & 0xff;
    }
    Window(x, y, x + w - 1, y + h - 1);
    pin_dc.Write(true);
    pin_cs.Write(false);
    while(total > 0)
    {
        const size_t n = total > fill ? fill : total;
        spi.BlockingTransmit(pixbuf, n, kSpiTimeoutMs);
        total -= n;
    }
    pin_cs.Write(true);
}

int St7789::TextWidth(const char* text, const FontDef& font, int scale)
{
    int n = 0;
    while(text[n])
        n++;
    return n * font.FontWidth * scale;
}

int St7789::DrawText(int            x,
                     int            y,
                     const char*    text,
                     const FontDef& font,
                     int            scale,
                     uint16_t       fg,
                     uint16_t       bg)
{
    const int gw = font.FontWidth * scale;
    const int gh = font.FontHeight * scale;
    if((size_t)gw * gh * 2 > sizeof(pixbuf) || y < 0 || y + gh > kHeight)
        return 0;
    int cx = x;
    for(const char* p = text; *p; p++)
    {
        if(cx + gw > kWidth)
            break;
        char ch = *p;
        if(ch < 32 || ch > 126)
            ch = '?';
        const uint16_t* rows = font.data + (ch - 32) * font.FontHeight;
        size_t          k    = 0;
        for(int r = 0; r < gh; r++)
        {
            const uint16_t bits = rows[r / scale];
            for(int c = 0; c < gw; c++)
            {
                const uint16_t px = ((bits << (c / scale)) & 0x8000) ? fg : bg;
                pixbuf[k++]       = px >> 8;
                pixbuf[k++]       = px & 0xff;
            }
        }
        Window(cx, y, cx + gw - 1, y + gh - 1);
        Data(pixbuf, k);
        cx += gw;
    }
    return cx - x;
}

} // namespace t3k_pedal
