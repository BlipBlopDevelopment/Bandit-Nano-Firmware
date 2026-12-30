#include "VirtualOledFramebuffer.h"

#include <cstdio>
#include <cstring>
#include <vector>

// Standard 5x7 ASCII bitmap font (column-major, LSB = top row), 0x20..0x7E.
static const uint8_t FONT_5X7[95][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // 0x20 ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // 0x21 '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // 0x22 '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // 0x23 '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // 0x24 '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // 0x25 '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // 0x26 '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // 0x27 '''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // 0x28 '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // 0x29 ')'
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // 0x2A '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // 0x2B '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // 0x2C ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // 0x2D '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // 0x2E '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // 0x2F '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0x30 '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 0x31 '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 0x32 '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 0x33 '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 0x34 '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 0x35 '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 0x36 '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 0x37 '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 0x38 '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 0x39 '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // 0x3A ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // 0x3B ';'
    {0x08, 0x14, 0x22, 0x41, 0x00}, // 0x3C '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // 0x3D '='
    {0x00, 0x41, 0x22, 0x14, 0x08}, // 0x3E '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // 0x3F '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // 0x40 '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 0x41 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 0x42 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 0x43 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 0x44 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 0x45 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // 0x46 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // 0x47 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 0x48 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 0x49 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 0x4A 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 0x4B 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 0x4C 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 0x4D 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 0x4E 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 0x4F 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 0x50 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 0x51 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 0x52 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 0x53 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 0x54 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 0x55 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 0x56 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // 0x57 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 0x58 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07}, // 0x59 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 0x5A 'Z'
    {0x00, 0x7F, 0x41, 0x41, 0x00}, // 0x5B '['
    {0x02, 0x04, 0x08, 0x10, 0x20}, // 0x5C '\'
    {0x00, 0x41, 0x41, 0x7F, 0x00}, // 0x5D ']'
    {0x04, 0x02, 0x01, 0x02, 0x04}, // 0x5E '^'
    {0x40, 0x40, 0x40, 0x40, 0x40}, // 0x5F '_'
    {0x00, 0x01, 0x02, 0x04, 0x00}, // 0x60 '`'
    {0x20, 0x54, 0x54, 0x54, 0x78}, // 0x61 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // 0x62 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20}, // 0x63 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // 0x64 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18}, // 0x65 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // 0x66 'f'
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, // 0x67 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // 0x68 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // 0x69 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // 0x6A 'j'
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // 0x6B 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // 0x6C 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // 0x6D 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // 0x6E 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38}, // 0x6F 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // 0x70 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // 0x71 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // 0x72 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20}, // 0x73 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // 0x74 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // 0x75 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // 0x76 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // 0x77 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44}, // 0x78 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // 0x79 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // 0x7A 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00}, // 0x7B '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00}, // 0x7C '|'
    {0x00, 0x41, 0x36, 0x08, 0x00}, // 0x7D '}'
    {0x08, 0x08, 0x2A, 0x1C, 0x08}, // 0x7E '~'
};

VirtualOledFramebuffer::VirtualOledFramebuffer()
    : _cursorX(0), _cursorY(0), _textSize(1), _colorWhite(true) {
  clear();
}

void VirtualOledFramebuffer::clear() {
  memset(_fb, 0, sizeof(_fb));
  _cursorX = 0;
  _cursorY = 0;
}

void VirtualOledFramebuffer::setCursor(int x, int y) {
  _cursorX = x;
  _cursorY = y;
}

void VirtualOledFramebuffer::setTextSize(int sz) {
  _textSize = (sz < 1) ? 1 : sz;
}

void VirtualOledFramebuffer::setColor(bool white) {
  _colorWhite = white;
}

void VirtualOledFramebuffer::setPixel(int x, int y, bool on) {
  if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return;
  size_t idx = static_cast<size_t>(x) + static_cast<size_t>(y / 8) * WIDTH;
  uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
  if (on) {
    _fb[idx] |= mask;
  } else {
    _fb[idx] &= static_cast<uint8_t>(~mask);
  }
}

