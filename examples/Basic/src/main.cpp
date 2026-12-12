// M5Stack Basic + VL53L5CX (I2C Port A) 8x8 distance map on LCD
#include <M5Unified.h>
#include <Wire.h>
#include <SparkFun_VL53L5CX_Library.h>

static const int GRID_SIZE = 8; // 8x8 = 64 zones

static const int MIN_VALID_MM = 20;   // VL53L5CX spec min range is 20 mm; below this is treated as noise/case reflection
static const int WARMUP_FRAMES = 10;  // frames discarded right after startRanging()
static const int COLOR_NEAR_MM = 100;  // this distance and closer = red
static const int COLOR_FAR_MM  = 3000; // this distance and farther = blue

SparkFun_VL53L5CX imager;
VL53L5CX_ResultsData measurementData;
int warmupRemaining = WARMUP_FRAMES;

bool isValidZone(int16_t mm, uint8_t status) {
  // 5 = valid; 6 / 9 = value present but lower confidence (often flips with 5 on near/reflective targets)
  bool statusOk = (status == 5 || status == 6 || status == 9);
  return statusOk && mm >= MIN_VALID_MM;
}

uint16_t distanceToColor(int16_t mm, uint8_t status) {
  if (!isValidZone(mm, status)) {
    return M5.Display.color565(40, 40, 40); // invalid / no target
  }
  int v = constrain((int)mm, COLOR_NEAR_MM, COLOR_FAR_MM);
  int ratio = map(v, COLOR_NEAR_MM, COLOR_FAR_MM, 255, 0); // near = red, far = blue
  return M5.Display.color565(ratio, 0, 255 - ratio);
}

void drawGrid() {
  int top = 24; // header height for the text line
  int cell = min(M5.Display.width(), M5.Display.height() - top) / GRID_SIZE; // square cells
  int cellW = cell;
  int cellH = cell;
  int left = (M5.Display.width() - cell * GRID_SIZE) / 2; // center the square horizontally

  M5.Display.startWrite();
  for (int row = 0; row < GRID_SIZE; row++) {
    for (int col = 0; col < GRID_SIZE; col++) {
      // VL53L5CX zone layout: row-major with columns mirrored (SparkFun convention)
      int idx = (GRID_SIZE - 1 - col) + row * GRID_SIZE;
      int16_t d = measurementData.distance_mm[idx];
      uint8_t status = measurementData.target_status[idx];
      uint16_t color = distanceToColor(d, status);
      M5.Display.fillRect(left + col * cellW, top + row * cellH, cellW, cellH, color);
    }
  }
  M5.Display.endWrite();

  // Center = average of the 4 central zones (rows/cols 3..4), valid zones only.
  // The 4 central zones are left-right symmetric, so column mirroring doesn't matter.
  int sum = 0, n = 0;
  for (int r = GRID_SIZE / 2 - 1; r <= GRID_SIZE / 2; r++) {
    for (int c = GRID_SIZE / 2 - 1; c <= GRID_SIZE / 2; c++) {
      int i = r * GRID_SIZE + c;
      if (isValidZone(measurementData.distance_mm[i], measurementData.target_status[i])) {
        sum += measurementData.distance_mm[i];
        n++;
      }
    }
  }

  M5.Display.fillRect(0, 0, M5.Display.width(), top, BLACK);
  M5.Display.setCursor(0, 0);
  M5.Display.setTextColor(WHITE, BLACK);
  if (n > 0) {
    M5.Display.printf("center: %d mm", sum / n);
  } else {
    M5.Display.print("center: --- mm");
  }
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);

  M5.Display.setFont(&fonts::DejaVu18); // smooth anti-aliased font (no pixel scaling)
  M5.Display.setTextSize(1);
  M5.Display.fillScreen(BLACK);
  M5.Display.setCursor(0, 0);
  M5.Display.println("VL53L5CX 8x8");

  // Port A pins differ per model (Basic: 21/22, Core2: 32/33, CoreS3: 2/1); M5Unified resolves them.
  int sda = M5.getPin(m5::pin_name_t::port_a_sda);
  int scl = M5.getPin(m5::pin_name_t::port_a_scl);
  Wire.begin(sda, scl);
  Wire.setClock(400000);

  M5.Display.println("Init sensor...");
  if (!imager.begin(0x29, Wire)) {
    M5.Display.println("Sensor not found!");
    while (1) {
      delay(1000);
    }
  }

  imager.setResolution(GRID_SIZE * GRID_SIZE); // 8x8
  imager.setRangingFrequency(15);
  imager.startRanging();

  M5.Display.fillScreen(BLACK);
}

void loop() {
  M5.update();

  if (imager.isDataReady()) {
    if (imager.getRangingData(&measurementData)) {
      if (warmupRemaining > 0) {
        // Discard the first frames: readings right after startRanging() can be unstable.
        if (warmupRemaining == WARMUP_FRAMES) {
          M5.Display.setCursor(0, 0);
          M5.Display.setTextColor(WHITE, BLACK);
          M5.Display.print("Warming up...");
        }
        warmupRemaining--;
      } else {
        drawGrid();
      }
    }
  }
  delay(5);
}
