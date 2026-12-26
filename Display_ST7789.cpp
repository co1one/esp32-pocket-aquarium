#include "Display_ST7789.h"
#include "src/panel_layout.h"
#include "src/power_logic.h"
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <cstring>

static constexpr int LcdBatchRows = 16;
static_assert(aquarium::W % LcdBatchRows == 0);
static constexpr size_t LcdStripeBytes = LcdBatchRows * aquarium::H * 2;
static spi_device_handle_t s_lcdSpi = nullptr;
static spi_device_handle_t s_lcdCmdSpi = nullptr;
static uint8_t *s_dmaStripe[2] = {nullptr, nullptr};

void SPI_Init()
{
  if (s_lcdSpi) return;
  spi_bus_config_t buscfg{};
  buscfg.mosi_io_num = EXAMPLE_PIN_NUM_MOSI;
  buscfg.miso_io_num = -1;
  buscfg.sclk_io_num = EXAMPLE_PIN_NUM_SCLK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;
  buscfg.max_transfer_sz = int(LcdStripeBytes + 16);
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));

  spi_device_interface_config_t devcfg{};
  devcfg.clock_speed_hz = SPIFreq; // 80 MHz GDMA hardware SPI for pixel stripes!
  devcfg.mode = 0;
  devcfg.spics_io_num = -1;        // Manual CS holds low across all 20 ping-pong stripes!
  devcfg.queue_size = 2;
  devcfg.flags = SPI_DEVICE_NO_DUMMY;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &devcfg, &s_lcdSpi));

  // Dedicated 20 MHz command handle (>3x inside ST7789T3 62.5 MHz write spec) so cold-battery
  // power-on init, SLPOUT, DISPON, and CASET/RASET commands never glitch on marginal 3V3 ramp-up!
  spi_device_interface_config_t cmdcfg{};
  cmdcfg.clock_speed_hz = 20000000;
  cmdcfg.mode = 0;
  cmdcfg.spics_io_num = -1;
  cmdcfg.queue_size = 1;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &cmdcfg, &s_lcdCmdSpi));

  for (int i = 0; i < 2; ++i) {
    s_dmaStripe[i] = static_cast<uint8_t *>(
        heap_caps_aligned_alloc(32, LcdStripeBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
  }
}

void LCD_WriteCommand(uint8_t Cmd)
{
  spi_device_handle_t dev = s_lcdCmdSpi ? s_lcdCmdSpi : s_lcdSpi;
  if (!dev) return;
  spi_transaction_t t{};
  t.flags = SPI_TRANS_USE_TXDATA;
  t.length = 8;
  t.tx_data[0] = Cmd;
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, LOW);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, LOW);
  spi_device_polling_transmit(dev, &t);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
}

void LCD_WriteData(uint8_t Data)
{
  spi_device_handle_t dev = s_lcdCmdSpi ? s_lcdCmdSpi : s_lcdSpi;
  if (!dev) return;
  spi_transaction_t t{};
  t.flags = SPI_TRANS_USE_TXDATA;
  t.length = 8;
  t.tx_data[0] = Data;
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, LOW);
  spi_device_polling_transmit(dev, &t);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
}

void LCD_WriteData_Word(uint16_t Data)
{
  spi_device_handle_t dev = s_lcdCmdSpi ? s_lcdCmdSpi : s_lcdSpi;
  if (!dev) return;
  spi_transaction_t t{};
  t.flags = SPI_TRANS_USE_TXDATA;
  t.length = 16;
  t.tx_data[0] = uint8_t(Data >> 8);
  t.tx_data[1] = uint8_t(Data & 0xFFu);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, LOW);
  spi_device_polling_transmit(dev, &t);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
}

void LCD_WriteData_nbyte(uint8_t* SetData, uint8_t* ReadData, uint32_t Size)
{
  (void)ReadData;
  if (!s_lcdSpi || !SetData || !Size || !s_dmaStripe[0]) return;
  spi_device_acquire_bus(s_lcdSpi, portMAX_DELAY);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, LOW);
  uint32_t offset = 0;
  while (offset < Size) {
    const uint32_t chunk = (Size - offset > LcdStripeBytes) ? uint32_t(LcdStripeBytes) : (Size - offset);
    std::memcpy(s_dmaStripe[0], SetData + offset, chunk);
    spi_transaction_t t{};
    t.length = chunk * 8;
    t.tx_buffer = s_dmaStripe[0];
    spi_device_transmit(s_lcdSpi, &t);
    offset += chunk;
  }
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
  spi_device_release_bus(s_lcdSpi);
}