bool VirtualOledFramebuffer::getPixel(int x, int y) const {
  if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return false;
  size_t idx = static_cast<size_t>(x) + static_cast<size_t>(y / 8) * WIDTH;
  uint8_t mask = static_cast<uint8_t>(1U << (y & 7));
  return (_fb[idx] & mask) != 0;
}

void VirtualOledFramebuffer::drawChar(int x, int y, char c) {
  if (c < 0x20 || c > 0x7E) c = '?';
  const uint8_t* glyph = FONT_5X7[static_cast<int>(c) - 0x20];
  for (int col = 0; col < 5; ++col) {
    uint8_t bits = glyph[col];
    for (int row = 0; row < 7; ++row) {
      bool on = ((bits >> row) & 0x01U) != 0;
      if (on) {
        for (int sy = 0; sy < _textSize; ++sy) {
          for (int sx = 0; sx < _textSize; ++sx) {
            setPixel(x + col * _textSize + sx, y + row * _textSize + sy, _colorWhite);
          }
        }
      }
    }
  }
}

void VirtualOledFramebuffer::print(const char* str) {
  if (!str) return;
  while (*str) {
    char c = *str++;
    if (c == '\n') {
      _cursorX = 0;
      _cursorY += 8 * _textSize;
      continue;
    }
    if (c == '\r') continue;
    drawChar(_cursorX, _cursorY, c);
    _cursorX += 6 * _textSize;
  }
}

void VirtualOledFramebuffer::drawRect(int x, int y, int w, int h) {
  if (w <= 0 || h <= 0) return;
  for (int i = 0; i < w; ++i) {
    setPixel(x + i, y, _colorWhite);
    setPixel(x + i, y + h - 1, _colorWhite);
  }
  for (int j = 0; j < h; ++j) {
    setPixel(x, y + j, _colorWhite);
    setPixel(x + w - 1, y + j, _colorWhite);
  }
}

void VirtualOledFramebuffer::fillRect(int x, int y, int w, int h) {
  for (int j = 0; j < h; ++j) {
    for (int i = 0; i < w; ++i) {
      setPixel(x + i, y + j, _colorWhite);
    }
  }
}

void VirtualOledFramebuffer::drawTextCentered(int midX, int y, const char* str) {
  if (!str) return;
  int len = static_cast<int>(strlen(str));
  int textW = len * 6 * _textSize;
  setCursor(midX - textW / 2, y);
  print(str);
}

std::string VirtualOledFramebuffer::toAsciiArt(bool unicodeHalfBlocks) const {
  std::string out;
  out.reserve(static_cast<size_t>(WIDTH + 4) * (HEIGHT / (unicodeHalfBlocks ? 2 : 1) + 2));
  out += '+';
  out.append(WIDTH, '-');
  out += "+\n";
  if (unicodeHalfBlocks) {
    for (int y = 0; y < HEIGHT; y += 2) {
      out += '|';
      for (int x = 0; x < WIDTH; ++x) {
        bool top = getPixel(x, y);
        bool bot = getPixel(x, y + 1);
        if (top && bot) out += "\xE2\x96\x88";      // █
        else if (top) out += "\xE2\x96\x80";        // ▀
        else if (bot) out += "\xE2\x96\x84";        // ▄
        else out += ' ';
      }
      out += "|\n";
    }
  } else {
    for (int y = 0; y < HEIGHT; ++y) {
      out += '|';
      for (int x = 0; x < WIDTH; ++x) {
        out += getPixel(x, y) ? '#' : ' ';
      }
      out += "|\n";
    }
  }
  out += '+';
  out.append(WIDTH, '-');
  out += "+\n";
  return out;
}

static uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  static bool init = false;
  static uint32_t table[256];
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) {
        c = (c & 1U) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
      }
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) {
    crc = table[(crc ^ data[i]) & 0xFFU] ^ (crc >> 8);
  }
  return ~crc;
}

static void appendBe32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFU));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFU));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFU));
  out.push_back(static_cast<uint8_t>(v & 0xFFU));
}

