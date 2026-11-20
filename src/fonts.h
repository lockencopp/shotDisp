#pragma once

#include <Adafruit_GFX.h>
#include <Arduino.h>

// X = lit pixel, . = off. Every row string must be exactly BitmapFont::width characters.
static const uint8_t FONT_ROWS = 7;

struct BitmapFont {
  const char* const (*glyphs)[FONT_ROWS];  // glyphs[index][row]; 0-9 are digits, 10 is '#'
  uint8_t glyphCount;
  uint8_t width;  // columns per glyph
  uint8_t gap;    // unscaled blank px between neighbouring glyphs
};

// font1: 5 columns. Used 1:1 for the shot counter (2x2 was the old timer size).
static const char* const FONT1_GLYPHS[11][FONT_ROWS] = {
  {  // 0
    ".XXX.",
    "X...X",
    "X..XX",
    "X.X.X",
    "XX..X",
    "X...X",
    ".XXX.",
  },
  {  // 1
    "..X..",
    ".XX..",
    "..X..",
    "..X..",
    "..X..",
    "..X..",
    ".XXX.",
  },
  {  // 2
    ".XXX.",
    "X...X",
    "....X",
    "...X.",
    "..X..",
    ".X...",
    "XXXXX",
  },
  {  // 3
    "XXXX.",
    "....X",
    "....X",
    ".XXX.",
    "....X",
    "....X",
    "XXXX.",
  },
  {  // 4
    "...X.",
    "..XX.",
    ".X.X.",
    "X..X.",
    "XXXXX",
    "...X.",
    "...X.",
  },
  {  // 5
    "XXXXX",
    "X....",
    "XXXX.",
    "....X",
    "....X",
    "X...X",
    ".XXX.",
  },
  {  // 6
    "..XX.",
    ".X...",
    "X....",
    "XXXX.",
    "X...X",
    "X...X",
    ".XXX.",
  },
  {  // 7
    "XXXXX",
    "....X",
    "...X.",
    "..X..",
    ".X...",
    ".X...",
    ".X...",
  },
  {  // 8
    ".XXX.",
    "X...X",
    "X...X",
    ".XXX.",
    "X...X",
    "X...X",
    ".XXX.",
  },
  {  // 9
    ".XXX.",
    "X...X",
    "X...X",
    ".XXXX",
    "....X",
    "...X.",
    ".XX..",
  },
  {  // #
    ".X.X.",
    ".X.X.",
    "XXXXX",
    ".X.X.",
    "XXXXX",
    ".X.X.",
    ".X.X.",
  },
};

// font2: 9 columns with 2 px strokes. Used for the timer at 1 px wide x 2 px tall.
static const char* const FONT2_GLYPHS[10][FONT_ROWS] = {
  {  // 0 (slashed)
    ".XXXXXXX.",
    "XX...XXXX",
    "XX..XX.XX",
    "XX.XX..XX",
    "XXXX...XX",
    "XXX....XX",
    ".XXXXXXX.",
  },
  {  // 1
    "....XX...",
    "..XXXX...",
    "....XX...",
    "....XX...",
    "....XX...",
    "....XX...",
    "..XXXXXX.",
  },
  {  // 2
    ".XXXXXXX.",
    "XX.....XX",
    ".......XX",
    "....XXXX.",
    "..XXXX...",
    "XXX......",
    "XXXXXXXXX",
  },
  {  // 3
    ".XXXXXXX.",
    ".......XX",
    ".......XX",
    "...XXXXX.",
    ".......XX",
    ".......XX",
    ".XXXXXXX.",
  },
  {  // 4
    "......XX.",
    "....XXXX.",
    "..XX..XX.",
    "XX....XX.",
    "XXXXXXXXX",
    "......XX.",
    "......XX.",
  },
  {  // 5
    "XXXXXXXXX",
    "XX.......",
    "XXXXXXXX.",
    ".......XX",
    ".......XX",
    "XX.....XX",
    ".XXXXXXX.",
  },
  {  // 6
    ".XXXXXXX.",
    "XX.......",
    "XX.......",
    "XXXXXXXX.",
    "XX.....XX",
    "XX.....XX",
    ".XXXXXXX.",
  },
  {  // 7
    "XXXXXXXXX",
    ".......XX",
    "......XX.",
    ".....XX..",
    "....XX...",
    "...XX....",
    "...XX....",
  },
  {  // 8
    ".XXXXXXX.",
    "XX.....XX",
    "XX.....XX",
    ".XXXXXXX.",
    "XX.....XX",
    "XX.....XX",
    ".XXXXXXX.",
  },
  {  // 9
    ".XXXXXXX.",
    "XX.....XX",
    "XX.....XX",
    ".XXXXXXXX",
    ".......XX",
    ".......XX",
    ".XXXXXXX.",
  },
};