void LCD_Reset(void)
{
  // Keep CS HIGH throughout hardware reset so SCLK/SPI_Init edges never desync ST7789's bit framing!
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_RST, HIGH);
  delay(20);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_RST, LOW);
  delay(50);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_RST, HIGH);
  delay(120);
}

void LCD_Init(void)
{
  // Preload idle HIGH before switching CS/DC/RST to OUTPUT so ST7789 never sees a spurious CS=LOW before SPI_Init().
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_RST, HIGH);
  pinMode(EXAMPLE_PIN_NUM_LCD_CS, OUTPUT);
  pinMode(EXAMPLE_PIN_NUM_LCD_DC, OUTPUT);
  pinMode(EXAMPLE_PIN_NUM_LCD_RST, OUTPUT);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_RST, HIGH);
  SPI_Init();

  LCD_Reset();
  //************* Start Initial Sequence **********//

  LCD_WriteCommand(0x01);    // SWRESET: guarantees clean SPI framing + register state on cold battery boot
  delay(120);
  LCD_WriteCommand(0x11);    // SLPOUT (with fresh CS HIGH->LOW edge at 20 MHz!)
  delay(120);                // ms
  LCD_WriteCommand(0x36);
  LCD_WriteData(0x00);

  LCD_WriteCommand(0x3A);
  LCD_WriteData(0x05);

  LCD_WriteCommand(0xB0);
  LCD_WriteData(0x00);
  LCD_WriteData(0xE8); // 5 to 6-bit conversion: r0 = r5, b0 = b5

  LCD_WriteCommand(0xB2);
  LCD_WriteData(0x0C);
  LCD_WriteData(0x0C);
  LCD_WriteData(0x00);
  LCD_WriteData(0x33);
  LCD_WriteData(0x33);

  LCD_WriteCommand(0xB7);
  LCD_WriteData(0x75);   //VGH=14.97V,VGL=-7.67V

  LCD_WriteCommand(0xBB);
  LCD_WriteData(0x1A);

  LCD_WriteCommand(0xC0);
  LCD_WriteData(0x2C);

  LCD_WriteCommand(0xC2);
  LCD_WriteData(0x01);
  LCD_WriteData(0xFF);

  LCD_WriteCommand(0xC3);
  LCD_WriteData(0x13);

  LCD_WriteCommand(0xC4);
  LCD_WriteData(0x20);

  LCD_WriteCommand(0xC6);
  LCD_WriteData(0x0F);

  LCD_WriteCommand(0xD0);
  LCD_WriteData(0xA4);
  LCD_WriteData(0xA1);

  LCD_WriteCommand(0xD6);
  LCD_WriteData(0xA1);

  LCD_WriteCommand(0xE0);
  LCD_WriteData(0xD0);
  LCD_WriteData(0x0D);
  LCD_WriteData(0x14);
  LCD_WriteData(0x0D);
  LCD_WriteData(0x0D);
  LCD_WriteData(0x09);
  LCD_WriteData(0x38);
  LCD_WriteData(0x44);
  LCD_WriteData(0x4E);
  LCD_WriteData(0x3A);
  LCD_WriteData(0x17);
  LCD_WriteData(0x18);
  LCD_WriteData(0x2F);
  LCD_WriteData(0x30);

  LCD_WriteCommand(0xE1);
  LCD_WriteData(0xD0);
  LCD_WriteData(0x09);
  LCD_WriteData(0x0F);
  LCD_WriteData(0x08);
  LCD_WriteData(0x07);
  LCD_WriteData(0x14);
  LCD_WriteData(0x37);
  LCD_WriteData(0x44);
  LCD_WriteData(0x4D);
  LCD_WriteData(0x38);
  LCD_WriteData(0x15);
  LCD_WriteData(0x16);
  LCD_WriteData(0x2C);
  LCD_WriteData(0x2E);

  LCD_WriteCommand(0x21);    // INVON
  LCD_WriteCommand(0x13);    // NORON
  delay(10);
  LCD_WriteCommand(0x29);    // DISPON
  delay(20);
  LCD_WriteCommand(0x2C);    // RAMWR
}