static void appendChunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& data) {
  appendBe32(png, static_cast<uint32_t>(data.size()));
  size_t crcStart = png.size();
  png.insert(png.end(), type, type + 4);
  png.insert(png.end(), data.begin(), data.end());
  uint32_t crc = crc32Update(0, png.data() + crcStart, 4 + data.size());
  appendBe32(png, crc);
}

// Writes an RGB PNG using stored (uncompressed) zlib blocks so no zlib dependency is required.
bool VirtualOledFramebuffer::writePng(const char* path, int scale) const {
  if (!path || scale < 1) return false;
  const int imgW = WIDTH * scale;
  const int imgH = HEIGHT * scale;
  const int bezel = scale * 3;
  const int totalW = imgW + bezel * 2;
  const int totalH = imgH + bezel * 2;

  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(totalH) * (1 + static_cast<size_t>(totalW) * 3));
  for (int y = 0; y < totalH; ++y) {
    raw.push_back(0);  // PNG filter type 0 (None)
    for (int x = 0; x < totalW; ++x) {
      int ox = x - bezel;
      int oy = y - bezel;
      if (ox < 0 || ox >= imgW || oy < 0 || oy >= imgH) {
        // Dark slate bezel around OLED glass
        raw.push_back(18);
        raw.push_back(22);
        raw.push_back(28);
      } else {
        int px = ox / scale;
        int py = oy / scale;
        bool on = getPixel(px, py);
        if (on) {
          // Crisp SSD1306 cyan-white (top 16px yellow band optional? Use crisp OLED blue-white)
          if (py < 11) {
            raw.push_back(255);
            raw.push_back(218);
            raw.push_back(72);
          } else {
            raw.push_back(110);
            raw.push_back(226);
            raw.push_back(255);
          }
        } else {
          raw.push_back(8);
          raw.push_back(12);
          raw.push_back(18);
        }
      }
    }
  }

  // Wrap raw scanlines in valid zlib stream with stored DEFLATE blocks (max 65535 bytes each).
  std::vector<uint8_t> zlib;
  zlib.push_back(0x78);  // CMF: deflate, 32K window
  zlib.push_back(0x01);  // FLG: no dict, check bits valid
  size_t pos = 0;
  uint32_t s1 = 1;
  uint32_t s2 = 0;
  while (pos < raw.size()) {
    size_t chunk = raw.size() - pos;
    if (chunk > 65535) chunk = 65535;
    bool finalBlock = (pos + chunk == raw.size());
    zlib.push_back(finalBlock ? 0x01 : 0x00);
    uint16_t len = static_cast<uint16_t>(chunk);
    uint16_t nlen = static_cast<uint16_t>(~len);
    zlib.push_back(static_cast<uint8_t>(len & 0xFFU));
    zlib.push_back(static_cast<uint8_t>((len >> 8) & 0xFFU));
    zlib.push_back(static_cast<uint8_t>(nlen & 0xFFU));
    zlib.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFU));
    for (size_t i = 0; i < chunk; ++i) {
      uint8_t b = raw[pos + i];
      zlib.push_back(b);
      s1 = (s1 + b) % 65521U;
      s2 = (s2 + s1) % 65521U;
    }
    pos += chunk;
  }
  appendBe32(zlib, (s2 << 16) | s1);

  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  appendBe32(ihdr, static_cast<uint32_t>(totalW));
  appendBe32(ihdr, static_cast<uint32_t>(totalH));
  ihdr.push_back(8);  // bit depth
  ihdr.push_back(2);  // color type RGB
  ihdr.push_back(0);  // compression
  ihdr.push_back(0);  // filter
  ihdr.push_back(0);  // interlace
  appendChunk(png, "IHDR", ihdr);
  appendChunk(png, "IDAT", zlib);
  appendChunk(png, "IEND", {});

  FILE* fp = fopen(path, "wb");
  if (!fp) return false;
  size_t written = fwrite(png.data(), 1, png.size(), fp);
  fclose(fp);
  return written == png.size();
}