static const BitmapFont FONT1 = {FONT1_GLYPHS, 11, 5, 1};
static const BitmapFont FONT2 = {FONT2_GLYPHS, 10, 9, 2};

// Draw scales (px per font column, px per font row) used by the firmware.
static const uint8_t COUNTER_SCALE = 1;
static const uint8_t TIMER_X_SCALE = 1;
static const uint8_t TIMER_Y_SCALE = 2;

inline int8_t fontGlyphIndex(const BitmapFont& font, char value) {
  int8_t index = -1;
  if (value >= '0' && value <= '9') index = value - '0';
  else if (value == '#') index = 10;
  return index < font.glyphCount ? index : -1;
}

// Horizontal step from one glyph to the next; this is also the width a space occupies.
inline uint8_t fontPitch(const BitmapFont& font, uint8_t xScale) {
  return font.width * xScale + font.gap;
}

// The decimal point is a square of yScale px in the bottom row, with yScale/2 px beside it.
inline uint8_t fontAdvance(const BitmapFont& font, const char* text, uint8_t xScale, uint8_t yScale) {
  if (*text == '.') return 2 * yScale;
  if (*text == ' ') return fontPitch(font, xScale);
  if (fontGlyphIndex(font, *text) < 0) return 0;
  const bool glyphFollows = fontGlyphIndex(font, *(text + 1)) >= 0;
  return font.width * xScale + (glyphFollows ? font.gap : 0);
}

inline uint8_t fontTextWidth(const BitmapFont& font, const char* text, uint8_t xScale, uint8_t yScale) {
  uint8_t width = 0;
  for (; *text != '\0'; text++) width += fontAdvance(font, text, xScale, yScale);
  return width;
}

// X offset of the decimal point's ink from the start of the text.
inline int16_t fontDecimalOffset(const BitmapFont& font, const char* text, uint8_t xScale, uint8_t yScale) {
  int16_t offset = 0;
  for (; *text != '\0'; text++) {
    if (*text == '.') return offset + yScale / 2;
    offset += fontAdvance(font, text, xScale, yScale);
  }
  return 0;
}

inline void drawFontText(Adafruit_GFX& display, const BitmapFont& font, const char* text,
                         int16_t x, int16_t y, uint16_t color, uint8_t xScale, uint8_t yScale) {
  for (; *text != '\0'; text++) {
    const int8_t index = fontGlyphIndex(font, *text);
    if (*text == '.') {
      display.fillRect(x + yScale / 2, y + (FONT_ROWS - 1) * yScale, yScale, yScale, color);
    } else if (index >= 0) {
      for (uint8_t row = 0; row < FONT_ROWS; row++) {
        for (uint8_t column = 0; column < font.width; column++) {
          if (font.glyphs[index][row][column] == 'X') {
            display.fillRect(x + column * xScale, y + row * yScale, xScale, yScale, color);
          }
        }
      }
    }
    x += fontAdvance(font, text, xScale, yScale);
  }
}