void LCD_SetCursor(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend)
{
  if (HORIZONTAL) {
    LCD_WriteCommand(0x2A);
    LCD_WriteData(Xstart >> 8);
    LCD_WriteData(Xstart + Offset_X);
    LCD_WriteData(Xend >> 8);
    LCD_WriteData(Xend + Offset_X);

    LCD_WriteCommand(0x2B);
    LCD_WriteData(Ystart >> 8);
    LCD_WriteData(Ystart + Offset_Y);
    LCD_WriteData(Yend >> 8);
    LCD_WriteData(Yend + Offset_Y);
  }
  else {
    LCD_WriteCommand(0x2A);
    LCD_WriteData(Ystart >> 8);
    LCD_WriteData(Ystart + Offset_Y);
    LCD_WriteData(Yend >> 8);
    LCD_WriteData(Yend + Offset_Y);
    LCD_WriteCommand(0x2B);
    LCD_WriteData(Xstart >> 8);
    LCD_WriteData(Xstart + Offset_X);
    LCD_WriteData(Xend >> 8);
    LCD_WriteData(Xend + Offset_X);
  }
  LCD_WriteCommand(0x2C);
}

void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t* color)
{
  uint16_t Show_Width = Xend - Xstart + 1;
  uint16_t Show_Height = Yend - Ystart + 1;
  uint32_t numBytes = Show_Width * Show_Height * sizeof(uint16_t);
  LCD_SetCursor(Xstart, Ystart, Xend, Yend);
  LCD_WriteData_nbyte((uint8_t*)color, NULL, numBytes);
}

// backlight
uint8_t LCD_Backlight = 50;
bool Backlight_Init()
{
  bool ok = ledcAttach(LCD_Backlight_PIN, Frequency, Resolution);
  if (!ok) {
    ledcDetach(LCD_Backlight_PIN);
    ok = ledcAttach(LCD_Backlight_PIN, Frequency, Resolution);
  }
  if (ok) {
    Set_Backlight(LCD_Backlight);      // 0~100
  } else {
    pinMode(LCD_Backlight_PIN, OUTPUT);
    digitalWrite(LCD_Backlight_PIN, LCD_Backlight > 0 ? HIGH : LOW);
  }
  return ok;
}

void Set_Backlight_Fine(float LightPercent)
{
  if (LightPercent < 0.0f) LightPercent = 0.0f;
  if (LightPercent > float(Backlight_MAX)) LightPercent = float(Backlight_MAX);
  const uint16_t duty = aquarium::perceptualBacklightDuty10Bit(LightPercent);
  ledcWrite(LCD_Backlight_PIN, duty);
}

void Set_Backlight(uint8_t Light)
{
  if (Light > Backlight_MAX)
    printf("Set Backlight parameters in the range of 0 to 100 \r\n");
  else
    Set_Backlight_Fine(float(Light));
}

void LCD_Sleep(bool sleep)
{
  if (sleep) {
    Set_Backlight(0);
    LCD_WriteCommand(0x28); // DISPOFF
    delay(10);
    LCD_WriteCommand(0x10); // SLPIN
    delay(120);
  } else {
    LCD_WriteCommand(0x11); // SLPOUT
    delay(120);
    LCD_WriteCommand(0x29); // DISPON
    delay(10);
  }
}

// Use the vendor portrait address window and RAMCTRL little-endian pixels,
// pipelined with ESP32-S3 80MHz GDMA double-buffered ping-pong stripes!
void LCD_DrawLandscape(const uint16_t *pixels)
{
  if (!s_lcdSpi || !pixels || !s_dmaStripe[0] || !s_dmaStripe[1]) return;
  LCD_SetCursor(0, 0, aquarium::H - 1, aquarium::W - 1);
  spi_device_acquire_bus(s_lcdSpi, portMAX_DELAY);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_DC, HIGH);
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, LOW);
  int cur = 0;
  bool inFlight = false;
  spi_transaction_t trans[2]{};
  for (int row = 0; row < aquarium::W; row += LcdBatchRows) {
    // Rotate & pack next stripe on Core 0 CPU WHILE hardware GDMA streams the previous stripe!
    aquarium::packPortraitRows(pixels, s_dmaStripe[cur], row, LcdBatchRows);
    if (inFlight) {
      spi_transaction_t *done = nullptr;
      spi_device_get_trans_result(s_lcdSpi, &done, portMAX_DELAY);
    }
    trans[cur] = {};
    trans[cur].length = LcdStripeBytes * 8;
    trans[cur].tx_buffer = s_dmaStripe[cur];
    spi_device_queue_trans(s_lcdSpi, &trans[cur], portMAX_DELAY);
    inFlight = true;
    cur ^= 1;
  }
  if (inFlight) {
    spi_transaction_t *done = nullptr;
    spi_device_get_trans_result(s_lcdSpi, &done, portMAX_DELAY);
  }
  digitalWrite(EXAMPLE_PIN_NUM_LCD_CS, HIGH);
  spi_device_release_bus(s_lcdSpi);
}
